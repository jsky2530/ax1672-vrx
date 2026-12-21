// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "video.h"
#include "thread_queue.h"
#include <memory>

namespace vrx {
// FM discriminator samples are always 20 MS/s. Bound both queued signal duration
// and wall-clock age, rather than copying fpvDROID's hardware-specific block cap.
// Dropping a block carries its exact missing-sample count to the next of the same
// decoder; a USB restart instead creates a new decoder, with no invented time.
class AnalogQueue {
public:
 using Clock = std::chrono::steady_clock;
 struct Block {
  std::shared_ptr<kp::FrontEnd> decoder;
  std::vector<float> samples;
  uint64_t epoch=0, lost=0;
  Clock::time_point arrived{}, queued{};
 };
 static constexpr size_t kSamples=160000, kBlocks=64; // at most 8 ms, except one oversized block
 static constexpr auto kAge=std::chrono::milliseconds(8);
 std::vector<float> blank(){return pool_.take();}
 void recycle(Block&& b){pool_.give(std::move(b.samples));}
 void push(Block b){
  {std::lock_guard lock(mutex_);
   if(!queue_.empty()&&queue_.back().epoch!=b.epoch)clear_locked();
   b.queued=Clock::now();
   while(!queue_.empty()&&(samples_+b.samples.size()>kSamples||queue_.size()>=kBlocks||b.queued-queue_.front().queued>kAge))drop_locked(b);
   samples_+=b.samples.size();queue_.push_back(std::move(b));
  }ready_.notify_one();
 }
 bool pop(Block& b){
  std::unique_lock lock(mutex_);ready_.wait(lock,[&]{return stopped_||!queue_.empty();});
  if(stopped_)return false;
  // A stalled consumer catches up to recent work, not an obsolete FIFO backlog.
  while(queue_.size()>1&&Clock::now()-queue_.front().queued>kAge){Block unused;drop_locked(unused);}
  b=std::move(queue_.front());queue_.pop_front();samples_-=b.samples.size();return true;
 }
 void stop(){{std::lock_guard lock(mutex_);stopped_=true;clear_locked();}ready_.notify_all();}
 uint64_t dropped()const{return dropped_;}
private:
 kp::Pool<std::vector<float>> pool_{kBlocks+2};
 std::mutex mutex_;std::condition_variable ready_;std::deque<Block> queue_;
 size_t samples_=0;bool stopped_=false;std::atomic<uint64_t> dropped_{0};
 void clear_locked(){for(auto& b:queue_)recycle(std::move(b));queue_.clear();samples_=0;}
 void drop_locked(Block& incoming){
  auto old=std::move(queue_.front());queue_.pop_front();samples_-=old.samples.size();
  auto& next=queue_.empty()?incoming:queue_.front();
  if(old.decoder==next.decoder&&old.epoch==next.epoch)next.lost+=old.lost+old.samples.size();
  ++dropped_;recycle(std::move(old));
 }
};
}
