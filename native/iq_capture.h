// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>
#include <string>
namespace vrx {
class IqCapture {
 std::mutex mutex_;std::condition_variable ready_;std::deque<std::vector<int16_t>> queue_;std::thread writer_;std::ofstream file_;
 bool ending_=true;uint64_t remaining_=0;std::string error_;std::atomic<uint64_t> bytes_{0};std::atomic<bool> active_{false};
public:
 ~IqCapture(){stop();}
 bool start(const std::string& path,uint64_t pairs){stop();std::lock_guard l(mutex_);file_.open(path,std::ios::binary|std::ios::trunc);if(!file_){error_="Cannot open IQ file";return false;}error_.clear();bytes_=0;remaining_=pairs;ending_=false;active_=true;
  writer_=std::thread([this]{for(;;){std::vector<int16_t> block;{std::unique_lock l(mutex_);ready_.wait(l,[this]{return ending_||!queue_.empty();});if(queue_.empty()&&ending_)break;block=std::move(queue_.front());queue_.pop_front();}
   file_.write(reinterpret_cast<const char*>(block.data()),block.size()*2);if(!file_){std::lock_guard l(mutex_);error_="IQ storage write failed";ending_=true;queue_.clear();break;}bytes_+=block.size()*2;
  }file_.close();if(!file_){std::lock_guard l(mutex_);if(error_.empty())error_="IQ file close/flush failed";}active_=false;});return true;
 }
 void push(const int16_t* iq,size_t pairs){if(!active_)return;std::lock_guard l(mutex_);if(ending_)return;
  if(queue_.size()>=64){error_="IQ capture aborted: storage too slow (no silent sample gaps)";ending_=true;ready_.notify_all();return;}
  size_t n=std::min<uint64_t>(pairs,remaining_);queue_.emplace_back(iq,iq+2*n);remaining_-=n;if(!remaining_)ending_=true;ready_.notify_one();
 }
 void abort(const std::string& reason){std::lock_guard l(mutex_);if(active_&&!ending_){error_=reason;ending_=true;ready_.notify_all();}}
 void stop(){{std::lock_guard l(mutex_);ending_=true;}ready_.notify_all();if(writer_.joinable())writer_.join();active_=false;}
 bool active()const{return active_;}uint64_t bytes()const{return bytes_;}
 std::string error(){std::lock_guard l(mutex_);return error_;}
};
}
