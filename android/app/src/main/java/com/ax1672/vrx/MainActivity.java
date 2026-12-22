// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;

import android.app.*;
import android.os.*;
import android.content.*;
import android.hardware.usb.*;
import android.graphics.Color;
import android.view.*;
import android.widget.*;
import java.util.concurrent.*;
import java.io.*;
import org.json.JSONObject;
import org.json.JSONArray;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.provider.MediaStore;
import android.provider.DocumentsContract;
import java.util.*;
import android.content.res.Configuration;
import android.content.pm.ActivityInfo;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("ax1672"); }
    private static native long nativeCreate();
    private static native void nativeDestroy(long h);
    private static native void nativeSurface(long h, Surface s);
    private static native int nativeStart(long h,int fd,int mhz,int rate,int mode,int gain,int chain,int diversity,boolean comb,boolean agc,boolean lowLatency);
    private static native void nativeStop(long h);
    private static native int nativeTune(long h,int mhz);
    private static native String nativeStatus(long h);
    private static native boolean nativeVideoLive(long h);
    private static native void nativeOutput(long h,int fps);
    private static native String nativeDiagnostics(long h);
    private static native void nativeFrontBuffer(long h,boolean enabled);
    private static native void nativeDisplayHz(long h,float hz);
    private static native void nativeAudioMode(long h,int mode);
    private static native short[] nativeAudioRead(long h);
    private static native int nativeWatchSystem(long h,int mode);
    private static native void nativeSignal(long h,boolean follow,boolean offset);
    private static native void nativePicture(long h,boolean smooth,boolean torn,boolean hide,boolean osd);
    private static native void nativeView(long h,float aspect,int fit,boolean stereo,float scale,float eye,float x,float y);
    private static native void nativeRecordFeed(long h,boolean enabled);
    private static native boolean nativeFont(long h,int[] pixels,int w,int height);
    private static native int nativeGain(long h,int gain);
    private static native void nativeSpectrumRequest(long h);
    private static native String nativeSpectrum(long h);
    private static native boolean nativeCapture(long h,String path,int seconds);
    private static native void nativeCaptureStop(long h);
    private static native String nativeCaptureStatus(long h);
    private static native int[] nativeSnapshot(long h);
    private static final String PERMISSION="com.ax1672.vrx.USB_PERMISSION";
    private final ControlExecutor worker=new ControlExecutor();
    private final ExecutorService telemetry=Executors.newSingleThreadExecutor();
    private final java.util.concurrent.atomic.AtomicBoolean pollBusy=new java.util.concurrent.atomic.AtomicBoolean(),maintenanceBusy=new java.util.concurrent.atomic.AtomicBoolean();
    private CheckBox stallRecovery;
    private TextView recordingOverlay;
    private long receiveStarted,lastSampleProgress,lastSamples=-1,recoveryDeadline;
    private volatile boolean recovering=false,rescuing=false;
    private volatile long lastTelemetry,usbMaintenanceStarted;
    private static native void nativeProtect(long h);
    private final Handler ui=new Handler(Looper.getMainLooper());
    private long handle;
    private UsbManager usb;
    private UsbDeviceConnection connection;
    private SurfaceView surface;
    private TextView status,overlay;
    private EditText frequency;
    private Spinner mode,rate,gain,chain,band,diversity,output;
    private CheckBox comb,agc,frontBuffer,lowLatency;
    private TextView rendererStatus;
    private final PerformanceWarnings performanceWarnings=new PerformanceWarnings();
    private String lastPerformanceWarning="";
    private Button start,stop,fitButton,recordButton;
    private Spinner aspect,fit,quality,captureSeconds,audioMode;
    private CheckBox audioMonitor,recordAudio;
    private RadioAudio radioAudio;
    private CheckBox smooth,torn,hdzHide,osd,goggles,autoRecord,recordOsd,autoResume,autoRate,gainFollow,offsetTune,autoRecover;
    private SeekBar viewScale,eyeSpace,offsetX,offsetY,brightness;
    private EditText customBitrate;
    private TextView scanStatus,captureStatus,dvrStatus,wifiStatus,recordingPath;
    private static final int PICK_RECORDING_FOLDER=43;
    private SpectrumView spectrum;
    private LinearLayout scanResults;
    private DvrRecorder dvr;
    private volatile JSONObject latest=new JSONObject();
    private final ExecutorService scanner=Executors.newSingleThreadExecutor();
    private volatile boolean scanning=false;
    private volatile int scanGeneration=0;
    private long stableSince=0;private boolean autoSuppressed=false,wasLive=false,resumeWanted=false;
    private int lastDrops=0,slowPolls=0,recoveryAttempts=0;
    private float observedRefreshHz=0;
    private final Runnable recoverReceiver=()->{if(this.foreground&&!this.disposed&&!this.running)request();};
    private volatile File iqFile;private volatile boolean captureWasActive=false;
    private final String[] bandNames={"A","B","E","F","R","L","HDZ R","HDZ L"};
    private SharedPreferences preferences;
    private DiagnosticLog diagnostics;
    private TextView logPath;
    private FrameLayout container,screen;
    private LinearLayout root,fullControls;
    private ScrollView scroll;
    private boolean fullscreen=false,stretch=false;
    private int orientationBeforeFullscreen=ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED;
    private double videoAspect=4.0/3.0;
    private volatile boolean running=false,foreground=false,disposed=false;
    private boolean restoringSettings=false;
    private boolean permissionPending=false;
    private final int[][] channels={{5865,5845,5825,5805,5785,5765,5745,5725},{5733,5752,5771,5790,5809,5828,5847,5866},{5705,5685,5665,5645,5885,5905,5925,5945},{5740,5760,5780,5800,5820,5840,5860,5880},{5658,5695,5732,5769,5806,5843,5880,5917},{5362,5399,5436,5473,5510,5547,5584,5621},{5658,5695,5732,5769,5806,5843,5880,5917,5705,5740,5760,5800},{5362,5399,5436,5473,5510,5547,5584,5621}};
    private final BroadcastReceiver events=new BroadcastReceiver(){
        @Override public void onReceive(Context context,Intent intent){
            if(PERMISSION.equals(intent.getAction())){
                permissionPending=false;diagnostics.event("usb_permission",DiagnosticLog.object("granted",intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED,false)));
                UsbDevice dev=intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
                if(intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED,false)&&foreground&&isAdapter(dev))open(dev);
                else show("USB 권한이 거절됐거나 앱이 대기 상태입니다. 수신 시작을 다시 누르세요.");
            }else if(UsbManager.ACTION_USB_DEVICE_DETACHED.equals(intent.getAction())){
                UsbDevice dev=intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
                if(isAdapter(dev)){if(fullscreen)setFullscreen(false);diagnostics.event("usb_detached",DiagnosticLog.object());stopReceiver();show("AX1672 연결이 해제됐습니다.");}
            }
        }
    };
    private boolean isAdapter(UsbDevice d){return d!=null&&d.getVendorId()==0x0e8d&&d.getProductId()==0x7961;}
    private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    private TextView label(String s){TextView t=new TextView(this);t.setText(s);t.setTextColor(0xff91a2b3);t.setPadding(0,dp(10),0,dp(4));return t;}
    private Spinner select(LinearLayout parent,String title,String[] items){parent.addView(label(title));Spinner s=new Spinner(this);ArrayAdapter<String> a=new ArrayAdapter<>(this,android.R.layout.simple_spinner_dropdown_item,items);s.setAdapter(a);parent.addView(s);return s;}
    private Button button(String text,LinearLayout parent,Runnable action){Button b=new Button(this);b.setText(text);parent.addView(b);b.setOnClickListener(v->action.run());return b;}
    @Override public void onCreate(Bundle saved){
        super.onCreate(saved);getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        preferences=getSharedPreferences("receiver",MODE_PRIVATE);
        if(preferences.getInt("default_profile",0)<1){
            preferences.edit().putInt("default_profile",1).putInt("mode",0).putInt("rate",1).putInt("diversity",2).putInt("gain",15)
                .putInt("band",0).putInt("frequency",5805).putBoolean("front_buffer",true).putBoolean("gain_follow",true)
                .putInt("audio_mode",1).putBoolean("audio_monitor",true).putBoolean("record_audio",true).apply();
        }
        diagnostics=new DiagnosticLog(this);
        stretch=preferences.getBoolean("stretch",false);
        usb=(UsbManager)getSystemService(USB_SERVICE);handle=nativeCreate();
        radioAudio=new RadioAudio(this,()->nativeAudioRead(handle),diagnostics);
        dvr=new DvrRecorder(this,diagnostics,(active,message)->{if(!active&&!disposed)worker.execute(()->{if(!dvr.active())nativeRecordFeed(handle,false);});ui.post(()->{if(!disposed){dvrStatus.setText(message);recordButton.setText(active?"녹화 종료":"녹화 시작");}});});
        worker.execute(()->{try(InputStream in=getAssets().open("osd/BTFL_000.bmp")){Bitmap b=BitmapFactory.decodeStream(in);if(b!=null){int[] px=new int[b.getWidth()*b.getHeight()];b.getPixels(px,0,b.getWidth(),0,0,b.getWidth(),b.getHeight());boolean ok=nativeFont(handle,px,b.getWidth(),b.getHeight());diagnostics.event("osd_font",DiagnosticLog.object("loaded",ok));b.recycle();}}catch(Exception e){diagnostics.event("osd_font_error",DiagnosticLog.object("error",e.toString()));}});
        container=new FrameLayout(this);scroll=new ScrollView(this);root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);root.setPadding(dp(16),dp(20),dp(16),dp(24));root.setBackgroundColor(0xff0b1016);scroll.addView(root);
        TextView title=new TextView(this);title.setText("AX1672  /  VRX");title.setTextSize(25);title.setTextColor(0xffabed83);root.addView(title);
        root.addView(label("실험용 · Android USB 3 OTG 직접 수신 · arm64"));
        surface=new SurfaceView(this);surface.getHolder().addCallback(this);screen=new FrameLayout(this);screen.setBackgroundColor(Color.BLACK);screen.setClipChildren(true);root.addView(screen,new LinearLayout.LayoutParams(-1,dp(260)));screen.addView(surface,new FrameLayout.LayoutParams(-1,-1));overlay=new TextView(this);overlay.setText("영상 신호 대기");overlay.setGravity(Gravity.CENTER);overlay.setTextColor(0xff91a2b3);overlay.setBackgroundColor(0xff05090d);screen.addView(overlay,new FrameLayout.LayoutParams(-1,-1));
        recordingOverlay=new TextView(this);recordingOverlay.setTextColor(0xffff6b6b);recordingOverlay.setTextSize(14);recordingOverlay.setGravity(Gravity.CENTER);recordingOverlay.setPadding(dp(8),dp(4),dp(8),dp(4));recordingOverlay.setBackgroundColor(0xaa101010);recordingOverlay.setVisibility(View.GONE);
        FrameLayout.LayoutParams recordingPosition=new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.CENTER_HORIZONTAL);recordingPosition.topMargin=dp(8);screen.addView(recordingOverlay,recordingPosition);
        screen.setOnClickListener(v->{if(fullscreen)showFullControls();else setFullscreen(true);});
        screen.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->layoutVideo());
        button("전체화면",root,()->setFullscreen(true));
        fitButton=button(stretch?"화면에 맞춰 늘리기":"비율 유지",root,this::toggleFit);
        status=label("AX1672를 USB 3 OTG로 연결하세요. 노트북에서 분리한 동글은 3초 후 연결하세요.");root.addView(status);
        mode=select(root,"영상 시스템",new String[]{"아날로그 NTSC / PAL 자동","HDZero Wide (실험적)","HDZero Narrow 540p60 (실험적)"});
        rate=select(root,"샘플 속도",new String[]{"20 MS/s","40 MS/s"});
        gain=select(root,"LPF 이득 코드",new String[]{"0","1","2","3","4","5","6","7","8","9","10","11","12","13","14","15"});gain.setSelection(15);
        chain=select(root,"안테나 경로",new String[]{"Chain 0","Chain 1"});
        diversity=select(root,"다이버시티 (두 경로는 40 MS/s)",new String[]{"단일 경로", "RSSI 선택 (상대 전력)", "Best: fpvDROID SNR 선택", "Combine: fpvDROID MRC"});
        output=select(root,"출력 목표 (원본 프레임 수는 증가하지 않음)",new String[]{"30 Hz","60 Hz","120 Hz","최대 지원 Hz"});output.setSelection(1);
        output.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){public void onNothingSelected(AdapterView<?> p){}public void onItemSelected(AdapterView<?> p,View v,int position,long id){applyRefresh();}});
        comb=new CheckBox(this);comb.setText("색 번짐 억제 · 콤 필터");comb.setChecked(true);root.addView(comb);
        agc=new CheckBox(this);agc.setText("과입력 자동 보호 (이득 낮추기)");agc.setChecked(true);root.addView(agc);
        frontBuffer=new CheckBox(this);frontBuffer.setText("프런트 버퍼 렌더링 (지원 기기 · 티어링 가능)");frontBuffer.setChecked(preferences.getBoolean("front_buffer",true));root.addView(frontBuffer);
        lowLatency=new CheckBox(this);lowLatency.setText("저지연 수신·출력 · 아날로그 줄 묶음 즉시 표시");lowLatency.setChecked(preferences.getBoolean("low_latency",true));root.addView(lowLatency);root.addView(label("저지연에서는 출력 목표 Hz 대기 없이 새 줄을 표시합니다. 화면 주사율은 기기 지원에 따릅니다."));
        rendererStatus=label("렌더링: 프레임 출력 후 적용 상태 확인");root.addView(rendererStatus);
        frontBuffer.setOnCheckedChangeListener((button,on)->{preferences.edit().putBoolean("front_buffer",on).apply();diagnostics.event("front_buffer_request",DiagnosticLog.object("enabled",on));worker.execute(()->nativeFrontBuffer(handle,on));rendererStatus.setText(on?"프런트 버퍼 요청 · 지원 여부 확인 중":"일반 GPU 렌더링");});
        worker.execute(()->nativeFrontBuffer(handle,preferences.getBoolean("front_buffer",true)));
        band=select(root,"밴드",bandNames);band.setSelection(Math.max(0,Math.min(7,preferences.getInt("band",0))));
        LinearLayout row=new LinearLayout(this);row.setOrientation(LinearLayout.VERTICAL);root.addView(row);
        band.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){public void onNothingSelected(AdapterView<?> p){}public void onItemSelected(AdapterView<?> p,View v,int position,long id){row.removeAllViews();LinearLayout line=null;for(int i=0;i<channels[position].length;i++){if(i%4==0){line=new LinearLayout(MainActivity.this);row.addView(line);}final int f=channels[position][i];Button b=new Button(MainActivity.this);b.setText((i+1)+" · "+f);line.addView(b,new LinearLayout.LayoutParams(0,dp(48),1));b.setOnClickListener(x->{frequency.setText(Integer.toString(f));tune();});}}});
        frequency=new EditText(this);frequency.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);frequency.setText(Integer.toString(preferences.getInt("frequency",5805)));root.addView(label("주파수 (5362 ~ 5945 MHz)"));root.addView(frequency);
        button("주파수 적용",root,this::tune);
        start=button("USB 권한 요청 및 수신 시작",root,this::request);
        stop=button("수신 종료",root,this::stopReceiver);stop.setEnabled(false);
        buildFeatures();
        logPath=label(diagnostics.description());root.addView(logPath);
        button("로그 저장 → Download",root,()->chooseLog(false));
        button("통합 로그 공유",root,()->chooseLog(true));
        root.addView(label("영상이 멎으면 수신을 종료하고 동글을 다시 연결하세요. USB 2 연결은 지원하지 않습니다. 로그에는 수신 상태와 설정을 저장합니다. 영상·IQ 원본은 저장하지 않습니다."));
        button("오픈소스 라이선스",root,()->{try{java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();try(java.io.InputStream in=getAssets().open("licenses/NOTICES.txt")){byte[] buffer=new byte[4096];int n;while((n=in.read(buffer))!=-1)bytes.write(buffer,0,n);}String text=bytes.toString("UTF-8");new AlertDialog.Builder(this).setTitle("오픈소스 라이선스").setMessage(text).setPositiveButton("닫기",null).show();}catch(java.io.IOException e){show("라이선스 파일을 열지 못했습니다.");}});
        container.addView(scroll,new FrameLayout.LayoutParams(-1,-1));setContentView(container);
        fullControls=new LinearLayout(this);fullControls.setOrientation(LinearLayout.HORIZONTAL);fullControls.setBackgroundColor(0xaa000000);
        button("종료",fullControls,()->setFullscreen(false));button("맞춤",fullControls,this::toggleFit);button("회전",fullControls,this::chooseOrientation);button("녹화",fullControls,this::toggleRecord);
        for(int i=0;i<fullControls.getChildCount();i++){View control=fullControls.getChildAt(i);control.setMinimumWidth(0);control.setLayoutParams(new LinearLayout.LayoutParams(0,-2,1));}
        root.setOnApplyWindowInsetsListener((v,insets)->{if(Build.VERSION.SDK_INT>=30){android.graphics.Insets bars=insets.getInsets(WindowInsets.Type.systemBars());root.setPadding(dp(16)+bars.left,dp(20)+bars.top,dp(16)+bars.right,dp(24)+bars.bottom);}else{root.setPadding(dp(16)+insets.getSystemWindowInsetLeft(),dp(20)+insets.getSystemWindowInsetTop(),dp(16)+insets.getSystemWindowInsetRight(),dp(24)+insets.getSystemWindowInsetBottom());}return insets;});
        IntentFilter filter=new IntentFilter(PERMISSION);filter.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
        androidx.core.content.ContextCompat.registerReceiver(this,events,filter,androidx.core.content.ContextCompat.RECEIVER_NOT_EXPORTED);
        restoreSettings();applyView();
    }
    private final Runnable hideControls=()->{if(fullscreen)fullControls.setVisibility(View.INVISIBLE);};
    private void showFullControls(){fullControls.setVisibility(View.VISIBLE);ui.removeCallbacks(hideControls);ui.postDelayed(hideControls,3000);}
    @Override public boolean dispatchTouchEvent(MotionEvent event){
        if(fullscreen){int action=event.getActionMasked();if(action==MotionEvent.ACTION_DOWN){showFullControls();ui.removeCallbacks(hideControls);}else if(action==MotionEvent.ACTION_UP||action==MotionEvent.ACTION_CANCEL)showFullControls();}
        return super.dispatchTouchEvent(event);
    }
    private void chooseOrientation(){
        ui.removeCallbacks(hideControls);
        String[] names={"자동 (기기 회전)","세로 고정","가로 고정","반대 가로 고정","반대 세로 고정"};
        int[] modes={ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR,ActivityInfo.SCREEN_ORIENTATION_PORTRAIT,ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE,ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE,ActivityInfo.SCREEN_ORIENTATION_REVERSE_PORTRAIT};
        AlertDialog dialog=new AlertDialog.Builder(this).setTitle("전체화면 회전").setItems(names,(d,which)->{setRequestedOrientation(modes[which]);diagnostics.event("orientation_request",DiagnosticLog.object("mode",modes[which],"name",names[which]));}).create();
        dialog.setOnDismissListener(d->{if(fullscreen)showFullControls();});dialog.show();
    }
    private LinearLayout section(String title){LinearLayout panel=new LinearLayout(this);panel.setOrientation(LinearLayout.VERTICAL);panel.setVisibility(View.GONE);Button toggle=button(title+" ▾",root,()->panel.setVisibility(panel.getVisibility()==View.VISIBLE?View.GONE:View.VISIBLE));root.addView(panel);return panel;}
    private CheckBox check(LinearLayout panel,String title,boolean checked){CheckBox box=new CheckBox(this);box.setText(title);box.setChecked(checked);panel.addView(box);return box;}
    private SeekBar slider(LinearLayout panel,String title,int max,int value,Runnable changed){panel.addView(label(title));SeekBar seek=new SeekBar(this);seek.setMax(max);seek.setProgress(value);panel.addView(seek);seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){public void onStartTrackingTouch(SeekBar s){}public void onStopTrackingTouch(SeekBar s){saveSettings();}public void onProgressChanged(SeekBar s,int v,boolean user){if(user)changed.run();}});return seek;}
    private void buildFeatures(){
        LinearLayout view=section("화면 · 고글 · 밝기");aspect=select(view,"아날로그 화면 비율",new String[]{"4:3","16:9"});fit=select(view,"화면 맞춤",new String[]{"비율 유지","늘리기 (비율 변형)","채우기 (가장자리 자름)"});
        goggles=check(view,"고글: 좌우 두 화면",false);viewScale=slider(view,"화면 크기 (20~200%)",180,80,this::applyView);eyeSpace=slider(view,"눈 간격 (-25~25%)",100,50,this::applyView);offsetX=slider(view,"좌우 이동 (-25~25%)",100,50,this::applyView);offsetY=slider(view,"상하 이동 (-25~25%)",100,50,this::applyView);
        brightness=slider(view,"화면 밝기 (0: 시스템 설정)",100,0,()->{WindowManager.LayoutParams p=getWindow().getAttributes();p.screenBrightness=brightness.getProgress()==0?-1:brightness.getProgress()/100f;getWindow().setAttributes(p);});
        AdapterView.OnItemSelectedListener viewListener=new AdapterView.OnItemSelectedListener(){public void onNothingSelected(AdapterView<?> p){}public void onItemSelected(AdapterView<?> p,View v,int i,long id){applyView();saveSettings();}};aspect.setOnItemSelectedListener(viewListener);fit.setOnItemSelectedListener(viewListener);goggles.setOnCheckedChangeListener((b,on)->{applyView();saveSettings();});
        button("화면 사진 저장",view,this::snapshot);
        LinearLayout picture=section("화질 · HDZero OSD");smooth=check(picture,"아날로그 라인 스무딩",true);torn=check(picture,"간섭으로 찢어진 라인은 직전 영상 유지",false);hdzHide=check(picture,"HDZero 불량 블록 억제",true);osd=check(picture,"HDZero OSD 표시",true);
        LinearLayout signal=section("수신 관리");autoResume=check(signal,"앱 복귀 시 이전 수신 재개",false);autoRecover=check(signal,"수신 중 USB 오류 발생 시 재연결 시도",false);stallRecovery=check(signal,"수신 무응답 자동 복구 · 실패 시 앱 재시작",preferences.getBoolean("stall_recovery",true));stallRecovery.setOnCheckedChangeListener((b,on)->preferences.edit().putBoolean("stall_recovery",on).apply());signal.addView(label("3초간 IQ 입력 정지 시 복구 · 제어 작업은 6초 기준. 복구가 7초 더 걸리면 앱을 재시작합니다. 진행 중인 녹화가 손실될 수 있습니다."));autoRate=check(signal,"단일 경로 40 MS/s 유실 시 20 MS/s로 재시작",false);
        gainFollow=check(signal,"자동 이득 추적 (AX1672 · 약한 신호에서 천천히 증가)",false);offsetTune=check(signal,"오프셋 튜닝 ±4 MHz (40 MS/s · 실험적)",false);
        signal.addView(label("이득 자동 보호는 과입력 시 낮추기만 합니다. 두 경로는 40 MS/s가 필요합니다."));button("수신 중 이득 변경",signal,()->{EditText value=new EditText(this);value.setInputType(2);value.setText(Integer.toString(gain.getSelectedItemPosition()));new AlertDialog.Builder(this).setTitle("LPF 코드 0~15").setView(value).setPositiveButton("적용",(d,w)->{try{int g=Integer.parseInt(value.getText().toString());if(g<0||g>15)throw new IllegalArgumentException();worker.execute(()->{int rc=nativeGain(handle,g);diagnostics.event("gain",DiagnosticLog.object("lpf",g,"code",rc));show(rc==0?"이득 적용":"이득 적용 실패: "+rc);});}catch(Exception e){show("0~15를 입력하세요.");}}).setNegativeButton("취소",null).show();});
        LinearLayout scan=section("스펙트럼 · 채널 검색");scan.addView(label("수신 중 실행합니다. 검색 중 영상·녹화가 중단됩니다. 디지털 분류는 추정이며 DJI/Walksnail 영상은 복조하지 않습니다."));scanStatus=label("검색 준비");scan.addView(scanStatus);spectrum=new SpectrumView(this,f->adopt(f,-1));scan.addView(spectrum,new LinearLayout.LayoutParams(-1,dp(210)));wifiStatus=label("Wi-Fi 탐지 대기");scan.addView(wifiStatus);
        Spinner marks=select(scan,"채널 눈금",new String[]{"선택 밴드","HDZero R","HDZero L","DJI V1/V2 · Walksnail","DJI O3","DJI O4"});marks.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){public void onNothingSelected(AdapterView<?> p){}public void onItemSelected(AdapterView<?> p,View v,int at,long id){double[][] plans={{},{5658,5695,5732,5769,5806,5843,5880,5917,5705,5740,5760,5800},{5362,5399,5436,5473,5510,5547,5584,5621},{5660,5695,5735,5770,5805,5878,5914,5839},{5768.5,5804.5,5839.5,5794.5},{5768.5,5789.5,5814.5,5794.5}};double[] selected=plans[at];if(at==0){int[] values=channels[band.getSelectedItemPosition()];selected=new double[values.length];for(int i=0;i<values.length;i++)selected[i]=values[i];}spectrum.markers(selected);}});
        button("현재 채널 스펙트럼",scan,this::currentSpectrum);button("선택 밴드 영상 검색",scan,()->startScan(0));button("전체 채널 영상 검색",scan,()->startScan(1));button("전체 스펙트럼 스윕",scan,()->startScan(2));button("검색 중지 · 이전 채널 복원",scan,()->cancelScan(true));scanResults=new LinearLayout(this);scanResults.setOrientation(LinearLayout.VERTICAL);scan.addView(scanResults);
        LinearLayout sound=section("수신 오디오 · 실험적");sound.addView(label("아날로그 VTX의 FM 오디오만 지원합니다. 송신기가 오디오를 보내야 하며 HDZero/휴대폰 마이크는 사용하지 않습니다. 실제 수신 음질·영상과의 동기는 미검증입니다."));audioMode=select(sound,"오디오 반송파",new String[]{"끄기","6.5 MHz FM 오디오","6.0 MHz FM 오디오"});audioMonitor=check(sound,"수신 소리 듣기 (낮은 기본 음량)",true);audioMonitor.setOnCheckedChangeListener((b,on)->radioAudio.monitor(on));recordAudio=check(sound,"녹화에 수신 오디오 포함 (AAC)",false);
        CheckBox callAudio=check(sound,"통화 중 수신음 재생 중지 · 디스코드 호환",preferences.getBoolean("pause_radio_in_call",true));radioAudio.pauseForCall(callAudio.isChecked());callAudio.setOnCheckedChangeListener((b,on)->{radioAudio.pauseForCall(on);preferences.edit().putBoolean("pause_radio_in_call",on).apply();});sound.addView(label("켜면 디스코드 통화 중 수신 소리 재생/방송 전달을 중지합니다. 녹화에는 수신 오디오를 계속 넣을 수 있습니다. 마이크 문제의 완전한 해결은 실기기 확인이 필요합니다."));
        LinearLayout recordings=section("DVR 녹화");quality=select(recordings,"녹화 품질",new String[]{"낮음 · 4 Mb/s","균형 · 8 Mb/s","높음 · 16 Mb/s","직접 입력"});quality.setSelection(1);customBitrate=new EditText(this);customBitrate.setInputType(2);customBitrate.setText("8");recordings.addView(label("직접 입력 비트레이트 (1~80 Mb/s)"));recordings.addView(customBitrate);recordOsd=check(recordings,"HDZero OSD도 녹화",true);autoRecord=check(recordings,"안정된 영상 1초 후 자동 녹화",false);recordButton=button("녹화 시작",recordings,this::toggleRecord);dvrStatus=label("HEVC 우선 · H.264 대체 · Movies/AX1672");recordings.addView(dvrStatus);recordingPath=label("");recordings.addView(recordingPath);updateRecordingPath();button("녹화 저장 폴더 선택",recordings,this::chooseRecordingFolder);button("녹화 폴더 열기",recordings,this::openRecordingFolder);
        LinearLayout capture=section("개발자 · IQ 캡처");captureSeconds=select(capture,"캡처 시간",new String[]{"2초","5초","10초"});capture.addView(label("원시 IQ: 단일 20 MS/s 약 80 MB/s, 두 경로 40 MS/s 약 320 MB/s. 저장 속도가 부족하면 중단하고 오류를 기록합니다."));captureStatus=label("캡처 대기");capture.addView(captureStatus);button("IQ 캡처 시작",capture,this::captureIq);button("IQ 캡처 중지",capture,()->worker.execute(()->{nativeCaptureStop(handle);finishCapture();}));button("IQ + 메타데이터 + 로그 ZIP 공유",capture,this::shareCapture);
    }
    private void applyView(){if(aspect==null||fit==null||goggles==null||viewScale==null||eyeSpace==null||offsetX==null||offsetY==null)return;
        float ratio=mode.getSelectedItemPosition()==0?(aspect.getSelectedItemPosition()==0?4f/3:16f/9):(float)latest.optDouble("aspect",4.0/3);int fitting=fit.getSelectedItemPosition();boolean stereo=goggles.isChecked();float scale=(viewScale.getProgress()+20)/100f,eye=(eyeSpace.getProgress()-50)/200f,x=(offsetX.getProgress()-50)/200f,y=(offsetY.getProgress()-50)/200f;
        fitButton.setText(new String[]{"비율 유지","늘리기","채우기"}[fitting]);if(!disposed)worker.execute(()->nativeView(handle,ratio,fitting,stereo,scale,eye,x,y));
    }
    private void saveSettings(){if(restoringSettings||customBitrate==null||gainFollow==null||audioMode==null)return;SharedPreferences.Editor e=preferences.edit();
        Spinner[] sp={mode,rate,gain,chain,diversity,output,aspect,fit,quality,audioMode};String[] keys={"mode","rate","gain","chain","diversity","output","aspect","fit","quality","audio_mode"};for(int i=0;i<sp.length;i++)e.putInt(keys[i],sp[i].getSelectedItemPosition());
        CheckBox[] cb={comb,agc,smooth,torn,hdzHide,osd,goggles,autoRecord,recordOsd,autoResume,autoRate,gainFollow,offsetTune,audioMonitor,recordAudio,autoRecover};String[] ck={"comb","agc","smooth","torn","hide","osd","goggles","auto_record","record_osd","auto_resume","auto_rate","gain_follow","offset_tune","audio_monitor","record_audio","auto_recover"};for(int i=0;i<cb.length;i++)e.putBoolean(ck[i],cb[i].isChecked());
        e.putBoolean("low_latency",lowLatency.isChecked()).putInt("scale",viewScale.getProgress()).putInt("eye",eyeSpace.getProgress()).putInt("x",offsetX.getProgress()).putInt("y",offsetY.getProgress()).putInt("brightness",brightness.getProgress()).putString("bitrate",customBitrate.getText().toString()).apply();
    }
    private void restoreSettings(){restoringSettings=true;Spinner[] sp={mode,rate,gain,chain,diversity,output,aspect,fit,quality,audioMode};String[] keys={"mode","rate","gain","chain","diversity","output","aspect","fit","quality","audio_mode"};int[] defaults={0,1,15,0,2,1,0,stretch?1:0,1,1};for(int i=0;i<sp.length;i++)sp[i].setSelection(Math.max(0,Math.min(sp[i].getCount()-1,preferences.getInt(keys[i],defaults[i]))));
        CheckBox[] cb={comb,agc,smooth,torn,hdzHide,osd,goggles,autoRecord,recordOsd,autoResume,autoRate,gainFollow,offsetTune,audioMonitor,recordAudio,autoRecover};String[] ck={"comb","agc","smooth","torn","hide","osd","goggles","auto_record","record_osd","auto_resume","auto_rate","gain_follow","offset_tune","audio_monitor","record_audio","auto_recover"};boolean[] defaultsB={true,true,true,false,true,true,false,false,true,false,false,true,false,true,true,false};for(int i=0;i<cb.length;i++)cb[i].setChecked(preferences.getBoolean(ck[i],defaultsB[i]));viewScale.setProgress(preferences.getInt("scale",80));eyeSpace.setProgress(preferences.getInt("eye",50));offsetX.setProgress(preferences.getInt("x",50));offsetY.setProgress(preferences.getInt("y",50));brightness.setProgress(preferences.getInt("brightness",0));customBitrate.setText(preferences.getString("bitrate","8"));WindowManager.LayoutParams p=getWindow().getAttributes();p.screenBrightness=brightness.getProgress()==0?-1:brightness.getProgress()/100f;getWindow().setAttributes(p);restoringSettings=false;
    }
    private void toggleRecord(){if(dvr.active()){autoSuppressed=true;dvr.stop();return;}startRecord();}
    private void startRecord(){if(!running||scanning||latest.optLong("frame_age_ms",9999)>1500||latest.optInt("width")==0){show("수신 영상이 있어야 녹화할 수 있습니다.");return;}
        if(recordAudio.isChecked()&&(audioMode.getSelectedItemPosition()==0||mode.getSelectedItemPosition()!=0)){show("오디오 녹음은 아날로그에서 6.0/6.5 MHz 수신을 켠 뒤 사용하세요.");return;}
        int mbps=new int[]{4,8,16,8}[quality.getSelectedItemPosition()];if(quality.getSelectedItemPosition()==3)try{mbps=Integer.parseInt(customBitrate.getText().toString());if(mbps<1||mbps>80)throw new IllegalArgumentException();}catch(Exception e){show("비트레이트 1~80을 입력하세요.");return;}
        double shape=mode.getSelectedItemPosition()==0?(aspect.getSelectedItemPosition()==0?4.0/3:16.0/9):latest.optDouble("aspect",4.0/3);saveSettings();
        if(dvr.start(latest.optInt("width"),latest.optInt("height"),shape,latest.optDouble("source_fps",60),mbps,recordOsd.isChecked(),recordAudio.isChecked()&&audioMode.getSelectedItemPosition()>0&&mode.getSelectedItemPosition()==0?radioAudio:null,recordingFolder())){recordButton.setText("녹화 종료");worker.execute(()->nativeRecordFeed(handle,true));}
    }
    private void updateFeatures(boolean live,boolean locked){
        if(mode.getSelectedItemPosition()>0)applyView();
        if(running&&!latest.optBoolean("running",true)&&autoRecover.isChecked()&&recoveryAttempts<3&&!scanning){recoveryAttempts++;diagnostics.event("receiver_reopen",DiagnosticLog.object("attempt",recoveryAttempts));stopReceiver();ui.postDelayed(recoverReceiver,1000);return;}
        if(live&&locked&&stableSince!=0&&SystemClock.elapsedRealtime()-stableSince>5000)recoveryAttempts=0;
        if(!live){stableSince=0;if(wasLive)autoSuppressed=false;if(autoRecord.isChecked()&&dvr.active())dvr.stop();}
        else if(locked&&!scanning){if(stableSince==0)stableSince=SystemClock.elapsedRealtime();if(autoRecord.isChecked()&&!dvr.active()&&!autoSuppressed&&SystemClock.elapsedRealtime()-stableSince>=1000)startRecord();}else stableSince=0;
        if(latest.optDouble("hdz_load")>.95||latest.optLong("hdz_drops")>0)rendererStatus.append(" · HDZero 처리 부하/유실: "+latest.optLong("hdz_drops"));
        if(audioMode.getSelectedItemPosition()>0&&!radioAudio.error().isEmpty())rendererStatus.append(" · 오디오 오류: "+radioAudio.error());
        wasLive=live;int drops=latest.optInt("drops");if(autoRate.isChecked()&&!offsetTune.isChecked()&&!scanning&&diversity.getSelectedItemPosition()==0&&mode.getSelectedItemPosition()==0&&latest.optDouble("msps")>30){if(drops-lastDrops>=3)slowPolls++;else slowPolls=Math.max(0,slowPolls-1);if(slowPolls>=3){slowPolls=0;diagnostics.event("rate_fallback",DiagnosticLog.object("drops",drops));stopReceiver();rate.setSelection(0);request();}}lastDrops=drops;
    }
    private void snapshot(){if(!running){show("수신 중 사용하세요.");return;}final double shotAspect=mode.getSelectedItemPosition()==0?(aspect.getSelectedItemPosition()==0?4.0/3:16.0/9):latest.optDouble("aspect",4.0/3);worker.execute(()->{android.net.Uri uri=null;try{int[] px=nativeSnapshot(handle);if(px==null)throw new IOException("새 영상이 없습니다");Bitmap bitmap=Bitmap.createBitmap(px,2,px[0],px[0],px[1],Bitmap.Config.ARGB_8888);int shownWidth=(int)Math.round(px[1]*shotAspect);if(shownWidth!=px[0]){Bitmap scaled=Bitmap.createScaledBitmap(bitmap,shownWidth,px[1],true);bitmap.recycle();bitmap=scaled;}ContentValues values=new ContentValues();values.put(MediaStore.Images.Media.DISPLAY_NAME,"AX1672-"+System.currentTimeMillis()+".png");values.put(MediaStore.Images.Media.MIME_TYPE,"image/png");values.put(MediaStore.Images.Media.RELATIVE_PATH,"Pictures/AX1672");values.put(MediaStore.Images.Media.IS_PENDING,1);uri=getContentResolver().insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI,values);if(uri==null)throw new IOException("파일 생성 실패");try(OutputStream out=getContentResolver().openOutputStream(uri)){if(out==null||!bitmap.compress(Bitmap.CompressFormat.PNG,100,out))throw new IOException("사진 저장 실패");}bitmap.recycle();ContentValues done=new ContentValues();done.put(MediaStore.Images.Media.IS_PENDING,0);getContentResolver().update(uri,done,null,null);show("화면 사진 저장 완료 · Pictures/AX1672");}catch(Exception e){if(uri!=null)getContentResolver().delete(uri,null,null);show("사진 저장 오류: "+e.getMessage());}});}
    private volatile boolean restoreScan=false;private int scanOriginal;
    private void cancelScan(boolean restore){if(scanning){restoreScan=restore;scanGeneration++;}}
    private void adopt(int f,int system){cancelScan(false);frequency.setText(Integer.toString(f));if(system>=0&&system!=mode.getSelectedItemPosition()){stopReceiver();mode.setSelection(system);request();}else tune();}
    private JSONObject spectrumAt(int f,int generation)throws Exception{
        long serial=new JSONObject(nativeSpectrum(handle)).optLong("serial",-1);nativeSpectrumRequest(handle);
        for(int n=0;n<80&&generation==scanGeneration&&running&&foreground;n++){Thread.sleep(25);JSONObject data=new JSONObject(nativeSpectrum(handle));if(data.optLong("serial",-1)!=serial&&Math.abs(data.optDouble("channel_mhz",data.optDouble("centre_mhz",0))-f)<.1)return data;}return new JSONObject();
    }
    private void updateSpectrum(JSONObject data){spectrum.add(data);JSONArray wifi=data.optJSONArray("wifi");StringBuilder text=new StringBuilder("Wi-Fi (RF 추정): ");if(wifi==null||wifi.length()==0)text.append("미검출");else for(int i=0;i<wifi.length();i++){JSONObject w=wifi.optJSONObject(i);if(w!=null)text.append(w.optInt("first")).append('-').append(w.optInt("last")).append(w.optBoolean("busy")?" 사용 중  ":" 간헐 신호  ");}wifiStatus.setText(text.toString());}
    private void currentSpectrum(){if(!running||scanning){show("수신 중, 검색이 정지된 상태에서 사용하세요.");return;}final int gen=scanGeneration;scanner.execute(()->{try{JSONObject data=spectrumAt((int)(latest.optLong("frequency_hz")/1000000),gen);ui.post(()->{if(!disposed){updateSpectrum(data);scanStatus.setText("현재 채널 · 상대 전력 (보정된 dBm 아님)");}});}catch(Exception e){show(e.toString());}});}
    private void startScan(int kind){if(!running||scanning){show("먼저 수신을 시작하거나 진행 중인 검색을 중지하세요.");return;}dvr.stop();autoSuppressed=true;scanning=true;restoreScan=false;scanOriginal=(int)(latest.optLong("frequency_hz",5800000000L)/1000000);final int gen=++scanGeneration;final int selectedBand=band.getSelectedItemPosition();final int system=mode.getSelectedItemPosition();final int step=rate.getSelectedItemPosition()==0&&diversity.getSelectedItemPosition()==0&&system==0&&!offsetTune.isChecked()?12:24;spectrum.reset();scanResults.removeAllViews();
        scanner.execute(()->{int best=-1,bestSystem=system;double bestScore=-999;try{scanOriginal=(int)(new JSONObject(nativeDiagnostics(handle)).optLong("frequency_hz",5800000000L)/1000000);LinkedHashSet<Integer> frequencies=new LinkedHashSet<>();if(kind==2){for(int f=5362;f<=5945;f+=step)frequencies.add(f);frequencies.add(5945);}else if(kind==0)for(int f:channels[selectedBand])frequencies.add(f);else for(int[] list:channels)for(int f:list)frequencies.add(f);
            int index=0;for(int f:frequencies){if(gen!=scanGeneration||!running||!foreground)break;nativeWatchSystem(handle,system);int rc=nativeTune(handle,f);if(rc!=0)throw new IOException("채널 변경 실패 "+rc);Thread.sleep(250);JSONObject spec=spectrumAt(f,gen);if(gen!=scanGeneration||!running||!foreground)break;
                if(kind!=2)Thread.sleep(1100);JSONObject state=new JSONObject(nativeDiagnostics(handle));boolean found=state.optBoolean("locked")&&state.optLong("frames")>0;String detected="";JSONArray signals=spec.optJSONArray("signals");if(signals!=null)for(int i=0;i<signals.length();i++){JSONObject signal=signals.getJSONObject(i);if(Math.abs(signal.optDouble("mhz")-f)<8&&!signal.optString("kind").equals("carrier")){detected=signal.optString("kind");break;}}
                int verifiedSystem=system;
                if(kind!=2&&step==24){int candidate=detected.equals("hdzero_narrow")?2:detected.equals("hdzero")?1:0;if(candidate!=system&&nativeWatchSystem(handle,candidate)==0){Thread.sleep(1400);state=new JSONObject(nativeDiagnostics(handle));found=state.optBoolean("locked")&&state.optLong("frames")>0;verifiedSystem=candidate;}}
                final boolean foundVideo=found;final String label=found?"영상 확인":detected.isEmpty()?"영상 미확인":"추정: "+detected;final int chosen=detected.equals("dji")||detected.equals("digital")?-2:detected.equals("hdzero_narrow")?2:detected.equals("hdzero")?1:verifiedSystem;final int at=++index,total=frequencies.size();
                if(found&&state.optDouble("dbfs",-120)>bestScore){bestScore=state.optDouble("dbfs");best=f;bestSystem=verifiedSystem;}
                diagnostics.event("scan_step",DiagnosticLog.object("frequency_mhz",f,"video",found,"classification",detected,"spectrum",spec));
                ui.post(()->{if(!disposed){updateSpectrum(spec);scanStatus.setText(at+" / "+total+" · "+f+" MHz · "+label);if(kind!=2||foundVideo||!label.equals("영상 미확인"))button(f+" MHz · "+label,scanResults,()->{if(chosen==-2)show("이 디지털 신호는 스펙트럼 표시만 지원합니다.");else adopt(f,chosen);});}});
            }
        }catch(Exception e){diagnostics.event("scan_error",DiagnosticLog.object("error",e.toString()));show("검색 오류: "+e.getMessage());}
        finally{boolean completed=gen==scanGeneration;int target=completed&&best>0?best:scanOriginal;if(running&&foreground&&!disposed&&(completed||restoreScan)){final int restoredSystem=completed&&best>0?bestSystem:system;nativeWatchSystem(handle,restoredSystem);int rc=nativeTune(handle,target);if(rc==0)ui.post(()->{if(!disposed){frequency.setText(Integer.toString(target));mode.setSelection(restoredSystem);remember(target,selectedBand);}});}scanning=false;ui.post(()->{if(!disposed)scanStatus.append(completed?" · 완료":" · 중지");});}});
    }
    private File captureDirectory(){File base=getExternalFilesDir(null);return new File(base!=null?base:getFilesDir(),"captures");}
    private void captureIq(){if(!running||scanning){show("수신 중이고 검색이 정지된 상태에서 사용하세요.");return;}int seconds=new int[]{2,5,10}[captureSeconds.getSelectedItemPosition()];int paths=diversity.getSelectedItemPosition()==0?1:2,msps=(paths==2||mode.getSelectedItemPosition()>0||rate.getSelectedItemPosition()==1||offsetTune.isChecked())?40:20;File dir=captureDirectory();if(!dir.isDirectory()&&!dir.mkdirs()){show("캡처 폴더 생성 실패");return;}long required=(long)msps*1000000*4*paths*seconds+64*1024*1024;if(dir.getUsableSpace()<required){show("IQ 캡처 공간이 부족합니다. 필요: "+required/1000000+" MB");return;}
        worker.execute(()->{try{if(new JSONObject(nativeCaptureStatus(handle)).optBoolean("active")){show("이미 캡처 중입니다.");return;}File file=new File(dir,"IQ-"+System.currentTimeMillis()+".cs16");JSONObject metadata=DiagnosticLog.object("format","signed int16 little endian, interleaved I0 Q0 [I1 Q1]","sample_rate_per_path",msps*1000000,"paths",paths,"seconds_requested",seconds,"start",new JSONObject(nativeDiagnostics(handle)));try(Writer out=new FileWriter(file.getPath()+".json")){out.write(metadata.toString(2));}if(!nativeCapture(handle,file.getAbsolutePath(),seconds))throw new IOException("캡처 시작 실패");iqFile=file;captureWasActive=true;diagnostics.event("iq_start",metadata);ui.post(()->captureStatus.setText("캡처 중 · "+file.getAbsolutePath()));}catch(Exception e){show("IQ 오류: "+e.getMessage());}});
    }
    private void finishCapture(){if(!captureWasActive||iqFile==null)return;try{JSONObject state=new JSONObject(nativeCaptureStatus(handle));if(state.optBoolean("active"))return;captureWasActive=false;diagnostics.event("iq_end",state);try(Writer out=new FileWriter(iqFile.getPath()+".result.json")){out.write(state.toString(2));}File[] logs=diagnostics.files();if(logs.length>0){File copy=diagnostics.snapshot(this);try(InputStream in=new FileInputStream(copy);OutputStream out=new FileOutputStream(iqFile.getPath()+".log.jsonl")){DiagnosticLog.copy(in,out);}}ui.post(()->{if(!disposed)captureStatus.setText("IQ "+state.optLong("bytes")/1000000+" MB · "+(state.optString("error").isEmpty()?"저장 완료":state.optString("error"))+"\n"+iqFile.getAbsolutePath());});}catch(Exception e){show("캡처 상태 오류: "+e.getMessage());}}
    private void shareCapture(){File dir=captureDirectory();File[] files=dir.listFiles((d,n)->n.endsWith(".cs16"));if(files==null||files.length==0){show("저장한 IQ가 없습니다.");return;}Arrays.sort(files,(a,b)->Long.compare(b.lastModified(),a.lastModified()));String[] names=new String[files.length];for(int i=0;i<files.length;i++)names[i]=files[i].getName();new AlertDialog.Builder(this).setTitle("공유할 IQ 캡처").setItems(names,(dialog,index)->{File source=files[index];if(captureWasActive&&source.equals(iqFile)){show("캡처 종료 후 공유하세요.");return;}if(dir.getUsableSpace()<source.length()+16*1024*1024){show("ZIP 생성 공간이 부족합니다.");return;}show("IQ ZIP 만드는 중…");new Thread(()->{try{File zip=new File(dir,source.getName()+".zip");try(java.util.zip.ZipOutputStream out=new java.util.zip.ZipOutputStream(new FileOutputStream(zip))){out.setLevel(1);for(String suffix:new String[]{"",".json",".result.json",".log.jsonl"}){File item=new File(source.getPath()+suffix);if(!item.isFile())continue;out.putNextEntry(new java.util.zip.ZipEntry(item.getName()));try(InputStream in=new FileInputStream(item)){DiagnosticLog.copy(in,out);}out.closeEntry();}}ui.post(()->{if(!disposed){android.net.Uri uri=androidx.core.content.FileProvider.getUriForFile(this,getPackageName()+".logs",zip);Intent intent=new Intent(Intent.ACTION_SEND).setType("application/zip").putExtra(Intent.EXTRA_STREAM,uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);intent.setClipData(ClipData.newRawUri("IQ capture",uri));startActivity(Intent.createChooser(intent,"IQ 캡처 공유"));}});}catch(Exception e){show("ZIP 오류: "+e.getMessage());}},"IQ-export").start();}).setNegativeButton("취소",null).show();}

    private void controls(boolean active){start.setEnabled(!active);stop.setEnabled(active);for(Spinner s:new Spinner[]{mode,rate,gain,chain,diversity})s.setEnabled(!active);if(audioMode!=null)audioMode.setEnabled(!active);comb.setEnabled(!active);agc.setEnabled(!active);lowLatency.setEnabled(!active);for(CheckBox box:new CheckBox[]{smooth,torn,hdzHide,osd,gainFollow,offsetTune})if(box!=null)box.setEnabled(!active);}
    private int selectedHz(){if(output.getSelectedItemPosition()<3)return new int[]{30,60,120}[output.getSelectedItemPosition()];Display d=getWindowManager().getDefaultDisplay();Display.Mode now=d.getMode();float best=60;for(Display.Mode m:d.getSupportedModes())if(m.getPhysicalWidth()==now.getPhysicalWidth()&&m.getPhysicalHeight()==now.getPhysicalHeight())best=Math.max(best,m.getRefreshRate());return Math.max(30,Math.min(240,Math.round(best)));}
    private void applyRefresh(){
        int target=selectedHz();
        Display display=getWindowManager().getDefaultDisplay();Display.Mode current=display.getMode(),best=current;float distance=Float.MAX_VALUE;
        for(Display.Mode candidate:display.getSupportedModes())if(candidate.getPhysicalWidth()==current.getPhysicalWidth()&&candidate.getPhysicalHeight()==current.getPhysicalHeight()){
            float delta=Math.abs(candidate.getRefreshRate()-target);if(delta<distance){distance=delta;best=candidate;}
        }
        WindowManager.LayoutParams params=getWindow().getAttributes();params.preferredDisplayModeId=best.getModeId();params.preferredRefreshRate=target;getWindow().setAttributes(params);
        if(Build.VERSION.SDK_INT>=30&&surface.getHolder().getSurface().isValid())surface.getHolder().getSurface().setFrameRate(target,Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        if(!disposed){final float hz=display.getRefreshRate();worker.execute(()->{nativeOutput(handle,target);nativeDisplayHz(handle,hz);});}
    }
    private void remember(int f,int b){preferences.edit().putInt("frequency",f).putInt("band",b).apply();}
    private void show(String message){ui.post(()->{if(!disposed)status.setText(message);});}
    private int mhz(){int f=Integer.parseInt(frequency.getText().toString());if(f<5362||f>5945)throw new IllegalArgumentException();return f;}
    private void request(){
        if(running||permissionPending)return;
        for(UsbDevice d:usb.getDeviceList().values())if(isAdapter(d)){
            if(usb.hasPermission(d))open(d);
            else{permissionPending=true;PendingIntent p=PendingIntent.getBroadcast(this,0,new Intent(PERMISSION).setPackage(getPackageName()),PendingIntent.FLAG_UPDATE_CURRENT|PendingIntent.FLAG_MUTABLE);usb.requestPermission(d,p);}
            return;
        }
        show("AX1672 (0e8d:7961)가 없습니다. USB 3 OTG 연결을 확인하세요.");
    }
    private void open(UsbDevice d){
        if(running||!foreground)return;
        final int f;try{f=mhz();}catch(Exception e){show("5362~5945 MHz 주파수를 입력하세요.");return;}
        final int m=mode.getSelectedItemPosition(),dv=diversity.getSelectedItemPosition(),r=(m>0||dv>0||offsetTune.isChecked())?40:rate.getSelectedItemPosition()==0?20:40,g=gain.getSelectedItemPosition(),c=chain.getSelectedItemPosition();
        final boolean useComb=comb.isChecked(),useAgc=agc.isChecked();final int selectedBand=band.getSelectedItemPosition();
        saveSettings();final boolean useLowLatency=lowLatency.isChecked();final boolean monitorSound=audioMonitor.isChecked();final int soundMode=mode.getSelectedItemPosition()==0?audioMode.getSelectedItemPosition():0;
        final boolean smoothing=smooth.isChecked(),holding=torn.isChecked(),hiding=hdzHide.isChecked(),showOsd=osd.isChecked(),follow=gainFollow.isChecked(),offset=offsetTune.isChecked();
        diagnostics.event("start_request",DiagnosticLog.object("frequency_mhz",f,"mode",m,"rate_msps",r,"gain_lpf",g,"chain",c,"diversity",dv,"comb",useComb,"auto_gain",useAgc,"output_hz",selectedHz(),"smooth",smoothing,"hold_torn",holding,"hdz_hide",hiding,"show_osd",showOsd,"gain_follow",follow,"offset_tune",offset,"audio_mode",soundMode,"low_latency",useLowLatency));
        videoAspect=m==0?(aspect.getSelectedItemPosition()==0?4.0/3:16.0/9):4.0/3;layoutVideo();
        running=true;receiveStarted=lastSampleProgress=SystemClock.elapsedRealtime();lastSamples=-1;lastTelemetry=0;controls(true);show("USB 수신기 초기화 중…");
        worker.execute(()->{
            nativeStop(handle);if(connection!=null)connection.close();connection=usb.openDevice(d);
            radioAudio.stop();nativeAudioMode(handle,soundMode);nativeSignal(handle,follow,offset);nativePicture(handle,smoothing,holding,hiding,showOsd);
            int rc=connection==null?-3:nativeStart(handle,connection.getFileDescriptor(),f,r,m,g,c,dv,useComb,useAgc,useLowLatency);
            diagnostics.event("start_result",DiagnosticLog.object("code",rc));if(rc==0){remember(f,selectedBand);if(soundMode>0){radioAudio.monitor(monitorSound);radioAudio.start();}}
            if(rc!=0){if(connection!=null){connection.close();connection=null;}running=false;show("초기화 실패 ("+rc+"). -3: 권한, -4: 다른 드라이버 사용 중, -8: USB 3/장치 지원, -9: 동글 재연결 필요.");ui.post(()->controls(false));}
        });
    }
    private void tune(){
        final int f;try{f=mhz();}catch(Exception e){show("주파수 범위를 확인하세요.");return;}
        final int selectedBand=band.getSelectedItemPosition();cancelScan(false);dvr.stop();autoSuppressed=false;
        if(running)worker.execute(()->{int rc=nativeTune(handle,f);diagnostics.event("tune",DiagnosticLog.object("frequency_mhz",f,"code",rc));if(rc==0)remember(f,selectedBand);else show("채널 변경 실패: "+rc);});
        else remember(f,selectedBand);
    }
    private void stopReceiver(){if(!rescuing)recovering=false;performanceWarnings.reset();lastPerformanceWarning="";ui.removeCallbacks(recoverReceiver);cancelScan(false);dvr.stop();boolean wasRunning=running;running=false;if(overlay!=null){overlay.setText("영상 신호 대기");overlay.setVisibility(View.VISIBLE);}controls(false);worker.execute(()->{radioAudio.stop();nativeStop(handle);finishCapture();if(connection!=null){connection.close();connection=null;}if(wasRunning)diagnostics.event("stop",DiagnosticLog.object());show("수신을 종료했습니다.");});}
    private final Runnable poll=new Runnable(){public void run(){if(!foreground||disposed)return;if(running&&!recovering&&pollBusy.compareAndSet(false,true))telemetry.execute(()->{try{
        String s=nativeStatus(handle);boolean live=nativeVideoLive(handle);if(!recovering)show(s);
        boolean locked=false;String renderState="렌더링 상태 확인 중";
        try{JSONObject data=new JSONObject(nativeDiagnostics(handle));PowerManager power=(PowerManager)getSystemService(POWER_SERVICE);if(power!=null){data.put("power_save",power.isPowerSaveMode());data.put("thermal_status",power.getCurrentThermalStatus());}latest=data;lastTelemetry=SystemClock.elapsedRealtime();data.put("control_busy_ms",worker.busyMillis());diagnostics.event("telemetry",data);locked=data.optBoolean("locked");JSONObject renderer=data.optJSONObject("renderer");boolean front=renderer!=null&&renderer.optBoolean("front");renderState=front?"프런트 버퍼 적용 중":data.optBoolean("front_requested")?"프런트 버퍼 미적용/확인 중 · 일반 GPU 렌더링":"일반 GPU 렌더링";}catch(Exception e){diagnostics.event("diagnostic_error",DiagnosticLog.object("error",e.toString()));}
        final boolean synchronizedVideo=locked;final String rendering=renderState;
        ui.post(()->{if(!disposed&&!recovering&&!rescuing&&running){
            float refresh=getWindowManager().getDefaultDisplay().getRefreshRate();if(Math.abs(refresh-observedRefreshHz)>.1f){observedRefreshHz=refresh;worker.execute(()->nativeDisplayHz(handle,refresh));diagnostics.event("display_refresh",DiagnosticLog.object("hz",refresh));}
            rendererStatus.setText(rendering+String.format(Locale.US," · 화면 %.0f Hz · IQ/영상 큐 %.1f/%.1f ms",refresh,latest.optDouble("iq_queue_ms"),latest.optDouble("decode_queue_ms")));updateFeatures(live,synchronizedVideo);
            String warning=performanceWarnings.update(latest.optBoolean("power_save"),latest.optInt("thermal_status"),latest.optDouble("iq_queue_ms"),latest.optDouble("decode_queue_ms"),latest.optLong("drops")+latest.optLong("decode_drops"));
            if(!warning.equals(lastPerformanceWarning)){lastPerformanceWarning=warning;diagnostics.event("performance_warning",DiagnosticLog.object("message",warning));}
            String signal=live?(synchronizedVideo?"":"약한 신호 · 동기 불안정"):"새 프레임 없음 · 신호 재탐색 중";
            overlay.setText(signal+(signal.isEmpty()||warning.isEmpty()?"":"\n")+warning);
            if(!warning.isEmpty())rendererStatus.append(" · "+warning.replace('\n',' '));
            overlay.setBackgroundColor(live?Color.TRANSPARENT:0xaa05090d);
            overlay.setGravity(live?Gravity.TOP|Gravity.CENTER_HORIZONTAL:Gravity.CENTER);
            overlay.setVisibility(live&&synchronizedVideo&&warning.isEmpty()?View.GONE:View.VISIBLE);logPath.setText(diagnostics.description());
        }});
    }finally{pollBusy.set(false);}});
    if(running&&!recovering&&maintenanceBusy.compareAndSet(false,true))worker.execute(()->{try{if(running){finishCapture();usbMaintenanceStarted=SystemClock.elapsedRealtime();nativeProtect(handle);}}finally{usbMaintenanceStarted=0;maintenanceBusy.set(false);}});
    ui.postDelayed(this,700);}};
    private final Runnable watchdog=new Runnable(){public void run(){
        if(disposed||!foreground||rescuing)return;
        recordingOverlay.setText(dvr.active()?dvr.progress():"");recordingOverlay.setVisibility(dvr.active()?View.VISIBLE:View.GONE);overlay.setPadding(0,dvr.active()?dp(38):0,0,0);
        long now=SystemClock.elapsedRealtime();
        if(recovering){if(now>=recoveryDeadline)hardRecovery();}
        else if(running&&!scanning&&stallRecovery.isChecked()&&now-receiveStarted>15000){
            long samples=latest.optLong("samples",0);
            if(samples!=lastSamples){lastSamples=samples;lastSampleProgress=now;}
            String reason=ReceiverWatchdog.reason(now-receiveStarted,usbMaintenanceStarted==0?0:now-usbMaintenanceStarted,now-lastTelemetry,now-lastSampleProgress);
            if(!reason.isEmpty())beginRecovery(reason,now);
        }
        ui.postDelayed(this,500);
    }};
    private void beginRecovery(String reason,long now){
        long window=preferences.getLong("recovery_window",0);int count=preferences.getInt("recovery_count",0);
        if(now<window||now-window>300000){window=now;count=0;}
        if(count>=3){show("자동 복구 3회 실패 · 동글/케이블 확인 후 수동 재시작하세요.");stallRecovery.setChecked(false);return;}
        preferences.edit().putLong("recovery_window",window).putInt("recovery_count",count+1).commit();
        recovering=true;recoveryDeadline=now+7000;diagnostics.event("watchdog_recovery",DiagnosticLog.object("reason",reason,"control_busy_ms",worker.busyMillis(),"recording",dvr.active()));
        show("수신 응답 없음 · 복구 중…");dvr.stop();
        worker.execute(()->{radioAudio.stop();nativeStop(handle);if(connection!=null){connection.close();connection=null;}
            ui.post(()->{if(!disposed&&foreground&&recovering&&!rescuing){recovering=false;running=false;controls(false);request();}});
        });
    }
    private void hardRecovery(){
        rescuing=true;saveSettings();diagnostics.event("watchdog_process_restart",DiagnosticLog.object("recording_unfinished",dvr.active()));
        // Flush preferences before the independent rescue process kills this one.
        preferences.edit().putLong("last_hard_recovery",SystemClock.elapsedRealtime()).commit();
        startActivity(new Intent(this,RecoveryActivity.class).putExtra("old_pid",android.os.Process.myPid()));
    }
    private void toggleFit(){fit.setSelection((fit.getSelectedItemPosition()+1)%3);}
    private void layoutVideo(){
        if(screen==null||surface==null)return;
        FrameLayout.LayoutParams old=(FrameLayout.LayoutParams)surface.getLayoutParams();
        if(old.width!=-1||old.height!=-1)surface.setLayoutParams(new FrameLayout.LayoutParams(-1,-1));
        if(aspect!=null)applyView();
    }
    private void setFullscreen(boolean enabled){
        if(fullscreen==enabled)return;if(enabled)orientationBeforeFullscreen=getRequestedOrientation();fullscreen=enabled;
        ui.removeCallbacks(hideControls);
        ((android.view.ViewGroup)screen.getParent()).removeView(screen);
        if(enabled){scroll.setVisibility(View.GONE);container.addView(screen,new FrameLayout.LayoutParams(-1,-1));screen.addView(fullControls,new FrameLayout.LayoutParams(-1,-2,Gravity.BOTTOM|Gravity.CENTER_HORIZONTAL));}
        else{screen.removeView(fullControls);root.addView(screen,2,new LinearLayout.LayoutParams(-1,dp(260)));scroll.setVisibility(View.VISIBLE);setRequestedOrientation(orientationBeforeFullscreen);}
        if(enabled)showFullControls();systemBars();screen.post(this::layoutVideo);diagnostics.event("fullscreen",DiagnosticLog.object("enabled",enabled,"fit",fit.getSelectedItemPosition(),"goggles",goggles.isChecked()));
    }
    private void systemBars(){
        if(Build.VERSION.SDK_INT>=30){android.view.WindowInsetsController c=getWindow().getInsetsController();if(c!=null){c.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);if(fullscreen)c.hide(WindowInsets.Type.systemBars());else c.show(WindowInsets.Type.systemBars());}}
        else getWindow().getDecorView().setSystemUiVisibility(fullscreen?View.SYSTEM_UI_FLAG_FULLSCREEN|View.SYSTEM_UI_FLAG_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY:View.SYSTEM_UI_FLAG_VISIBLE);
    }
    @Override public void onBackPressed(){if(fullscreen)setFullscreen(false);else super.onBackPressed();}
    @Override public void onConfigurationChanged(Configuration config){super.onConfigurationChanged(config);diagnostics.event("configuration_changed",DiagnosticLog.object("orientation",config.orientation,"width_dp",config.screenWidthDp,"height_dp",config.screenHeightDp));systemBars();screen.post(()->{if(!disposed){layoutVideo();applyRefresh();}});}
    private android.net.Uri recordingFolder(){String value=preferences.getString("recording_folder","");return value.isEmpty()?null:android.net.Uri.parse(value);}
    private void updateRecordingPath(){android.net.Uri folder=recordingFolder();recordingPath.setText("녹화 저장: "+(folder==null?"Movies/AX1672":DocumentsContract.getTreeDocumentId(folder)));}
    private void setRecordingFolder(android.net.Uri folder){
        android.net.Uri previous=recordingFolder();preferences.edit().putString("recording_folder",folder==null?"":folder.toString()).apply();
        if(previous!=null&&!previous.equals(folder))try{getContentResolver().releasePersistableUriPermission(previous,Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION);}catch(SecurityException ignored){}
        updateRecordingPath();diagnostics.event("recording_folder",DiagnosticLog.object("uri",folder==null?"Movies/AX1672":folder.toString()));
    }
    private void openRecordingFolder(){
        android.net.Uri folder=recordingFolder();
        try{if(folder==null)startActivity(new Intent(Intent.ACTION_VIEW,MediaStore.Video.Media.EXTERNAL_CONTENT_URI));else startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(DocumentsContract.buildDocumentUriUsingTree(folder,DocumentsContract.getTreeDocumentId(folder)),DocumentsContract.Document.MIME_TYPE_DIR).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));}
        catch(ActivityNotFoundException e){show("파일 앱에서 "+(folder==null?"Movies/AX1672":DocumentsContract.getTreeDocumentId(folder))+" 폴더를 여세요.");}
    }
    private void chooseRecordingFolder(){
        if(dvr.active()){show("녹화를 종료한 뒤 저장 폴더를 변경하세요.");return;}
        new AlertDialog.Builder(this).setTitle("녹화 저장 폴더").setItems(new String[]{"기본 폴더: Movies/AX1672","다른 폴더 선택 (수신 종료 후 선택)"},(dialog,which)->{
            if(which==0){setRecordingFolder(null);return;}
            Intent intent=new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION|Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
            android.net.Uri existing=recordingFolder();if(existing!=null)intent.putExtra(DocumentsContract.EXTRA_INITIAL_URI,existing);
            try{startActivityForResult(intent,PICK_RECORDING_FOLDER);}catch(ActivityNotFoundException e){show("폴더 선택 앱을 찾을 수 없습니다.");}
        }).show();
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request!=PICK_RECORDING_FOLDER||result!=RESULT_OK||data==null||data.getData()==null)return;
        android.net.Uri folder=data.getData();int flags=data.getFlags()&(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        try{if(flags!=(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION)||!DocumentsContract.isTreeUri(folder))throw new SecurityException("쓰기 가능한 폴더를 선택하세요");getContentResolver().takePersistableUriPermission(folder,Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION);setRecordingFolder(folder);show("녹화 저장 폴더 변경 완료");}catch(Exception e){show("폴더 권한 저장 실패: "+e.getMessage());}
    }
    private void chooseLog(boolean share){
        worker.execute(()->{
            android.net.Uri download=null;
            try{
                File[] files=diagnostics.files();if(files.length==0)throw new IOException("저장된 로그가 없습니다.");
                File copy=diagnostics.snapshot(this);
                if(share){ui.post(()->{if(disposed)return;android.net.Uri uri=androidx.core.content.FileProvider.getUriForFile(this,getPackageName()+".logs",copy);Intent intent=new Intent(Intent.ACTION_SEND).setType("application/octet-stream").putExtra(Intent.EXTRA_STREAM,uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);intent.setClipData(ClipData.newRawUri("통합 진단 로그",uri));startActivity(Intent.createChooser(intent,"통합 로그 공유"));});return;}
                ContentValues values=new ContentValues();values.put(MediaStore.Downloads.DISPLAY_NAME,copy.getName());values.put(MediaStore.Downloads.MIME_TYPE,"application/octet-stream");values.put(MediaStore.Downloads.RELATIVE_PATH,Environment.DIRECTORY_DOWNLOADS);values.put(MediaStore.Downloads.IS_PENDING,1);
                download=getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI,values);if(download==null)throw new IOException("Download 파일 생성 실패");
                try(InputStream in=new FileInputStream(copy);OutputStream out=getContentResolver().openOutputStream(download,"w")){if(out==null)throw new IOException("Download 파일 열기 실패");DiagnosticLog.copy(in,out);}
                ContentValues done=new ContentValues();done.put(MediaStore.Downloads.IS_PENDING,0);if(getContentResolver().update(download,done,null,null)<1)throw new IOException("Download 파일 공개 실패");
                diagnostics.event("log_saved",DiagnosticLog.object("file",copy.getName(),"bytes",copy.length()));show("로그 저장 완료 · Download/"+copy.getName());
            }catch(Exception e){if(download!=null)try{getContentResolver().delete(download,null,null);}catch(Exception ignored){}show("로그 저장/공유 실패: "+e.getMessage());}
        });
    }
    @Override protected void onResume(){super.onResume();foreground=true;systemBars();ui.removeCallbacks(poll);ui.post(poll);ui.removeCallbacks(watchdog);ui.post(watchdog);
        if(getIntent().getBooleanExtra("watchdog_resume",false)){getIntent().removeExtra("watchdog_resume");ui.postDelayed(this::request,1000);}if(resumeWanted&&autoResume!=null&&autoResume.isChecked()){resumeWanted=false;ui.postDelayed(this::request,500);}}
    @Override protected void onPause(){saveSettings();resumeWanted=running;foreground=false;ui.removeCallbacks(poll);ui.removeCallbacks(watchdog);if(!rescuing)stopReceiver();super.onPause();}
    @Override protected void onDestroy(){ui.removeCallbacks(hideControls);nativeSurface(handle,null);disposed=true;ui.removeCallbacks(watchdog);telemetry.shutdown();unregisterReceiver(events);scanner.shutdown();worker.execute(()->{try{while(!telemetry.awaitTermination(1,TimeUnit.SECONDS)){}while(!scanner.awaitTermination(1,TimeUnit.SECONDS))scanner.shutdownNow();}catch(InterruptedException e){Thread.currentThread().interrupt();}dvr.close();radioAudio.stop();nativeDestroy(handle);diagnostics.event("app_close",DiagnosticLog.object());diagnostics.close();});worker.shutdown();super.onDestroy();}
    @Override public void surfaceCreated(SurfaceHolder h){if(disposed)return;nativeSurface(handle,h.getSurface());diagnostics.event("surface_created",DiagnosticLog.object());if(output!=null)applyRefresh();}
    @Override public void surfaceChanged(SurfaceHolder h,int format,int w,int height){
        if(disposed||!h.getSurface().isValid())return;
        // Rebuild the EGL/front-buffer target even when Android keeps the Surface
        // object while changing its dimensions. Do not restart the USB receiver.
        nativeSurface(handle,h.getSurface());layoutVideo();applyRefresh();
        diagnostics.event("surface_changed",DiagnosticLog.object("width",w,"height",height,"format",format));
    }
    @Override public void surfaceDestroyed(SurfaceHolder h){if(!disposed){nativeSurface(handle,null);diagnostics.event("surface_destroyed",DiagnosticLog.object());}}
}
