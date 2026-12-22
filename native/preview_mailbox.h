// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "video.h"
#include <chrono>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace vrx {
// Preserve previously drawn rows while replacing only newly decoded strips.
// There is no FIFO: a slow renderer takes the union of all pending changed rows.
class PreviewMailbox {
public:
 using Clock=std::chrono::steady_clock;
 struct Image {std::vector<uint8_t> pixels;int w=0,h=0,y0=0,y1=0;Clock::time_point time,oldest;};
 bool push(const kp::Frame& frame){
  std::lock_guard lock(mutex_);bool wake=!pending_;
  auto now=Clock::now();if(!pending_)image_.oldest=now;
  if(frame.width!=image_.w||frame.height!=image_.h){
   image_.w=frame.width;image_.h=frame.height;
   image_.pixels.assign(size_t(image_.w)*image_.h*4,0);
   image_.y0=0;image_.y1=image_.h;pending_=true;
  }
  frame.copy_rows(image_.pixels.data(),frame.y0,frame.y1);
  image_.y0=pending_?std::min(image_.y0,frame.y0):frame.y0;
  image_.y1=pending_?std::max(image_.y1,frame.y1):frame.y1;
  image_.time=now;pending_=true;return wake;
 }
 bool take(Image& output){
  std::lock_guard lock(mutex_);if(!pending_)return false;
  bool resize=output.w!=image_.w||output.h!=image_.h;
  output.w=image_.w;output.h=image_.h;output.time=image_.time;output.oldest=image_.oldest;
  output.y0=resize?0:image_.y0;output.y1=resize?image_.h:image_.y1;
  output.pixels.resize(image_.pixels.size());
  size_t offset=size_t(output.y0)*output.w*4,length=size_t(output.y1-output.y0)*output.w*4;
  std::memcpy(output.pixels.data()+offset,image_.pixels.data()+offset,length);
  pending_=false;return true;
 }
 void clear(){std::lock_guard lock(mutex_);pending_=false;image_={};}
private:
 std::mutex mutex_;Image image_;bool pending_=false;
};
}
