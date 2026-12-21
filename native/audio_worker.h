// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "audio_demod.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
namespace vrx {
// Bounded, independent sound decoder. Overload drops sound, never waits for it
// in the video DSP thread. Every discontinuity resets FM/filter history.
class AudioWorker {
 struct Block {std::vector<std::complex<float>> iq;uint64_t epoch,generation;std::vector<float> fm;};
 double rate_,carrier_;std::function<void(const int16_t*,size_t,uint64_t)> sink_;
 std::mutex mutex_;std::condition_variable ready_;std::deque<Block> queue_;
 bool done_=false;uint64_t generation_=0;std::thread thread_;
 void run(){
  AudioDemod decoder(rate_,carrier_);uint64_t epoch=UINT64_MAX,generation=UINT64_MAX;std::vector<int16_t> pcm;
  for(;;){Block b;{std::unique_lock lock(mutex_);ready_.wait(lock,[&]{return done_||!queue_.empty();});if(done_)return;b=std::move(queue_.front());queue_.pop_front();}
   if(b.epoch!=epoch||b.generation!=generation){decoder=AudioDemod(rate_,carrier_);epoch=b.epoch;generation=b.generation;}
   pcm.clear();if(!b.fm.empty())decoder.feed_fm(b.fm.data(),b.fm.size(),pcm);else decoder.feed(b.iq.data(),b.iq.size(),pcm);
   {std::lock_guard lock(mutex_);if(done_||generation!=generation_)continue;}
   if(!pcm.empty())sink_(pcm.data(),pcm.size(),epoch);
  }
 }
public:
 AudioWorker(double rate,double carrier,std::function<void(const int16_t*,size_t,uint64_t)> sink):rate_(rate),carrier_(carrier),sink_(std::move(sink)),thread_([this]{run();}){}
 ~AudioWorker(){{std::lock_guard lock(mutex_);done_=true;queue_.clear();}ready_.notify_one();thread_.join();}
 void discontinuity(){std::lock_guard lock(mutex_);queue_.clear();++generation_;}
 bool push(const std::complex<float>* data,size_t n,uint64_t epoch){
  return enqueue(Block{std::vector<std::complex<float>>(data,data+n),epoch,0,{}});
 }
 bool push_fm(const float* data,size_t n,uint64_t epoch){return enqueue(Block{{},epoch,0,std::vector<float>(data,data+n)});}
private:
 bool enqueue(Block b){bool dropped=false;const auto epoch=b.epoch;
  {std::lock_guard lock(mutex_);if(!queue_.empty()&&queue_.back().epoch!=epoch){queue_.clear();++generation_;}
   if(queue_.size()>=8){queue_.clear();++generation_;dropped=true;}b.generation=generation_;queue_.push_back(std::move(b));}
  ready_.notify_one();return dropped;
 }
};
}
