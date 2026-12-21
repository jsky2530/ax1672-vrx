// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "birriasdr.h"
#include "video.h"
#include "osd_draw.h"
#include "hdz_watch_ax.h"
#include "iq_capture.h"
#include "thread_queue.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace vrx {
struct Config { uint64_t frequency=5800000000ULL; int rate=20000000, lpf=8, chain=0, diversity=0, audio=0; bool low_latency=false, hdz=false, narrow=false, comb=true, auto_gain=true, smooth=true, hold_torn=false, hdz_hide=true, osd=true, gain_follow=false, offset_tune=false; std::string replay; };
struct Stats {
 uint64_t samples=0, frames=0, drops=0, recoveries=0, frequency=0;
 bool running=false, locked=false; double lock=0, dbfs=-120, clip=0, msps=0;
 double iq_queue_ms=0,iq_queue_peak_ms=0,dsp_block_ms=0,dsp_peak_ms=0;size_t iq_queue_blocks=0,iq_queue_peak_blocks=0;
 double decode_queue_ms=0,decode_queue_peak_ms=0,decode_block_ms=0,decode_peak_ms=0;
 uint64_t decode_drops=0,known_lost_samples=0,lines_lost=0,analog_resets=0;
 int dsp_nice=0,decode_nice=0;uint64_t cpu_reapplied=0;
 uint64_t audio_input_drops=0;
 uint64_t hdz_drops=0;double hdz_load=0;
 double aspect=4.0/3.0, source_fps=60;
 double decoder_fps=0, rssi_a=-120, rssi_b=-120, clip_a=0, clip_b=0;
 double snr_a=-99, snr_b=-99, b_share=0, coherence=0, burst_error=0;
 int rf_offset_hz=0;
 int active_chain=0, diversity=0, lag=0; uint64_t switches=0; bool colour=false; int gain_lna=5,gain_lpf=8;uint64_t gain_reductions=0;
 std::string standard="—", error; int width=0,height=0;
};
class Receiver {
public:
 using Sink=std::function<void(const uint8_t*,int,int)>;
 explicit Receiver(Sink sink): sink_(std::move(sink)) {}
 ~Receiver(){ stop(); }
 int start(const Config&, int android_fd=-1);
 void stop();
 int tune(uint64_t hz);
 int gain(int lpf);
 int watch_system(int mode);
 Stats stats();
 void protect_gain();
 bool capture_iq(const std::string& path,int seconds){std::lock_guard l(lifecycle_);if(stop_||capture_done_||seconds<1||seconds>10)return false;return iq_capture_.start(path,uint64_t(cfg_.rate)*(cfg_.diversity?2:1)*seconds);}
 void stop_iq(){iq_capture_.stop();}
 std::string iq_status();
 void request_spectrum(){spectrum_wanted_=true;}
 std::string spectrum(){std::lock_guard l(stats_mutex_);return spectrum_json_;}
 void set_audio_sink(std::function<void(const int16_t*,size_t)> sink){audio_sink_=std::move(sink);}
 void set_frame_sink(kp::FrameSink sink){frame_sink_=std::move(sink);}
 bool osd_font(const uint32_t* argb,int w,int h){return hd_settings_.osd.set_font(argb,w,h);}
private:
 struct Block { std::vector<int16_t> iq; uint64_t epoch; std::chrono::steady_clock::time_point arrived; uint64_t lost_samples=0; };
 std::function<void(const int16_t*,size_t)> audio_sink_;
 IqCapture iq_capture_;std::atomic<bool> spectrum_wanted_{false};std::string spectrum_json_="{}";
 kp::FrameSink frame_sink_;kp::HdzWatchAx::Settings hd_settings_;
 Sink sink_; Config cfg_; birriasdr_dev_t* dev_=nullptr;
 std::mutex lifecycle_,queue_mutex_,stats_mutex_;
 kp::Pool<std::vector<int16_t>> iq_pool_{32};
 std::condition_variable ready_; std::deque<Block> queue_;
 std::thread capture_,decode_;
 std::atomic<bool> stop_{true},capture_done_{true};
 std::atomic<int> rf_offset_{0},requested_system_{0};
 std::atomic<uint64_t> epoch_{0},settle_{0};
 Stats stats_;
 double gain_checked_=0;unsigned clip_streak_=0,weak_streak_=0;
 void consume(const int16_t*,uint32_t);
 void gap(bool recovered=false);
 void decode();
 void capture();
 static void samples_cb(const int16_t*,uint32_t,uint64_t,void*);
 static void recovery_cb(const birriasdr_recovery_event*,void*);
};
}
