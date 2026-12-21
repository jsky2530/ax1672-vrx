// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
import android.content.Context;
import android.media.*;
import android.os.SystemClock;
import java.util.function.Supplier;
/** Radio PCM only; never opens the microphone or changes global call routing/focus. */
final class RadioAudio {
 private final Supplier<short[]> source;private final DiagnosticLog logs;private final AudioManager manager;
 private volatile boolean active=false,monitor=true,pauseForCall=true;private Thread thread;
 private final PcmRing recording=new PcmRing(48000);private boolean recordingOn=false;private volatile String error="";
 RadioAudio(Context context,Supplier<short[]> source,DiagnosticLog logs){this.source=source;this.logs=logs;manager=(AudioManager)context.getSystemService(Context.AUDIO_SERVICE);}
 synchronized void beginRecord(){recording.clear();recordingOn=true;}
 synchronized void endRecord(){recordingOn=false;recording.clear();}
 synchronized short[] read(int maximum){return recording.read(maximum);}
 void monitor(boolean on){monitor=on;}
 void pauseForCall(boolean on){pauseForCall=on;}
 String error(){return error;}
 private void release(AudioTrack track){if(track!=null){try{track.pause();track.flush();}catch(Exception ignored){}track.release();}}
 void start(){stop();active=true;error="";thread=new Thread(()->{
  AudioTrack track=null;int lastMode=-1,lastRoute=-1;long nextStatus=0,writeDrops=0;
  try{
   while(active){
    int mode=manager==null?AudioManager.MODE_NORMAL:manager.getMode();
    boolean output=monitor&&!(pauseForCall&&(mode==AudioManager.MODE_IN_COMMUNICATION||mode==AudioManager.MODE_IN_CALL));
    if(!output&&track!=null){release(track);track=null;logs.event("audio_playback",DiagnosticLog.object("active",false,"mode",mode,"reason",monitor?"call":"monitor_off"));}
    if(mode!=lastMode){logs.event("audio_mode",DiagnosticLog.object("mode",mode,"monitor",monitor,"pause_for_call",pauseForCall));lastMode=mode;}
    short[] pcm=source.get();if(pcm.length==0){Thread.sleep(5);continue;}
    synchronized(this){if(recordingOn&&recording.put(pcm))logs.event("audio_overrun",DiagnosticLog.object("samples",pcm.length));}
    if(!output)continue; // PCM recording remains independent from local playback.
    if(track==null){
     int bytes=Math.max(4096,AudioTrack.getMinBufferSize(48000,AudioFormat.CHANNEL_OUT_MONO,AudioFormat.ENCODING_PCM_16BIT));
     track=new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MOVIE).setAllowedCapturePolicy(AudioAttributes.ALLOW_CAPTURE_BY_ALL).build()).setAudioFormat(new AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setBufferSizeInBytes(bytes).setTransferMode(AudioTrack.MODE_STREAM).build();
     if(track.getState()!=AudioTrack.STATE_INITIALIZED)throw new IllegalStateException("AudioTrack initialization");
     track.setVolume(.25f);track.play();lastRoute=-1;logs.event("audio_playback",DiagnosticLog.object("active",true,"mode",mode));
    }
    int offset=0;long deadline=SystemClock.elapsedRealtime()+100;
    while(active&&monitor&&offset<pcm.length){
     int n=track.write(pcm,offset,pcm.length-offset,AudioTrack.WRITE_NON_BLOCKING);
     if(n==AudioTrack.ERROR_DEAD_OBJECT){release(track);track=null;logs.event("audio_track_recreate",DiagnosticLog.object());break;}
     if(n<0)throw new IllegalStateException("AudioTrack "+n);
     if(n==0){if(SystemClock.elapsedRealtime()>=deadline){writeDrops+=pcm.length-offset;break;}Thread.sleep(2);}else offset+=n;
    }
    long now=SystemClock.elapsedRealtime();
    if(track!=null&&now>=nextStatus){AudioDeviceInfo route=track.getRoutedDevice();int id=route==null?-1:route.getId();
     logs.event("audio_route",DiagnosticLog.object("device_id",id,"device_type",route==null?-1:route.getType(),"changed",id!=lastRoute,"mode",mode,"underruns",track.getUnderrunCount(),"write_dropped_samples",writeDrops));lastRoute=id;nextStatus=now+5000;}
   }
  }catch(Exception e){if(active){error=e.toString();logs.event("audio_error",DiagnosticLog.object("error",error));}}
  finally{release(track);}
 },"Radio-audio");thread.start();}
 void stop(){active=false;if(thread!=null){thread.interrupt();try{thread.join();}catch(InterruptedException e){Thread.currentThread().interrupt();}thread=null;}endRecord();}
}
