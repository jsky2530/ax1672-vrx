// SPDX-License-Identifier: GPL-2.0-only
#include "receiver.h"
#include "video.h"
#include "hdz/hdz.h"
#include "hdz/select.h"
#include "combine.h"
#include "level_meter.h"
#include "rssi_selector.h"
#include "audio_worker.h"
#include "analog_queue.h"
#include "thread_placement.h"
#include <sys/resource.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <iomanip>
#include "spectrum.h"
#include "digital.h"
#include "wifi.h"
#include <memory>
#ifdef __ANDROID__
extern "C" int birriasdr_open_android_fd(birriasdr_dev_t**,int);
#endif
namespace vrx {
using Clock=std::chrono::steady_clock;
int Receiver::start(const Config& c,int android_fd) {
 stop();
 std::lock_guard guard(lifecycle_);
 if(c.frequency<5362000000ULL || c.frequency>5945000000ULL || c.lpf<0 || c.lpf>15 || c.chain<0 || c.chain>1 || (c.rate!=20000000 && c.rate!=40000000) || c.diversity<0 || c.diversity>3 || (c.diversity && c.rate!=40000000) || (c.hdz && c.rate!=40000000) || (c.offset_tune && c.rate!=40000000)) return BIRRIASDR_ERROR_INVALID;
 cfg_=c;requested_system_=c.hdz?(c.narrow?2:1):0;gain_checked_=0;clip_streak_=weak_streak_=0;rf_offset_=c.offset_tune?(c.frequency>5940000000ULL?-4000000:4000000):0;
 {std::lock_guard l(stats_mutex_);stats_=Stats{};spectrum_json_="{}";spectrum_wanted_=false;stats_.frequency=c.frequency;stats_.diversity=c.diversity;stats_.active_chain=c.chain;stats_.gain_lpf=c.lpf;stats_.rf_offset_hz=rf_offset_;}
 int rc=0;
 if(c.replay.empty()) {
#ifdef __ANDROID__
  rc=birriasdr_open_android_fd(&dev_,android_fd);
#else
  (void)android_fd;
  // Select only the user's AX1672 model, not another supported SDR.
  int index=-1;
  for(int i=0,n=birriasdr_get_device_count();i<n;i++){birriasdr_device_info info{};if(!birriasdr_get_device_info(i,&info)&&info.vid==0x0e8d&&info.pid==0x7961){index=i;break;}}
  rc=index<0?BIRRIASDR_ERROR_NO_DEVICE:birriasdr_open(&dev_,index);
#endif
  auto apply=[&](int result){if(!rc && result)rc=result;};
  if(!rc){
   apply(birriasdr_set_center_freq(dev_,static_cast<uint64_t>(static_cast<int64_t>(c.frequency)+rf_offset_)));
   apply(birriasdr_set_sample_rate(dev_,c.rate));
   apply(birriasdr_set_tuner_bandwidth(dev_,c.rate));
   apply(birriasdr_set_receive_chain(dev_,c.diversity?BIRRIASDR_CHAIN_BOTH:c.chain));
   apply(birriasdr_set_tuner_gain_mode(dev_,1));
   birriasdr_gain g{5,static_cast<uint8_t>(c.lpf),0};
   apply(birriasdr_set_gain_codes(dev_,&g));
   apply(birriasdr_set_packet_detect_suppression(dev_,1));
   apply(birriasdr_set_recovery(dev_,8,recovery_cb,this));
  }
 }else if(!std::ifstream(c.replay,std::ios::binary)){rc=BIRRIASDR_ERROR_IO;}
 if(rc){if(dev_){birriasdr_close(dev_);dev_=nullptr;}std::lock_guard l(stats_mutex_);stats_.error=birriasdr_strerror(rc);return rc;}
 stop_=false;capture_done_=false;epoch_++;settle_=0;
 {std::lock_guard l(stats_mutex_);stats_.running=true;}
 decode_=std::thread(&Receiver::decode,this);
 capture_=std::thread(&Receiver::capture,this);
 return 0;
}
void Receiver::stop(){
 std::lock_guard guard(lifecycle_);
 stop_=true;
 if(dev_)birriasdr_cancel_async(dev_);
 ready_.notify_all();
 // Birria deliberately ignores cancellation while idle. A stop immediately
 // after start can race the capture thread entering read_async, so reassert
 // cancellation until that thread acknowledges exit. Never close its device
 // or detach the thread while it still owns USB transfers.
 while(capture_.joinable()&&!capture_done_){
  if(dev_)birriasdr_cancel_async(dev_);
  std::unique_lock lock(queue_mutex_);
  ready_.wait_for(lock,std::chrono::milliseconds(10),[&]{return capture_done_.load();});
 }
 if(capture_.joinable())capture_.join();
 iq_capture_.stop();
 ready_.notify_all();
 if(decode_.joinable())decode_.join();
 if(dev_){birriasdr_close(dev_);dev_=nullptr;}
 {std::lock_guard l(queue_mutex_);queue_.clear();}
 {std::lock_guard l(stats_mutex_);stats_.running=false;stats_.locked=false;}
}
Stats Receiver::stats(){std::lock_guard l(stats_mutex_);return stats_;}
void Receiver::gap(bool recovered){
 iq_capture_.abort("IQ capture interrupted by retune or USB recovery");
 {std::lock_guard l(queue_mutex_);queue_.clear();epoch_++;}
 {std::lock_guard l(stats_mutex_);stats_.locked=false;stats_.lock=0;if(recovered)stats_.recoveries++;}
}
int Receiver::tune(uint64_t hz){
 std::lock_guard guard(lifecycle_);
 if(hz<5362000000ULL||hz>5945000000ULL)return BIRRIASDR_ERROR_INVALID;
 if(!dev_||stop_||capture_done_)return BIRRIASDR_ERROR_STATE;
 // Discard the queued old channel and the transient; decode observes the epoch.
 settle_=static_cast<uint64_t>(cfg_.rate);
 int offset=cfg_.offset_tune?(hz>5940000000ULL?-4000000:4000000):0;
 int rc=birriasdr_set_center_freq(dev_,static_cast<uint64_t>(static_cast<int64_t>(hz)+offset));if(!rc)rf_offset_=offset;
 gap();settle_=static_cast<uint64_t>(cfg_.rate*(cfg_.diversity?2:1)/5);
 if(!rc){std::lock_guard l(stats_mutex_);stats_.frequency=hz;stats_.rf_offset_hz=rf_offset_;}
 return rc;
}
int Receiver::gain(int lpf){
 std::lock_guard guard(lifecycle_);
 if(lpf<0||lpf>15)return BIRRIASDR_ERROR_INVALID;
 if(!dev_||stop_||capture_done_)return BIRRIASDR_ERROR_STATE;
 birriasdr_gain g{5,static_cast<uint8_t>(lpf),0};return birriasdr_set_gain_codes(dev_,&g);
}
int Receiver::watch_system(int mode){std::lock_guard l(lifecycle_);if(mode<0||mode>2||(mode>0&&cfg_.rate!=40000000))return BIRRIASDR_ERROR_INVALID;if(stop_||capture_done_)return BIRRIASDR_ERROR_STATE;if(requested_system_.exchange(mode)!=mode)gap();return 0;}
void Receiver::protect_gain(){
 std::lock_guard guard(lifecycle_);
 if(!dev_||stop_||capture_done_)return;
 const double now=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
 if(now-gain_checked_<.25)return;
 gain_checked_=now;
 auto s=stats();
 clip_streak_=((cfg_.auto_gain||cfg_.gain_follow) && s.clip>.3)?clip_streak_+1:0;
 if(clip_streak_>=2){
  int gain=0;
  if(!birriasdr_get_tuner_gain(dev_,&gain)&&gain>0){
   int rc=birriasdr_set_tuner_gain(dev_,std::max(0,gain-60));
   if(!rc){std::lock_guard l(stats_mutex_);stats_.gain_reductions++;}
  }
  clip_streak_=0;
 }
 weak_streak_=(cfg_.gain_follow&&s.clip<.01&&std::max(s.rssi_a,s.rssi_b)<-27)?weak_streak_+1:0;
 if(weak_streak_>=8){int current=0;int n=birriasdr_get_tuner_gains(dev_,nullptr,0);if(n>0&&n<4096&&!birriasdr_get_tuner_gain(dev_,&current)){std::vector<int> gains(n);if(birriasdr_get_tuner_gains(dev_,gains.data(),gains.size())>0)birriasdr_set_tuner_gain(dev_,std::min(gains.back(),current+30));}weak_streak_=0;}
 birriasdr_gain codes{};int manual=0;
 if(!birriasdr_get_gain_codes(dev_,&codes,&manual)){std::lock_guard l(stats_mutex_);stats_.gain_lna=codes.lna;stats_.gain_lpf=codes.lpf;}
}
std::string Receiver::iq_status(){std::ostringstream out;out<<"{\"active\":"<<(iq_capture_.active()?"true":"false")<<",\"bytes\":"<<iq_capture_.bytes()<<",\"error\":"<<std::quoted(iq_capture_.error())<<"}";return out.str();}
void Receiver::samples_cb(const int16_t* iq,uint32_t n,uint64_t,void* self){static_cast<Receiver*>(self)->consume(iq,n);}
void Receiver::recovery_cb(const birriasdr_recovery_event*,void* self){static_cast<Receiver*>(self)->gap(true);}
void Receiver::consume(const int16_t* iq,uint32_t n){
 const auto arrived=Clock::now();
 if(stop_)return;
 {std::lock_guard l(stats_mutex_);stats_.samples+=n;}
 auto left=settle_.load();
 if(left){settle_.compare_exchange_strong(left,left>n?left-n:0);return;}
 iq_capture_.push(iq,n);
 auto buffer=iq_pool_.take();buffer.assign(iq,iq+2*n);
 {std::lock_guard l(queue_mutex_);
  Block incoming{std::move(buffer),epoch_.load(),arrived};
  // Bound desktop IQ wall age as well as block count. Under GUI/CPU pressure,
  // processing a 20-40 ms backlog adds delay and starves fresh USB work.
  while(!queue_.empty() && (queue_.size()>=24
#ifndef __ANDROID__
    || (requested_system_==0 && arrived-queue_.front().arrived>std::chrono::milliseconds(8))
#endif
  )){
   if(requested_system_==0){
    auto old=std::move(queue_.front());queue_.pop_front();
    auto& next=queue_.empty()?incoming:queue_.front();
    if(old.epoch==next.epoch)next.lost_samples+=old.lost_samples+old.iq.size()/(cfg_.diversity?4:2);
    iq_pool_.give(std::move(old.iq));
   }else{queue_.clear();epoch_++;incoming.epoch=epoch_;}
   std::lock_guard stats(stats_mutex_);stats_.drops++;
  }
  queue_.push_back(std::move(incoming));
 }
 ready_.notify_one();
}
void Receiver::capture(){
 // The libusb reader thread inherits this priority when read_async starts it.
 kp::boost_thread("ax-usb-read");
 int rc=0;
 unsigned callback_samples=65536;
#ifdef __ANDROID__
 // Smaller analog deliveries reduce packing wait. Preserve the existing HDZ
 // path and restore the original batching when low latency is switched off.
 if(cfg_.low_latency&&!cfg_.hdz)callback_samples=32768;
#endif
 if(cfg_.replay.empty()){if(!stop_)rc=birriasdr_read_async(dev_,samples_cb,this,96,callback_samples);}
 else {
  std::ifstream input(cfg_.replay,std::ios::binary);std::vector<int16_t> data(131072);
  auto deadline=Clock::now();
  while(!stop_){
   input.read(reinterpret_cast<char*>(data.data()),data.size()*2);auto bytes=input.gcount();
   if(bytes==0){input.clear();input.seekg(0);if(cfg_.hdz)gap();continue;}
   if(bytes%4){rc=BIRRIASDR_ERROR_PROTOCOL;break;}
   consume(data.data(),static_cast<uint32_t>(bytes/4));
   deadline+=std::chrono::nanoseconds(static_cast<int64_t>(1e9*(bytes/4)/(cfg_.rate*(cfg_.diversity?2:1))));
   std::this_thread::sleep_until(deadline);
  }
 }
 iq_capture_.abort("IQ stream ended before the requested capture budget");
 capture_done_=true;ready_.notify_all();
 {std::lock_guard l(stats_mutex_);stats_.running=false;stats_.locked=false;if(rc&&!stop_)stats_.error=birriasdr_strerror(rc);}
}
void Receiver::decode(){
 bool hdz_mode=cfg_.hdz;uint64_t system_epoch=UINT64_MAX;
 auto hd_band=cfg_.narrow?hdz::Band::Narrow:hdz::Band::Wide;
 uint64_t current=UINT64_MAX;std::shared_ptr<kp::FrontEnd> analog;std::unique_ptr<kp::HdzWatchAx> hd;
 auto last=Clock::now();uint64_t previous=0,previous_frames=0;
 kp::Combiner combiner(cfg_.rate);RssiSelector rssi(cfg_.rate);
 const bool dual=cfg_.diversity!=0;
 std::vector<kp::cf> spectrum_samples;bool collecting=false;uint64_t spectrum_serial=0;
 kp::DigitalScan digital_scan;
 kp::WifiWatch wifi(5340e6,5960e6,156250);
 std::unique_ptr<AudioWorker> audio;
 if(cfg_.audio&&audio_sink_)audio=std::make_unique<AudioWorker>(20000000,cfg_.audio==1?6500000:6000000,[this](const int16_t* data,size_t n,uint64_t epoch){if(!stop_&&epoch==epoch_)audio_sink_(data,n);});

 std::mutex frame_delivery_mutex;
 auto frame=[&](const kp::Frame& f,uint64_t source_epoch){
  std::lock_guard delivery(frame_delivery_mutex);if(stop_||source_epoch!=epoch_)return;
  if(frame_sink_)frame_sink_(f);
  if(f.finished()){sink_(f.data,f.width,f.height);std::lock_guard l(stats_mutex_);stats_.frames++;stats_.width=f.width;stats_.height=f.height;}
 };
 // Each FrontEnd has a single demod owner and a single decode owner, as upstream.
 // The worker is joined before frame callbacks and their captured state disappear.
 AnalogQueue video_queue;
 std::thread video_thread([&]{
  kp::CoreKeeper cores;bool placed=false;auto next_check=Clock::now();
  AnalogQueue::Block block;
  while(video_queue.pop(block)){
   if(stop_||block.epoch!=epoch_){video_queue.recycle(std::move(block));continue;}
   if(!placed){kp::boost_thread("ax-video");cores=kp::CoreKeeper("ax-video",true);placed=true;
    std::lock_guard lock(stats_mutex_);stats_.decode_nice=getpriority(PRIO_PROCESS,0);}
   const auto begin=Clock::now();bool reapplied=false;
   if(begin>=next_check){reapplied=cores.look();next_check=begin+std::chrono::seconds(1);}
   if(block.lost>uint64_t(block.decoder->fs_demod()*kp::FrontEnd::kLostMostS)){
    // A long known outage: reacquire, never synthesize seconds of stale fields.
    bool reset=false;
    {std::lock_guard lock(queue_mutex_);if(epoch_==block.epoch){queue_.clear();epoch_++;reset=true;}}
    if(reset){std::lock_guard lock(stats_mutex_);stats_.analog_resets++;stats_.locked=false;}
    video_queue.recycle(std::move(block));continue;
   }
   if(block.lost)block.decoder->lost(block.lost);
   block.decoder->decode(block.samples,std::chrono::duration<double>(block.arrived.time_since_epoch()).count());
   const auto decoded=block.decoder->stats();
   const double wait=std::chrono::duration<double,std::milli>(begin-block.queued).count();
   const double cost=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
   if(block.epoch==epoch_){std::lock_guard lock(stats_mutex_);
    stats_.decode_queue_ms=wait;stats_.decode_queue_peak_ms=std::max(stats_.decode_queue_peak_ms,wait);
    stats_.decode_block_ms=cost;stats_.decode_peak_ms=std::max(stats_.decode_peak_ms,cost);
    stats_.decode_drops=video_queue.dropped();stats_.known_lost_samples+=block.lost;
    stats_.lines_lost=decoded.lines_lost;stats_.cpu_reapplied+=reapplied;
    stats_.hdz_drops=0;stats_.hdz_load=0;stats_.aspect=4.0/3;
    stats_.locked=!decoded.acquiring&&decoded.lock_recent>0.65;stats_.lock=decoded.lock_recent;
    stats_.standard=decoded.std_name;stats_.source_fps=stats_.standard=="PAL"?50:59.94;
    stats_.colour=decoded.colour;stats_.burst_error=decoded.burst_err;
   }
   video_queue.recycle(std::move(block));
  }
 });
 kp::CoreKeeper dsp_cores;
 if(!cfg_.hdz){kp::boost_thread("ax-demod");dsp_cores=kp::CoreKeeper("ax-demod",true);
  std::lock_guard lock(stats_mutex_);stats_.dsp_nice=getpriority(PRIO_PROCESS,0);}
 auto next_core_check=Clock::now();
 std::vector<float> chunk_fm;
 std::vector<kp::cf> samples,other;std::vector<int16_t> hd_a,hd_b;
 while(!stop_){
  Block b;size_t queued=0;
  {std::unique_lock l(queue_mutex_);ready_.wait(l,[&]{return stop_||capture_done_||!queue_.empty();});
   if(stop_||(queue_.empty()&&capture_done_))break;
#ifndef __ANDROID__
   while(requested_system_==0 && queue_.size()>1 && Clock::now()-queue_.front().arrived>std::chrono::milliseconds(8)){
    auto old=std::move(queue_.front());queue_.pop_front();
    auto& next=queue_.front();
    if(old.epoch==next.epoch)next.lost_samples+=old.lost_samples+old.iq.size()/(cfg_.diversity?4:2);
    iq_pool_.give(std::move(old.iq));
    std::lock_guard stats(stats_mutex_);stats_.drops++;
   }
#endif
   queued=queue_.size();b=std::move(queue_.front());queue_.pop_front();
  }
  struct ReturnIq{kp::Pool<std::vector<int16_t>>& pool;std::vector<int16_t>& data;~ReturnIq(){pool.give(std::move(data));}} return_iq{iq_pool_,b.iq};
  if(b.epoch!=epoch_)continue;
  const auto dsp_begin=Clock::now();const double queue_ms=std::chrono::duration<double,std::milli>(dsp_begin-b.arrived).count();
  if(!hdz_mode&&dsp_begin>=next_core_check){bool restored=dsp_cores.look();next_core_check=dsp_begin+std::chrono::seconds(1);if(restored){std::lock_guard lock(stats_mutex_);stats_.cpu_reapplied++;}}
  if(current!=b.epoch){
   if(system_epoch!=b.epoch){system_epoch=b.epoch;const int mode=requested_system_.load();hdz_mode=mode>0;hd_band=mode==2?hdz::Band::Narrow:hdz::Band::Wide;}
   hd.reset();analog.reset();
   current=b.epoch;collecting=false;spectrum_samples.clear();combiner.reset(cfg_.rate,cfg_.diversity==2);rssi=RssiSelector(cfg_.rate);
   if(hdz_mode){hd.reset();hd_settings_.hide=cfg_.hdz_hide;hd_settings_.osd_shown=true;hd_settings_.strips=false;
    kp::HdzWatchAx::Setup setup{-double(rf_offset_),cfg_.diversity==3?kp::Diversity::Combine:cfg_.diversity==2?kp::Diversity::Best:kp::Diversity::Off,true,hd_band,false};
    const auto watch_epoch=current;hd=std::make_unique<kp::HdzWatchAx>(setup,hd_settings_,[&,watch_epoch](const kp::Frame& f){if(watch_epoch==epoch_&&!stop_)frame(f,watch_epoch);});
   }
   else {kp::DecoderOpts o;o.coast=true;o.coast_s=5.0;kp::PictureOpts picture;picture.comb=cfg_.comb;picture.smooth_lines=cfg_.smooth;picture.hold_torn=cfg_.hold_torn;picture.strips=cfg_.low_latency;const auto watch_epoch=current;analog=std::make_shared<kp::FrontEnd>(cfg_.rate,-rf_offset_.load(),[&,watch_epoch](const kp::Frame& f){if(watch_epoch==epoch_&&!stop_)frame(f,watch_epoch);},o,picture);}
  }
  const auto count=b.iq.size()/(dual?4:2);
  if(spectrum_wanted_.exchange(false)){spectrum_samples.clear();collecting=true;}
  if(collecting){const size_t target=cfg_.rate*12/1000,n=std::min(count,target-spectrum_samples.size());for(size_t i=0;i<n;i++)spectrum_samples.emplace_back(b.iq[i*(dual?4:2)]/8192.f,b.iq[i*(dual?4:2)+1]/8192.f);
   if(spectrum_samples.size()>=target){
    collecting=false;kp::Psd psd(512);psd.add(spectrum_samples.data(),spectrum_samples.size());auto db=psd.db();auto sm=kp::smooth_db(db,cfg_.rate/512.0);kp::StepGrid grid;grid.build(spectrum_samples.data(),spectrum_samples.size(),cfg_.rate,cfg_.rate*.4);
    uint64_t centre;{std::lock_guard l(stats_mutex_);centre=static_cast<int64_t>(stats_.frequency)+rf_offset_;}
    auto signals=digital_scan.step(sm,grid,centre,cfg_.rate*.4);auto now_ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    wifi.add(kp::measure_bursts(grid,centre,cfg_.rate*.4),5340e6,5960e6,{},now_ms);
    std::ostringstream json;json<<std::fixed<<std::setprecision(3)<<"{\"serial\":"<<++spectrum_serial<<",\"channel_mhz\":"<<(static_cast<int64_t>(centre)-rf_offset_)/1e6<<",\"centre_mhz\":"<<centre/1e6<<",\"rate_msps\":"<<cfg_.rate/1e6<<",\"bins\":[";
    for(size_t i=0;i<db.size();i++){if(i)json<<',';json<<db[i];}json<<"],\"signals\":[";bool comma=false;
    for(const auto& sig:signals){if(comma)json<<',';comma=true;json<<"{\"mhz\":"<<sig.centre_hz/1e6<<",\"width_mhz\":"<<sig.width_hz/1e6<<",\"snr\":"<<sig.snr_db<<",\"kind\":\""<<kp::digital_code(sig.kind)<<"\"}";}
    for(const auto& sig:kp::find_humps(sm,cfg_.rate,cfg_.rate*.4)){if(comma)json<<',';comma=true;json<<"{\"mhz\":"<<(centre+sig.offset_hz)/1e6<<",\"width_mhz\":"<<sig.width_hz/1e6<<",\"snr\":"<<sig.snr_db<<",\"kind\":\"carrier\"}";}
    json<<"],\"wifi\":[";comma=false;for(const auto& net:wifi.networks(5340e6,5960e6)){if(comma)json<<',';comma=true;json<<"{\"first\":"<<net.first<<",\"last\":"<<net.last<<",\"busy\":"<<(net.busy?"true":"false")<<"}";}json<<"]}";
    std::lock_guard l(stats_mutex_);spectrum_json_=json.str();
   }
  }
  const double scale=cfg_.replay.empty()?8192.:32768.;
  const auto levels=measure_levels(b.iq.data(),count,dual,scale);
  const auto& power=levels.power;const auto& clip=levels.clip;
  if(hdz_mode){
   const int16_t *a=b.iq.data(),*bb=nullptr;
   if(dual){hd_a.resize(count*2);hd_b.resize(count*2);for(size_t i=0;i<count;i++){hd_a[2*i]=b.iq[4*i];hd_a[2*i+1]=b.iq[4*i+1];hd_b[2*i]=b.iq[4*i+2];hd_b[2*i+1]=b.iq[4*i+3];}
    if(cfg_.diversity==1){samples.resize(count);other.resize(count);for(size_t i=0;i<count;i++){samples[i]={float(hd_a[2*i]),float(hd_a[2*i+1])};other[i]={float(hd_b[2*i]),float(hd_b[2*i+1])};}rssi.process(samples.data(),other.data(),count);for(size_t i=0;i<count;i++){hd_a[2*i]=std::clamp<int>(samples[i].real(),cfg_.replay.empty()?-8192:-32768,cfg_.replay.empty()?8191:32767);hd_a[2*i+1]=std::clamp<int>(samples[i].imag(),cfg_.replay.empty()?-8192:-32768,cfg_.replay.empty()?8191:32767);}}
    if(cfg_.replay.empty())for(auto *v:{&hd_a,&hd_b})for(auto &x:*v)x=static_cast<int16_t>(std::clamp(int(x)*4,-32768,32767));
    a=hd_a.data();if(cfg_.diversity>=2)bb=hd_b.data();
   }else if(cfg_.replay.empty())for(auto &v:b.iq)v=static_cast<int16_t>(std::clamp(int(v)*4,-32768,32767));
   hd->bank_iq(a,bb,count,std::chrono::duration<double>(b.arrived.time_since_epoch()).count());
  }else{
   auto demodulated=video_queue.blank();
   if(dual){
    // Keep both paths and the discriminator working set in cache. Processing
    // the entire USB bank first expands 256 KiB of IQ into 512 KiB of floats,
    // then revisits it for combining, normalization and FM demodulation.
    constexpr size_t chunk=4096;
    demodulated.clear();demodulated.reserve((count+1)/2);
    for(size_t at=0;at<count;at+=chunk){
     const size_t n=std::min(chunk,count-at);samples.resize(n);other.resize(n);
     const auto* iq=b.iq.data()+4*at;
     for(size_t i=0;i<n;i++){samples[i]={float(iq[4*i]),float(iq[4*i+1])};other[i]={float(iq[4*i+2]),float(iq[4*i+3])};}
     // Preserve ADC counts for fpvDROID's noise-floor estimator.
     if(cfg_.diversity==1)rssi.process(samples.data(),other.data(),n);
     else combiner.process(samples.data(),other.data(),n);
     for(auto &v:samples)v/=8192.f;
     analog->demod(samples.data(),n,chunk_fm);
     demodulated.insert(demodulated.end(),chunk_fm.begin(),chunk_fm.end());
    }
   }else{
    samples.resize(count);
    for(size_t i=0;i<count;i++)samples[i]={b.iq[2*i]/8192.f,b.iq[2*i+1]/8192.f};
    analog->demod(samples.data(),samples.size(),demodulated);
   }
   if(audio&&b.lost_samples)audio->discontinuity();
   if(audio&&audio->push_fm(demodulated.data(),demodulated.size(),current)){std::lock_guard l(stats_mutex_);stats_.audio_input_drops++;}
   // Host callback arrival is the timestamp origin, NOT RF/camera acquisition.
   video_queue.push({analog,std::move(demodulated),current,b.lost_samples*20000000/cfg_.rate,b.arrived,{}});
  }
  if(current!=epoch_)continue;
  if(hdz_mode&&hd->band()!=hd_band){hd_band=hd->band();hd.reset();current=UINT64_MAX;continue;}
  std::lock_guard l(stats_mutex_);
  stats_.iq_queue_ms=queue_ms;stats_.iq_queue_peak_ms=std::max(stats_.iq_queue_peak_ms,queue_ms);stats_.iq_queue_blocks=queued;stats_.iq_queue_peak_blocks=std::max(stats_.iq_queue_peak_blocks,queued);
  stats_.dsp_block_ms=std::chrono::duration<double,std::milli>(Clock::now()-dsp_begin).count();stats_.dsp_peak_ms=std::max(stats_.dsp_peak_ms,stats_.dsp_block_ms);
  stats_.dbfs=power[0];stats_.clip=std::max(clip[0],clip[1]);
  stats_.rssi_a=power[0];stats_.rssi_b=dual?power[1]:-120;stats_.clip_a=clip[0];stats_.clip_b=clip[1];
  if(hdz_mode){auto hs=hd->status();stats_.locked=hs.picture();stats_.lock=stats_.locked?1:0;stats_.standard=hs.std_name();stats_.source_fps=hs.rate();stats_.aspect=hs.aspect&&std::string(hs.aspect)=="16:9"?16.0/9:4.0/3;stats_.hdz_load=hd->load();stats_.hdz_drops=hd->lost();}
  // Analog decoder status is published only by its owning video thread.
  auto now=Clock::now();double dt=std::chrono::duration<double>(now-last).count();
  if(dt>=0.5){
   stats_.msps=(stats_.samples-previous)/dt/1e6/(dual?2:1);stats_.decoder_fps=(stats_.frames-previous_frames)/dt;
   previous=stats_.samples;previous_frames=stats_.frames;last=now;
   if(dual){
    if(hdz_mode){auto hs=hd->status();stats_.snr_a=hs.snr_db[0];stats_.snr_b=hs.snr_db[1];stats_.active_chain=cfg_.diversity==1?rssi.active():hs.active;stats_.switches=cfg_.diversity==1?rssi.switches():hs.switches;}
    else if(cfg_.diversity==1){stats_.active_chain=rssi.active();stats_.switches=rssi.switches();stats_.b_share=rssi.active();}
    else{auto cs=combiner.take_stats();stats_.active_chain=cs.active;stats_.switches+=cs.switches;stats_.snr_a=cs.snr_a_db;stats_.snr_b=cs.snr_b_db;stats_.b_share=cs.b_share;stats_.coherence=cs.coherence;stats_.lag=cs.lag;}
   }
  }
 }
 video_queue.stop();video_thread.join();
 hd.reset(); // join HDZero callbacks before their captured local state is destroyed
}
}
