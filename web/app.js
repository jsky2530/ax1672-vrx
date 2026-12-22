'use strict';
const $=id=>document.getElementById(id);
const bands={A:[5865,5845,5825,5805,5785,5765,5745,5725],B:[5733,5752,5771,5790,5809,5828,5847,5866],E:[5705,5685,5665,5645,5885,5905,5925,5945],F:[5740,5760,5780,5800,5820,5840,5860,5880],R:[5658,5695,5732,5769,5806,5843,5880,5917],L:[5362,5399,5436,5473,5510,5547,5584,5621]};
let band='F',state={},busy=false,streaming=false,streamGeneration=0,previousFiles='',wake=null;
let slowCanvasPolls=0;
const renderAdvice=document.createElement('div');renderAdvice.className='fps-line';renderAdvice.hidden=true;
renderAdvice.append('캔버스 표시가 느립니다. 복조 FPS와 별개입니다. ');
const useDirect=document.createElement('button');useDirect.textContent='직접 영상 표시로 전환';useDirect.onclick=()=>{$('direct_video').checked=true;$('direct_video').onchange();};renderAdvice.append(useDirect);$('frameStats').parentElement.after(renderAdvice);
let pressurePolls=0,clearPressurePolls=0,pressureWarning=false,lastPipelineDrops=0,lastRecoveries=0;
function message(text,error=false){$('message').textContent=text;$('message').classList.toggle('error',error);}
async function api(path,data={}){const r=await fetch('/api/'+path,{method:'POST',headers:{'Content-Type':'application/json','X-VRX-Request':'1'},body:JSON.stringify(data)});const result=await r.json();if(!r.ok)throw Error(result.error||'요청 실패');return result;}
async function action(fn){if(busy)return;busy=true;try{await fn();await refresh();}catch(e){message(e.message,true);}finally{busy=false;}}
function channels(){
 $('bands').replaceChildren();for(const key of Object.keys(bands)){const b=document.createElement('button');b.textContent=key;b.classList.toggle('selected',band===key);b.onclick=()=>{band=key;channels();};$('bands').append(b);}
 $('channels').replaceChildren();bands[band].forEach((f,i)=>{const b=document.createElement('button');b.textContent=i+1;const small=document.createElement('small');small.textContent=f;b.append(small);b.classList.toggle('selected',Number($('frequency').value)===f);b.onclick=()=>{$('frequency').value=f;channels();if(state.running)action(()=>api('tune',{frequency:f}));else frequencyLabel(f);};$('channels').append(b);});
}
function frequencyLabel(f){const idx=bands[band].indexOf(f);$('frequencyLabel').textContent=(idx<0?'CUSTOM':band+(idx+1))+' · '+f+' MHz';}
function config(){return{frequency:Number($('frequency').value),mode:$('mode').value,rate:Number($('rate').value),gain:Number($('gain').value),chain:Number($('chain').value),diversity:Number($('diversity').value),fps:Number($('fps').value),comb:$('comb').checked,auto_gain:$('auto_gain').checked,gain_follow:$('gain_follow').checked};}
function setStream(on){if(on===streaming)return;streaming=on;if(on)$('video').src='/stream.mjpg?v='+(++streamGeneration);else $('video').removeAttribute('src');}
async function refresh(){
 try{
 const res=await fetch('/api/status');if(!res.ok)throw Error('세션 만료: 실행 링크로 다시 접속하세요.');state=await res.json();
 const dev=state.devices[0];$('device').textContent=dev?`● AX1672 · USB ${Number(dev.speed)>=5000?'3.0':'2.0'}${dev.drivers.some(x=>x!=='usbfs')?' · Wi-Fi 드라이버 활성':dev.drivers.includes('usbfs')?' · 수신 중':''}${!dev.accessible?' · 권한 필요':''}`:'○ AX1672 연결 안 됨';$('device').classList.toggle('ok',!!dev&&dev.accessible&&!dev.drivers.some(x=>x!=='usbfs')&&Number(dev.speed)>=5000);
 const recoveryBurst=state.running&&(state.recoveries||0)-lastRecoveries>3;lastRecoveries=state.recoveries||0;
 const pipelineDrops=(state.drops||0)+(state.decode_drops||0);
 const pressure=state.running&&((state.iq_queue_ms||0)>5||(state.decode_queue_ms||0)>5||pipelineDrops>lastPipelineDrops);
 lastPipelineDrops=pipelineDrops;
 pressurePolls=pressure?pressurePolls+1:0;clearPressurePolls=pressure?0:clearPressurePolls+1;
 if(pressurePolls>=3)pressureWarning=true;if(clearPressurePolls>=3||!state.running)pressureWarning=false;
 const demo=state.config.mode==='demo',live=state.video_live;setStream(state.running);
 $('video').hidden=!live;$('video').classList.toggle('frame-source',!$('direct_video').checked);$('videoCanvas').hidden=!live||$('direct_video').checked;$('empty').hidden=live;
 $('source').textContent=demo?'SYNTHETIC TEST · RF 수신 아님':'LIVE RECEIVER';
 $('badge').textContent=demo?'TEST PATTERN':live?(state.locked?'● LIVE':'WEAK · 동기 불안정'):state.running?'NO VIDEO':'STANDBY';$('badge').className='video-badge '+(demo?'demo':live?'live':'');
 $('screenTitle').textContent=state.running?'영상 신호 대기':'수신 준비';
 $('screenInfo').textContent=state.error?friendly(state.error):state.running?'송신기를 켜고 같은 밴드와 채널을 선택하세요.':'AX1672를 연결하고 수신을 시작하세요.';
 $('lock').textContent=state.running?(Math.round((state.lock||0)*100)+' %'):'—';$('lock').style.color=live?'var(--accent)':'';
 $('rateMeter').textContent=state.running?((state.msps||0).toFixed(1)+' MS/s'):'—';$('power').textContent=state.running?((state.dbfs??-120).toFixed(1)+' dBFS'):'—';$('gaps').textContent=(state.drops||0)+' / '+(state.recoveries||0);
 $('standard').textContent=(state.standard||'AUTO')+(state.width?` · ${state.width} × ${state.height}`:'');
 $('start').hidden=state.running;$('stop').hidden=!state.running;
 for(const id of ['mode','rate','chain','diversity','fps']){$(id).disabled=state.running;if(state.running)$(id).value=String(state.config[id]);}
 for(const id of ['comb','auto_gain','gain_follow']){$(id).disabled=state.running;if(state.running)$(id).checked=id==='gain_follow'?state.config[id]===true:state.config[id]!==false;}
 if(state.running&&document.activeElement!==$('gain')){$('gain').value=state.config.gain;$('gainLabel').textContent=state.config.gain;}
 $('record').disabled=!state.running;$('record').classList.toggle('recording',!!state.recording);$('recordLabel').textContent=state.recording?'녹화 종료':'녹화 시작';
 $('scan').disabled=!state.running||demo||state.scan.active;$('scanAll').disabled=$('scan').disabled;$('scanStop').hidden=!state.scan.active;
 $('snapshot').style.pointerEvents=live?'auto':'none';$('snapshot').style.opacity=live?'1':'.4';
 if(state.running){if(document.activeElement!==$('frequency'))$('frequency').value=state.config.frequency;frequencyLabel(state.config.frequency);}
 if(state.scan.active)$('scanStatus').textContent=`스캔 ${state.scan.index} / ${state.scan.total} · ${state.scan.current||''}`;
 else if(state.scan.results.length)$('scanStatus').textContent=state.scan.found?`${state.scan.found.channel} 영상 동기 검출`:'스캔 완료 · 영상 동기 검출 안 됨';
 $('scanResults').replaceChildren();for(const r of state.scan.results){const b=document.createElement('button');b.textContent=r.channel+(r.video?' ●':'');b.title=`${r.frequency} MHz · 동기 ${Math.round(r.lock*100)}% · ${r.dbfs.toFixed(1)} dBFS`;b.classList.toggle('found',r.video);b.onclick=()=>action(()=>api('tune',{frequency:r.frequency}));$('scanResults').append(b);}
 const files=JSON.stringify(state.files);if(files!==previousFiles){previousFiles=files;$('files').replaceChildren();if(!state.files.length)$('files').textContent='녹화한 영상이 여기에 표시됩니다.';for(const name of state.files){const a=document.createElement('a');a.href='/recordings/'+encodeURIComponent(name);a.textContent=name+' ↓';a.download=name;$('files').append(a);}}
 $('diagnostics').textContent=JSON.stringify(state,null,2);
 $('frameStats').textContent=`복조 ${(state.decoder_fps||0).toFixed(1)} fps · 서버 JPEG ${(state.stream_fps||0).toFixed(1)} fps · ${$('direct_video').checked?'직접 표시 (표시 FPS 미측정)':'캔버스 그리기 '+renderHz.toFixed(0)+' / '+(state.config.fps||60)+' Hz'} · IQ/영상 큐 ${(state.iq_queue_ms||0).toFixed(1)}/${(state.decode_queue_ms||0).toFixed(1)} ms`;
 const slowCanvas=live&&!document.hidden&&!$('direct_video').checked&&renderHz>0&&renderHz<Math.min(60,state.config.fps||60)*.65;
 slowCanvasPolls=slowCanvas?slowCanvasPolls+1:0;renderAdvice.hidden=slowCanvasPolls<3;
 const names=['단일 경로','RSSI 선택','Best / SNR 선택','Combine / MRC 합성'];const d=state.config.diversity||0;
 $('diversityStats').textContent=d?`${names[d]} · A ${(state.rssi_a??-120).toFixed(1)} / B ${(state.rssi_b??-120).toFixed(1)} dBFS · ${d===3?'B 기여 '+Math.round((state.b_share||0)*100)+'%':'사용 경로 '+(state.active_chain||0)} · 전환 ${state.switches||0}회`:`단일 경로 · Chain ${state.config.chain}`;
 if(state.error)message(friendly(state.error),true);else if(state.command_error)message(state.command_error,true);else if(state.record_error)message('녹화 오류: '+state.record_error,true);else if(pressureWarning)message('영상 처리 지연이 지속됩니다. 콤 필터를 끄거나 녹화를 중지해 비교하세요.',true);else if(demo&&state.running)message('합성 IQ 신호를 실제 디코더로 복원 중입니다. 무선 수신 결과가 아닙니다.');else if(state.running)message(`수신 중 · 클리핑 ${(state.clip||0).toFixed(2)}% · 적용 이득 LNA ${state.gain_lna??5} / LPF ${state.gain_lpf??state.config.gain} · 과입력 보호 ${state.gain_reductions||0}회 · IQ 유실 ${state.drops||0}`,(state.clip||0)>.3);
 if(recoveryBurst)message('USB 수신 연속성이 반복해서 끊깁니다. 파이에서는 USB burst 설정과 수신 우선순위를 확인하세요. 단일 경로로 비교할 수 있습니다.',true);
 }catch(e){setStream(false);$('video').hidden=true;$('videoCanvas').hidden=true;$('empty').hidden=false;$('screenTitle').textContent='서버 연결 끊김';message(e.message,true);}
}
function friendly(e){if(e.includes('access'))return 'USB 접근 권한이 없습니다. scripts/setup-device.sh 실행 후 재연결하세요.';if(e.includes('busy'))return '동글이 사용 중입니다. 다른 수신 앱을 종료하세요.';if(e.includes('cold')||e.includes('vendor'))return '동글을 뽑고 3초 뒤 다시 꽂으세요. 기존 Wi-Fi 펌웨어가 남아 있습니다.';if(e.includes('device'))return 'AX1672 연결을 확인하세요.';return e;}
$('start').onclick=()=>action(async()=>{await api('start',config());if('wakeLock'in navigator)try{wake=await navigator.wakeLock.request('screen');}catch{}});
$('stop').onclick=()=>action(async()=>{await api('stop');if(wake)await wake.release();message('수신을 종료했습니다.');});
$('tune').onclick=()=>action(async()=>{if(state.running)await api('tune',{frequency:Number($('frequency').value)});frequencyLabel(Number($('frequency').value));channels();});
$('gain').oninput=()=>{$('gainLabel').textContent=$('gain').value;};$('gain').onchange=()=>{if(state.running)action(()=>api('gain',{gain:Number($('gain').value)}));};
$('mode').onchange=()=>{if($('mode').value!=='analog')$('rate').value='40';if($('mode').value==='demo')$('diversity').value='0';};
$('diversity').onchange=()=>{if($('diversity').value!=='0'){if($('mode').value==='demo')$('mode').value='analog';$('rate').value='40';}};
$('record').onclick=()=>action(()=>api('record',{enabled:!state.recording}));
$('scan').onclick=()=>action(()=>api('scan',{band}));$('scanAll').onclick=()=>action(()=>api('scan',{band:'ALL'}));$('scanStop').onclick=()=>action(()=>api('scan-stop'));
$('fullscreen').onclick=()=>{if(document.fullscreenElement)document.exitFullscreen();else $('screen').requestFullscreen?.().catch(e=>message(e.message,true));};
$('pair').onclick=async()=>{try{const r=await fetch('/api/pair');const {url}=await r.json();$('mobileLink').href=url;$('mobileLink').textContent=url;$('pairDialog').showModal();}catch(e){message(e.message,true);}};$('pairClose').onclick=()=>$('pairDialog').close();
$('video').onerror=()=>{if(state.running){streaming=false;setTimeout(()=>setStream(true),2000);}};
document.addEventListener('keydown',e=>{if(['INPUT','SELECT','TEXTAREA'].includes(e.target.tagName))return;if(e.key.toLowerCase()==='f')$('fullscreen').click();if(e.key.toLowerCase()==='s')$('scan').click();if(e.key.toLowerCase()==='r')$('record').click();});
let renderHz=0,renderCount=0,renderStart=performance.now(),nextRender=0;
const canvas=$('videoCanvas'),ctx=canvas.getContext('2d',{alpha:false});
function render(now){
 const target=Number(state.config?.fps||$('fps').value||60),period=1000/target;
 if(!document.hidden&&!canvas.hidden&&now+period*.15>=nextRender){
  const source=$('video');
  if(source.naturalWidth){
   if(canvas.width!==source.naturalWidth||canvas.height!==source.naturalHeight){canvas.width=source.naturalWidth;canvas.height=source.naturalHeight;}
   ctx.drawImage(source,0,0);renderCount++;
  }
  nextRender=Math.max(nextRender+period,now);
 }
 if(now-renderStart>=1000){renderHz=renderCount*1000/(now-renderStart);renderCount=0;renderStart=now;}
 requestAnimationFrame(render);
}
requestAnimationFrame(render);
try{$('direct_video').checked=localStorage.getItem('vrx-direct-video')!=='false';}catch{}
$('direct_video').onchange=()=>{try{localStorage.setItem('vrx-direct-video',String($('direct_video').checked));}catch{}refresh();};
channels();refresh();setInterval(refresh,700);
