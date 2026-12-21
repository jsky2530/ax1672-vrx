"""Execute production RadioAudio with a deterministic fake Android audio service.
This checks track ownership/lifecycle, not real Android/Discord routing.
"""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
java=root/'.tools/root/usr/lib/jvm/java-21-openjdk-amd64/bin'
files={
'android/content/Context.java':'''package android.content; public class Context {public static final String AUDIO_SERVICE="audio";public final android.media.AudioManager manager=new android.media.AudioManager();public Object getSystemService(String key){return manager;}}''',
'android/os/SystemClock.java':'''package android.os;public class SystemClock {public static long elapsedRealtime(){return System.nanoTime()/1000000;}}''',
'android/media/AudioManager.java':'''package android.media;public class AudioManager {public static final int MODE_NORMAL=0,MODE_IN_CALL=2,MODE_IN_COMMUNICATION=3;public volatile int mode;public int getMode(){return mode;}}''',
'android/media/AudioAttributes.java':'''package android.media;public class AudioAttributes {public static final int USAGE_MEDIA=1,CONTENT_TYPE_MOVIE=3,ALLOW_CAPTURE_BY_ALL=1;public static class Builder {public Builder setUsage(int v){return this;}public Builder setContentType(int v){return this;}public Builder setAllowedCapturePolicy(int v){return this;}public AudioAttributes build(){return new AudioAttributes();}}}''',
'android/media/AudioFormat.java':'''package android.media;public class AudioFormat {public static final int CHANNEL_OUT_MONO=4,ENCODING_PCM_16BIT=2;public static class Builder {public Builder setSampleRate(int v){return this;}public Builder setChannelMask(int v){return this;}public Builder setEncoding(int v){return this;}public AudioFormat build(){return new AudioFormat();}}}''',
'android/media/AudioDeviceInfo.java':'''package android.media;public class AudioDeviceInfo {public int getId(){return 1;}public int getType(){return 2;}}''',
'android/media/AudioTrack.java':'''package android.media;public class AudioTrack {
public static final int MODE_STREAM=1,STATE_INITIALIZED=1,WRITE_NON_BLOCKING=1,ERROR_DEAD_OBJECT=-6;
public static volatile int created,released;public static volatile boolean dead,blocked;
public static int getMinBufferSize(int a,int b,int c){return 4096;}
public int getState(){return STATE_INITIALIZED;}public void setVolume(float v){}public void play(){}public void pause(){}public void flush(){}public void release(){released++;}
public int write(short[] p,int offset,int count,int mode){if(dead){dead=false;return ERROR_DEAD_OBJECT;}return blocked?0:count;}
public AudioDeviceInfo getRoutedDevice(){return new AudioDeviceInfo();}public int getUnderrunCount(){return 0;}
public static class Builder {public Builder setAudioAttributes(AudioAttributes a){return this;}public Builder setAudioFormat(AudioFormat f){return this;}public Builder setBufferSizeInBytes(int n){return this;}public Builder setTransferMode(int n){return this;}public AudioTrack build(){created++;return new AudioTrack();}}
}''',
'com/ax1672/vrx/DiagnosticLog.java':'''package com.ax1672.vrx;class DiagnosticLog {static Object object(Object... v){return v;}void event(String name,Object data){}}''',
'com/ax1672/vrx/RadioAudioLifecycleTest.java':'''package com.ax1672.vrx;
import android.media.*;import java.util.function.BooleanSupplier;
public class RadioAudioLifecycleTest {
static void until(BooleanSupplier ready)throws Exception{long end=System.nanoTime()+2000000000L;while(!ready.getAsBoolean()){if(System.nanoTime()>end)throw new AssertionError("timed out");Thread.sleep(2);}}
public static void main(String[] args)throws Exception{
android.content.Context context=new android.content.Context();
RadioAudio audio=new RadioAudio(context,()->{try{Thread.sleep(2);}catch(InterruptedException e){Thread.currentThread().interrupt();}return new short[256];},new DiagnosticLog());
audio.monitor(false);audio.start();audio.beginRecord();Thread.sleep(40);assert AudioTrack.created==0;assert audio.read(1000).length>0;
audio.monitor(true);until(()->AudioTrack.created==1);
context.manager.mode=AudioManager.MODE_IN_COMMUNICATION;until(()->AudioTrack.released==1);Thread.sleep(30);assert AudioTrack.created==1;assert audio.read(1000).length>0;
audio.pauseForCall(false);until(()->AudioTrack.created==2);AudioTrack.dead=true;until(()->AudioTrack.created==3);assert audio.error().isEmpty();
AudioTrack.blocked=true;long start=System.nanoTime();audio.stop();assert System.nanoTime()-start<1000000000L;assert AudioTrack.created==AudioTrack.released;
System.out.println("PASS: monitor OFF has no track, call pause retains recording PCM, opt-out, dead-track recreation, blocked-write stop/releases");
}}
'''}
with tempfile.TemporaryDirectory(prefix='vrx-radio-test-') as temp:
 t=Path(temp)
 for name,text in files.items():
  p=t/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(text)
 sources=list(t.rglob('*.java'))+[root/'android/app/src/main/java/com/ax1672/vrx'/name for name in ['RadioAudio.java','PcmRing.java']]
 subprocess.run([str(java/'javac'),'-d',str(t/'classes'),*map(str,sources)],check=True)
 subprocess.run([str(java/'java'),'-ea','-cp',str(t/'classes'),'com.ax1672.vrx.RadioAudioLifecycleTest'],check=True,timeout=15)
