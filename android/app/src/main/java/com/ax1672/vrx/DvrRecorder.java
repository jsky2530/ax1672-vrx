// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
import android.content.*;
import android.media.*;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.MediaStore;
import android.provider.DocumentsContract;
import android.view.Surface;
import com.fpvdroid.app.DvrInput;
import java.io.*;
import java.nio.ByteBuffer;
import java.text.SimpleDateFormat;
import java.util.*;
import java.util.concurrent.*;

/** Hardware encoder and scoped-storage MP4, fed by fpvDROID's original GPU DVR queue. */
final class DvrRecorder {
 interface Listener {void changed(boolean active,String message);}
 private final Context context;private final DiagnosticLog logs;private final Listener listener;
 private final ExecutorService recorder=Executors.newSingleThreadExecutor();
 private volatile long elapsedUs=0,encodedBytes=0;
 String progress(){long seconds=elapsedUs/1000000;return (stop?"● 저장 중":"● REC")+String.format(Locale.US,"  %02d:%02d  ·  약 %.1f MB",seconds/60,seconds%60,encodedBytes/1000000.0);}
 private volatile boolean active=false,stop=false;private long session;private Future<?> task;
 DvrRecorder(Context c,DiagnosticLog l,Listener listener){context=c.getApplicationContext();logs=l;this.listener=listener;}
 boolean active(){return active;}
 synchronized boolean start(int sw,int sh,double aspect,double fps,int mbps,boolean osd,RadioAudio audio,Uri folder){
  if(active||sw<=0||sh<=0)return false;active=true;stop=false;elapsedUs=0;encodedBytes=0;
  task=recorder.submit(()->record(sw,sh,aspect,fps,mbps,osd,audio,folder));return true;
 }
 synchronized void stop(){stop=true;if(session!=0)DvrInput.detach(session);}
 void close(){stop();Future<?> f=task;if(f!=null)try{f.get(15,TimeUnit.SECONDS);}catch(Exception ignored){}recorder.shutdown();}
 private synchronized void publish(long h){session=h;if(stop)DvrInput.detach(h);}
 private void record(int sw,int sh,double aspect,double fps,int mbps,boolean osd,RadioAudio audio,Uri folder){
  Aac aac=null;MediaCodec codec=null;MediaMuxer muxer=null;Surface surface=null;ParcelFileDescriptor fd=null;Uri uri=null;
  Thread feeder=null;boolean muxStarted=false,success=false;int samples=0,dropped=0;long h=0;String result="녹화 저장 실패";
  final String filename="AX1672-"+new SimpleDateFormat("yyyyMMdd-HHmmss-SSS",Locale.US).format(new Date())+".mp4";
  final String location=folder==null?"Movies/AX1672":DocumentsContract.getTreeDocumentId(folder);
  final java.util.concurrent.atomic.AtomicBoolean inputDone=new java.util.concurrent.atomic.AtomicBoolean(false);
  final java.util.concurrent.atomic.AtomicInteger inputResult=new java.util.concurrent.atomic.AtomicInteger(0);
  try{
   DvrInput.calmThread("ax1672-dvr");
   int rate=(int)Math.max(1,Math.min(120,Math.round(fps))),height=sh,width=((int)Math.round(height*aspect)+1)&~1;
   String chosen="";int[] sizes=null;
   for(String mime:new String[]{MediaFormat.MIMETYPE_VIDEO_HEVC,MediaFormat.MIMETYPE_VIDEO_AVC}){
    for(MediaCodecInfo info:new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos()){
     if(!info.isEncoder()||!info.isHardwareAccelerated()||!Arrays.asList(info.getSupportedTypes()).contains(mime))continue;
     MediaCodecInfo.VideoCapabilities caps=info.getCapabilitiesForType(mime).getVideoCapabilities();
     int wa=caps.getWidthAlignment(),ha=caps.getHeightAlignment();
     for(int[] shape:new int[][]{{width,height},{Math.max(wa,width/wa*wa),Math.max(ha,height/ha*ha)}}){
      if(!caps.areSizeAndRateSupported(shape[0],shape[1],rate))continue;
      MediaCodec trial=null;
      try{trial=MediaCodec.createByCodecName(info.getName());MediaFormat format=MediaFormat.createVideoFormat(mime,shape[0],shape[1]);
       format.setInteger(MediaFormat.KEY_COLOR_FORMAT,MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface);
       format.setInteger(MediaFormat.KEY_BIT_RATE,caps.getBitrateRange().clamp(mbps*1000000));format.setInteger(MediaFormat.KEY_FRAME_RATE,rate);format.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL,1);
       trial.configure(format,null,null,MediaCodec.CONFIGURE_FLAG_ENCODE);surface=trial.createInputSurface();trial.start();codec=trial;chosen=info.getName();sizes=shape;break;
      }catch(Exception e){if(surface!=null){surface.release();surface=null;}if(trial!=null)trial.release();}
     }
     if(codec!=null)break;
    }
    if(codec!=null)break;
   }
   if(codec==null)throw new IOException("이 해상도/FPS의 하드웨어 인코더가 없습니다");
   if(folder==null){
    ContentValues values=new ContentValues();values.put(MediaStore.Video.Media.DISPLAY_NAME,filename);values.put(MediaStore.Video.Media.MIME_TYPE,"video/mp4");values.put(MediaStore.Video.Media.RELATIVE_PATH,"Movies/AX1672");values.put(MediaStore.Video.Media.IS_PENDING,1);
    uri=context.getContentResolver().insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI,values);
   }else{
    Uri parent=DocumentsContract.buildDocumentUriUsingTree(folder,DocumentsContract.getTreeDocumentId(folder));
    uri=DocumentsContract.createDocument(context.getContentResolver(),parent,"video/mp4",filename.replace(".mp4",".recording.mp4"));
   }
   if(uri==null)throw new IOException("녹화 파일 생성 실패 · 저장 폴더 권한을 확인하세요");
   fd=context.getContentResolver().openFileDescriptor(uri,"rw");if(fd==null)throw new IOException("녹화 파일 열기 실패");muxer=new MediaMuxer(fd.getFileDescriptor(),MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
   if(audio!=null)aac=new Aac(audio,muxer);
   h=DvrInput.begin(sw,sh,osd);if(h==0)throw new IOException("DVR 초기화 실패");publish(h);
   final long input=h;final Surface destination=surface;final int ow=sizes[0],oh=sizes[1];
   logs.event("record_start",DiagnosticLog.object("codec",chosen,"source_width",sw,"source_height",sh,"width",ow,"height",oh,"fps",rate,"mbps",mbps,"osd",osd,"radio_audio",audio!=null,"folder",location));listener.changed(true,"녹화 중 · "+ow+"×"+oh+" · "+rate+" fps");
   feeder=new Thread(()->{try{DvrInput.calmThread("ax1672-dvr-input");if(!DvrInput.open(input,destination,ow,oh)){inputResult.set(-2);return;}inputResult.set(DvrInput.run(input));}catch(Throwable e){inputResult.set(-3);}finally{DvrInput.close(input);inputDone.set(true);}},"DVR-input");feeder.start();
   MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();int track=-1;boolean eos=false,eosSent=false;long deadline=Long.MAX_VALUE,firstPts=-1;
   while(!eos||(aac!=null&&!aac.eos)){
    if(stop)DvrInput.detach(h);
    if(inputDone.get()&&!eosSent){codec.signalEndOfInputStream();eosSent=true;deadline=System.nanoTime()+5_000_000_000L;}
    if(aac!=null){long before=aac.bytes;aac.pump(inputDone.get(),muxer,muxStarted);encodedBytes+=aac.bytes-before;}
    int index=eos?MediaCodec.INFO_TRY_AGAIN_LATER:codec.dequeueOutputBuffer(info,10000);
    if(index==MediaCodec.INFO_OUTPUT_FORMAT_CHANGED){if(muxStarted)throw new IOException("녹화 포맷 변경");track=muxer.addTrack(codec.getOutputFormat());muxer.start();muxStarted=true;}
    else if(index>=0){ByteBuffer buffer=codec.getOutputBuffer(index);if((info.flags&MediaCodec.BUFFER_FLAG_CODEC_CONFIG)!=0)info.size=0;
     if(info.size>0&&muxStarted&&buffer!=null){buffer.position(info.offset);buffer.limit(info.offset+info.size);muxer.writeSampleData(track,buffer,info);samples++;encodedBytes+=info.size;if(firstPts<0)firstPts=info.presentationTimeUs;elapsedUs=Math.max(elapsedUs,info.presentationTimeUs-firstPts);}
     eos=(info.flags&MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0;codec.releaseOutputBuffer(index,false);
    }
    if(eos&&aac!=null&&!aac.eos)Thread.sleep(1);
    if(System.nanoTime()>deadline)throw new IOException("인코더 종료 시간 초과");
   }
   if(inputResult.get()!=0)throw new IOException("DVR GPU 입력 오류 "+inputResult.get());
   if(samples==0)throw new IOException("저장할 프레임이 없습니다");muxer.stop();muxStarted=false;success=true;result="녹화 저장 완료 · "+location;
  }catch(Exception e){result="녹화 오류: "+e.getMessage();logs.event("record_error",DiagnosticLog.object("error",e.toString()));}
  finally{
   if(h!=0)DvrInput.detach(h);
   if(feeder!=null)try{feeder.join();}catch(InterruptedException e){Thread.currentThread().interrupt();}
   synchronized(this){session=0;if(h!=0)dropped=DvrInput.dispose(h);}
   if(aac!=null)aac.close();
   if(codec!=null){try{codec.stop();}catch(Exception ignored){}codec.release();}
   if(surface!=null)surface.release();if(muxer!=null){if(muxStarted)try{muxer.stop();}catch(Exception ignored){}muxer.release();}
   if(fd!=null)try{fd.close();}catch(IOException ignored){}
   if(uri!=null){try{
    if(success){
     if(folder==null){ContentValues ready=new ContentValues();ready.put(MediaStore.Video.Media.IS_PENDING,0);if(context.getContentResolver().update(uri,ready,null,null)<1)throw new IOException("파일 공개 실패");}
     else{Uri renamed=DocumentsContract.renameDocument(context.getContentResolver(),uri,filename);if(renamed==null)throw new IOException("녹화 파일 이름 확정 실패");uri=renamed;}
    }else if(folder==null)context.getContentResolver().delete(uri,null,null);else DocumentsContract.deleteDocument(context.getContentResolver(),uri);
   }catch(Exception e){success=false;result="녹화 파일 마무리 오류: "+e.getMessage();logs.event("record_finalize_error",DiagnosticLog.object("error",e.toString(),"uri",uri.toString()));}}

   logs.event("record_end",DiagnosticLog.object("saved",success,"frames",samples,"dropped",dropped,"folder",location,"uri",uri==null?"":uri.toString()));active=false;listener.changed(false,result);
  }
 }
 private static final class Aac {
  final MediaCodec codec;final RadioAudio source;int track;long samples=0,bytes=0;boolean eos=false,sentEos=false;short[] pending;
  Aac(RadioAudio source,MediaMuxer muxer)throws Exception{
   this.source=source;source.beginRecord();codec=MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC);
   try{MediaFormat format=MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC,48000,1);format.setInteger(MediaFormat.KEY_AAC_PROFILE,MediaCodecInfo.CodecProfileLevel.AACObjectLC);format.setInteger(MediaFormat.KEY_BIT_RATE,96000);format.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE,4096);codec.configure(format,null,null,MediaCodec.CONFIGURE_FLAG_ENCODE);codec.start();
    int input=codec.dequeueInputBuffer(1000000);if(input<0)throw new IOException("AAC 입력 초기화 실패");ByteBuffer b=codec.getInputBuffer(input);b.clear();for(int i=0;i<1024;i++)b.putShort((short)0);codec.queueInputBuffer(input,0,2048,0,0);samples=1024;
    MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();long end=System.nanoTime()+2_000_000_000L;
    while(true){int output=codec.dequeueOutputBuffer(info,10000);if(output==MediaCodec.INFO_OUTPUT_FORMAT_CHANGED){track=muxer.addTrack(codec.getOutputFormat());break;}if(output>=0)codec.releaseOutputBuffer(output,false);if(System.nanoTime()>end)throw new IOException("AAC 포맷 초기화 실패");}
   }catch(Exception e){codec.release();source.endRecord();throw e;}
  }
  void pump(boolean ending,MediaMuxer muxer,boolean started)throws Exception{
   if(!source.error().isEmpty())throw new IOException(source.error());
   if(!sentEos){if(pending==null&&!ending)pending=source.read(1024);if(ending||(pending!=null&&pending.length>0)){int input=codec.dequeueInputBuffer(0);if(input>=0){ByteBuffer b=codec.getInputBuffer(input);b.clear();b.order(java.nio.ByteOrder.LITTLE_ENDIAN);int length=ending?0:pending.length;for(int i=0;i<length;i++)b.putShort(pending[i]);codec.queueInputBuffer(input,0,length*2,samples*1000000/48000,ending?MediaCodec.BUFFER_FLAG_END_OF_STREAM:0);samples+=length;pending=null;if(ending)sentEos=true;}}else pending=null;}
   if(!started)return;MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();for(int n=0;n<8&&!eos;n++){int output=codec.dequeueOutputBuffer(info,0);if(output<0)break;ByteBuffer b=codec.getOutputBuffer(output);if((info.flags&MediaCodec.BUFFER_FLAG_CODEC_CONFIG)==0&&info.size>0&&b!=null){b.position(info.offset);b.limit(info.offset+info.size);muxer.writeSampleData(track,b,info);bytes+=info.size;}eos=(info.flags&MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0;codec.releaseOutputBuffer(output,false);}
  }
  void close(){source.endRecord();try{codec.stop();}catch(Exception ignored){}codec.release();}
 }

}
