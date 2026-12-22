// SPDX-License-Identifier: GPL-2.0-only
#include "receiver.h"
#include "screen.h"
#include "dvr.h"
#include <jni.h>
#include <android/native_window_jni.h>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <chrono>
namespace {
// One active receiver per process. Reports arrive outside the USB queue lock.
std::atomic<unsigned> usb_wake{4},usb_callback_samples{65536};
std::mutex usb_timing_mutex;
struct UsbTiming {uint64_t count=0;double mean_ms=0,max_ms=0;unsigned peak=0;std::chrono::steady_clock::time_point time{};} usb_timing;
void reset_usb_timing(bool low_latency,bool analog){
 usb_wake=low_latency&&analog?1:4;
 usb_callback_samples=low_latency&&analog?32768:65536;
 std::lock_guard lock(usb_timing_mutex);usb_timing={};
}
}
extern "C" unsigned vrx_usb_wake_count(){return usb_wake.load();}
extern "C" void vrx_usb_latency_report(uint64_t count,double mean_ms,double max_ms,unsigned peak){
 std::lock_guard lock(usb_timing_mutex);
 usb_timing={count,mean_ms,max_ms,peak,std::chrono::steady_clock::now()};
}
struct App {
 std::mutex frame_mutex;std::condition_variable snapshot_ready;
 std::atomic<bool> snapshot_requested{false};uint64_t snapshot_generation=0;
 kp::Screen screen;
 std::atomic<bool> front_requested{false},record_enabled{false};
 kp::PictureBuffer dvr_picture;std::shared_ptr<const kp::PictureLayer> layer;
 int audio_mode=0;std::mutex audio_mutex;std::deque<int16_t> audio_queue;std::atomic<uint64_t> audio_dropped{0};
 bool smooth=true,hold_torn=false,hdz_hide=true,osd=true,gain_follow=false,offset_tune=false;
 std::vector<uint8_t> image;int width=0,height=0;
 std::atomic<int64_t> last_frame{0};
 std::atomic<int> output_fps{60};
 std::atomic<double> post_ms{0},host_age_ms{0};
 std::atomic<uint64_t> strip_posts{0},frame_posts{0};
 bool low_latency=true;
 std::chrono::steady_clock::time_point next_output{};
 bool display_field=true;
 vrx::Receiver receiver;
 App():receiver([](const uint8_t*,int,int){}) {
  receiver.set_audio_sink([this](const int16_t* pcm,size_t n){std::lock_guard l(audio_mutex);if(audio_queue.size()+n>24000){audio_dropped+=audio_queue.size();audio_queue.clear();}audio_queue.insert(audio_queue.end(),pcm,pcm+n);});
  receiver.set_frame_sink([this](const kp::Frame& f){
   const auto now=std::chrono::steady_clock::now();
   if(f.finished())last_frame=std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
   // Low latency posts each ready strip to Screen's bounded latest-picture queue.
   // Screen owns the GL thread; no second paced painter or repeat-frame timer.
   if(f.y0==0){auto period=std::chrono::nanoseconds(1000000000/output_fps.load());display_field=low_latency||now+period/4>=next_output;if(display_field)next_output=now+period;}
   if(display_field){kp::Frame shown=f;if(!osd)shown.layer.reset();const auto begin=std::chrono::steady_clock::now();screen.post(shown);post_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();if(f.times.t_first>0)host_age_ms=std::chrono::duration<double>(begin.time_since_epoch()).count()*1000-f.times.t_first*1000;if(f.y0>0||f.y1<f.height)strip_posts++;else frame_posts++;}
   if(!f.finished())return;
   if(record_enabled){if(!dvr_picture)dvr_picture=std::make_shared<std::vector<uint8_t>>();dvr_picture->resize(size_t(f.width)*f.height*4);f.copy_rows(dvr_picture->data(),0,f.height);kp::keep_dvr_picture(f,dvr_picture,0);}
   // Copy a complete image only when a screenshot is actually requested.
   if(snapshot_requested.exchange(false)){{std::lock_guard l(frame_mutex);image.resize(size_t(f.width)*f.height*4);f.copy_rows(image.data(),0,f.height);width=f.width;height=f.height;layer=osd?f.layer:nullptr;snapshot_generation++;}snapshot_ready.notify_all();}
  });
  kp::ViewOpts view;view.fit=kp::Fit::Stretch;screen.set_view(view);
 }
 ~App(){kp::end_dvr_clip();receiver.stop();set_surface(nullptr);}
 void set_surface(ANativeWindow* w){screen.set_window(w);}

};
static App* app(jlong h){return reinterpret_cast<App*>(h);}
extern "C" JNIEXPORT jlong JNICALL Java_com_ax1672_vrx_MainActivity_nativeCreate(JNIEnv*,jclass){return reinterpret_cast<jlong>(new App);}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeDestroy(JNIEnv*,jclass,jlong h){delete app(h);}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeSurface(JNIEnv* env,jclass,jlong h,jobject surface){app(h)->set_surface(surface?ANativeWindow_fromSurface(env,surface):nullptr);}
extern "C" JNIEXPORT jint JNICALL Java_com_ax1672_vrx_MainActivity_nativeStart(JNIEnv*,jclass,jlong h,jint fd,jint mhz,jint rate,jint mode,jint gain,jint chain,jint diversity,jboolean comb,jboolean agc,jboolean low_latency){app(h)->receiver.stop();reset_usb_timing(low_latency,mode==0);app(h)->last_frame=0;{std::lock_guard l(app(h)->audio_mutex);app(h)->audio_queue.clear();}app(h)->low_latency=low_latency;app(h)->next_output={};app(h)->post_ms=0;app(h)->host_age_ms=0;app(h)->strip_posts=0;app(h)->frame_posts=0;vrx::Config c;c.low_latency=low_latency;c.frequency=uint64_t(mhz)*1000000;c.rate=rate*1000000;c.hdz=mode>0;c.narrow=mode==2;c.lpf=gain;c.chain=chain;c.diversity=diversity;c.comb=comb;c.auto_gain=agc;c.smooth=app(h)->smooth;c.hold_torn=app(h)->hold_torn;c.hdz_hide=app(h)->hdz_hide;c.osd=app(h)->osd;c.audio=mode==0?app(h)->audio_mode:0;c.gain_follow=app(h)->gain_follow;c.offset_tune=app(h)->offset_tune;return app(h)->receiver.start(c,fd);}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeStop(JNIEnv*,jclass,jlong h){kp::end_dvr_clip();app(h)->receiver.stop();}
extern "C" JNIEXPORT jint JNICALL Java_com_ax1672_vrx_MainActivity_nativeTune(JNIEnv*,jclass,jlong h,jint mhz){kp::end_dvr_clip();auto *a=app(h);int rc=a->receiver.tune(uint64_t(mhz)*1000000);if(!rc){a->last_frame=0;std::lock_guard l(a->audio_mutex);a->audio_queue.clear();}return rc;}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeProtect(JNIEnv*,jclass,jlong h){app(h)->receiver.protect_gain();}
extern "C" JNIEXPORT jstring JNICALL Java_com_ax1672_vrx_MainActivity_nativeStatus(JNIEnv* env,jclass,jlong h){
 auto s=app(h)->receiver.stats();std::ostringstream out;out<<std::fixed<<std::setprecision(1);
 out<<(s.running?(s.locked?"영상 동기 확인":"영상 신호 대기"):"수신 정지")<<"\n"<<s.frequency/1000000<<" MHz · "<<s.msps<<" MS/s · "<<s.dbfs<<" dBFS\n"<<s.standard<<" · "<<s.decoder_fps<<" fps · 프레임 "<<s.frames<<" · IQ 유실 "<<s.drops<<" · 재동기 "<<s.recoveries;
 if(s.diversity)out<<"\n다이버시티 "<<s.diversity<<" · A "<<s.rssi_a<<" / B "<<s.rssi_b<<" dBFS · B 기여 "<<s.b_share*100<<"%";
 out<<"\n클리핑 "<<s.clip<<"% · 이득 "<<s.gain_lna<<"/"<<s.gain_lpf<<" · 보호 "<<s.gain_reductions<<"회";
 if(!s.error.empty())out<<"\n오류: "<<s.error<<" (동글을 뺐다가 다시 연결해 보세요.)";
 return env->NewStringUTF(out.str().c_str());
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_ax1672_vrx_MainActivity_nativeVideoLive(JNIEnv*,jclass,jlong h){
 auto *a=app(h);auto s=a->receiver.stats();auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
 return s.running&&a->last_frame.load()>0&&now-a->last_frame.load()<1500;
}

extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeOutput(JNIEnv*,jclass,jlong h,jint fps){if(fps>=30&&fps<=240)app(h)->output_fps=fps;}

extern "C" JNIEXPORT jstring JNICALL Java_com_ax1672_vrx_MainActivity_nativeDiagnostics(JNIEnv* env,jclass,jlong h){
 auto *a=app(h);auto s=a->receiver.stats();std::ostringstream out;out<<std::fixed<<std::setprecision(3);
 UsbTiming usb;{std::lock_guard lock(usb_timing_mutex);usb=usb_timing;}
 const double usb_age=usb.count?std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-usb.time).count():-1;
 auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
 out<<"{\"running\":"<<(s.running?"true":"false")<<",\"locked\":"<<(s.locked?"true":"false")
 <<",\"frequency_hz\":"<<s.frequency<<",\"decoder_fps\":"<<s.decoder_fps<<",\"output_target_hz\":"<<a->output_fps.load()
 <<",\"samples\":"<<s.samples<<",\"frames\":"<<s.frames<<",\"drops\":"<<s.drops<<",\"recoveries\":"<<s.recoveries
 <<",\"standard\":"<<std::quoted(s.standard)<<",\"msps\":"<<s.msps<<",\"dbfs\":"<<s.dbfs<<",\"clip_percent\":"<<s.clip<<",\"lock_score\":"<<s.lock
 <<",\"diversity\":"<<s.diversity<<",\"active_chain\":"<<s.active_chain<<",\"switches\":"<<s.switches
 <<",\"rssi_a\":"<<s.rssi_a<<",\"rssi_b\":"<<s.rssi_b<<",\"snr_a\":"<<s.snr_a<<",\"snr_b\":"<<s.snr_b
 <<",\"b_share\":"<<s.b_share<<",\"coherence\":"<<s.coherence<<",\"lag\":"<<s.lag
 <<",\"rf_offset_hz\":"<<s.rf_offset_hz<<",\"audio_input_drops\":"<<s.audio_input_drops<<",\"gain_lna\":"<<s.gain_lna<<",\"gain_lpf\":"<<s.gain_lpf<<",\"gain_reductions\":"<<s.gain_reductions
 <<",\"usb_reader\":\"cached_ownership_swap\",\"usb_wake_completions\":"<<usb_wake.load()
 <<",\"usb_callback_samples\":"<<usb_callback_samples.load()<<",\"usb_timing_age_ms\":"<<usb_age
 <<",\"usb_completion_count\":"<<usb.count<<",\"usb_completion_to_take_mean_ms\":"<<usb.mean_ms
 <<",\"usb_completion_to_take_max_ms\":"<<usb.max_ms<<",\"usb_queued_at_take_peak\":"<<usb.peak
 <<",\"iq_queue_ms\":"<<s.iq_queue_ms<<",\"iq_queue_peak_ms\":"<<s.iq_queue_peak_ms<<",\"iq_queue_blocks\":"<<s.iq_queue_blocks<<",\"iq_queue_peak_blocks\":"<<s.iq_queue_peak_blocks
 <<",\"dsp_block_ms\":"<<s.dsp_block_ms<<",\"dsp_peak_ms\":"<<s.dsp_peak_ms<<",\"screen_post_ms\":"<<a->post_ms.load()<<",\"host_to_post_ms\":"<<a->host_age_ms.load()<<",\"strip_posts\":"<<a->strip_posts.load()<<",\"frame_posts\":"<<a->frame_posts.load()<<",\"latency_origin\":\"host_callback_not_g2g\""

 <<",\"decode_queue_ms\":"<<s.decode_queue_ms<<",\"decode_queue_peak_ms\":"<<s.decode_queue_peak_ms<<",\"decode_block_ms\":"<<s.decode_block_ms<<",\"decode_peak_ms\":"<<s.decode_peak_ms<<",\"decode_drops\":"<<s.decode_drops<<",\"known_lost_samples\":"<<s.known_lost_samples<<",\"lines_lost\":"<<s.lines_lost<<",\"analog_resets\":"<<s.analog_resets<<",\"dsp_nice\":"<<s.dsp_nice<<",\"decode_nice\":"<<s.decode_nice<<",\"cpu_reapplied\":"<<s.cpu_reapplied
  <<",\"audio_queue_dropped\":"<<a->audio_dropped.load()<<",\"aspect\":"<<s.aspect<<",\"hdz_load\":"<<s.hdz_load<<",\"hdz_drops\":"<<s.hdz_drops<<",\"source_fps\":"<<s.source_fps<<",\"width\":"<<s.width<<",\"height\":"<<s.height<<",\"frame_age_ms\":"<<(a->last_frame.load()?now-a->last_frame.load():-1)
 <<",\"colour\":"<<(s.colour?"true":"false")<<",\"burst_error\":"<<s.burst_error<<",\"error\":\"";
 for(unsigned char c:s.error){if(c=='"'||c=='\\')out<<'\\';if(c>=32)out<<c;else out<<' ';}
 out<<"\",\"front_requested\":"<<(a->front_requested.load()?"true":"false")<<",\"renderer\":"<<a->screen.latency_json()<<"}";
 return env->NewStringUTF(out.str().c_str());
}

extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeFrontBuffer(JNIEnv*,jclass,jlong h,jboolean enabled){
 auto *a=app(h);a->front_requested=enabled;a->screen.set_strips(enabled);a->screen.allow_front_buffer(enabled);
}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeDisplayHz(JNIEnv*,jclass,jlong h,jfloat hz){app(h)->screen.set_display_hz(hz);}

extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativePicture(JNIEnv*,jclass,jlong h,jboolean smooth,jboolean torn,jboolean hide,jboolean osd){auto *a=app(h);a->smooth=smooth;a->hold_torn=torn;a->hdz_hide=hide;a->osd=osd;}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeView(JNIEnv*,jclass,jlong h,jfloat aspect,jint fit,jboolean stereo,jfloat scale,jfloat eye,jfloat x,jfloat y){kp::ViewOpts v;v.aspect=aspect;v.fit=static_cast<kp::Fit>(std::clamp(int(fit),0,2));v.stereo=stereo;v.scale=std::clamp(float(scale),.2f,2.f);v.eye_shift=eye;v.offset_x=x;v.offset_y=y;app(h)->screen.set_view(v);}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeRecordFeed(JNIEnv*,jclass,jlong h,jboolean enabled){app(h)->record_enabled=enabled;if(!enabled)kp::end_dvr_clip();}
extern "C" JNIEXPORT jboolean JNICALL Java_com_ax1672_vrx_MainActivity_nativeFont(JNIEnv* env,jclass,jlong h,jintArray pixels,jint w,jint height){if(!pixels||w<=0||height<=0||int64_t(w)*height>env->GetArrayLength(pixels))return false;auto *px=env->GetIntArrayElements(pixels,nullptr);bool ok=app(h)->receiver.osd_font(reinterpret_cast<uint32_t*>(px),w,height);env->ReleaseIntArrayElements(pixels,px,JNI_ABORT);return ok;}
extern "C" JNIEXPORT jint JNICALL Java_com_ax1672_vrx_MainActivity_nativeGain(JNIEnv*,jclass,jlong h,jint gain){return app(h)->receiver.gain(gain);}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeSpectrumRequest(JNIEnv*,jclass,jlong h){app(h)->receiver.request_spectrum();}
extern "C" JNIEXPORT jstring JNICALL Java_com_ax1672_vrx_MainActivity_nativeSpectrum(JNIEnv* env,jclass,jlong h){return env->NewStringUTF(app(h)->receiver.spectrum().c_str());}
extern "C" JNIEXPORT jboolean JNICALL Java_com_ax1672_vrx_MainActivity_nativeCapture(JNIEnv* env,jclass,jlong h,jstring path,jint seconds){const char* p=env->GetStringUTFChars(path,nullptr);bool ok=app(h)->receiver.capture_iq(p,seconds);env->ReleaseStringUTFChars(path,p);return ok;}
extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeCaptureStop(JNIEnv*,jclass,jlong h){app(h)->receiver.stop_iq();}
extern "C" JNIEXPORT jstring JNICALL Java_com_ax1672_vrx_MainActivity_nativeCaptureStatus(JNIEnv* env,jclass,jlong h){return env->NewStringUTF(app(h)->receiver.iq_status().c_str());}
extern "C" JNIEXPORT jintArray JNICALL Java_com_ax1672_vrx_MainActivity_nativeSnapshot(JNIEnv* env,jclass,jlong h){
 auto *a=app(h);auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();if(!a->last_frame.load()||now-a->last_frame.load()>1500)return nullptr;std::unique_lock l(a->frame_mutex);auto generation=a->snapshot_generation;a->snapshot_requested=true;
 if(!a->snapshot_ready.wait_for(l,std::chrono::milliseconds(500),[&]{return a->snapshot_generation!=generation;})){a->snapshot_requested=false;return nullptr;}if(a->image.empty())return nullptr;
 std::vector<jint> pixels(size_t(a->width)*a->height+2);pixels[0]=a->width;pixels[1]=a->height;
 for(size_t i=0;i<pixels.size()-2;i++){auto *p=&a->image[i*4];pixels[i+2]=0xff000000u|(uint32_t(p[0])<<16)|(uint32_t(p[1])<<8)|p[2];}
 if(a->layer){uint64_t version=0;a->layer->changes(version,[&](int lo,int hi,const uint8_t* src){for(int y=lo;y<hi;y++)for(int x=0;x<a->width;x++){auto *p=src+((y-lo)*a->width+x)*4;if(p[3])pixels[2+y*a->width+x]=0xff000000u|(uint32_t(p[0])<<16)|(uint32_t(p[1])<<8)|p[2];}});}
 jintArray result=env->NewIntArray(pixels.size());if(result)env->SetIntArrayRegion(result,0,pixels.size(),pixels.data());return result;
}

extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeSignal(JNIEnv*,jclass,jlong h,jboolean follow,jboolean offset){app(h)->gain_follow=follow;app(h)->offset_tune=offset;}

extern "C" JNIEXPORT void JNICALL Java_com_ax1672_vrx_MainActivity_nativeAudioMode(JNIEnv*,jclass,jlong h,jint mode){app(h)->audio_mode=std::clamp(int(mode),0,2);}
extern "C" JNIEXPORT jshortArray JNICALL Java_com_ax1672_vrx_MainActivity_nativeAudioRead(JNIEnv* env,jclass,jlong h){auto* a=app(h);std::lock_guard l(a->audio_mutex);size_t n=std::min<size_t>(a->audio_queue.size(),4096);std::vector<jshort> pcm(n);for(auto& sample:pcm){sample=a->audio_queue.front();a->audio_queue.pop_front();}auto result=env->NewShortArray(n);if(result)env->SetShortArrayRegion(result,0,n,pcm.data());return result;}

extern "C" JNIEXPORT jint JNICALL Java_com_ax1672_vrx_MainActivity_nativeWatchSystem(JNIEnv*,jclass,jlong h,jint mode){kp::end_dvr_clip();return app(h)->receiver.watch_system(mode);}
