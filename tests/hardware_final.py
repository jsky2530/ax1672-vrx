"""Physical continuous receive, retuning and no-signal recorder cleanup regression."""
from pathlib import Path
import http.cookiejar,json,time,urllib.request
root=Path(__file__).resolve().parents[1];url='http://127.0.0.1:8167'
op=urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))
op.open(url+'/?token='+(root/'artifacts/session-token').read_text().strip()).read()
def post(name,obj={}):return json.load(op.open(urllib.request.Request(url+'/api/'+name,json.dumps(obj).encode(),{'Content-Type':'application/json','X-VRX-Request':'1'}),timeout=25))
def state():return json.load(op.open(url+'/api/status'))
try:
 post('start',{'mode':'analog','rate':20,'frequency':5800})
 time.sleep(30)
 first=state();assert first['running'] and first['samples']>500000000 and first['msps']>18 and not first['error'],first
 post('tune',{'frequency':5769});time.sleep(2);second=state();assert second['frequency']==5769000000 and not second.get('command_error'),second
 post('gain',{'gain':14});time.sleep(2);post('gain',{'gain':11});post('tune',{'frequency':5800});time.sleep(2)
 final=state();assert final['frequency']==5800000000 and not final['error'],final
 (root/'artifacts/hardware-final.json').write_text(json.dumps({'continuous_30s':first,'retuned':second,'final':final},ensure_ascii=False,indent=2))
 print(json.dumps({k:final.get(k) for k in ('samples','msps','drops','recoveries','frames','locked','error')}),flush=True)
 if not final['frames']:
  post('record',{'enabled':True});time.sleep(1);post('stop');assert not state()['running'];print('No-signal recording stop: receiver released',flush=True)
finally:post('stop')
