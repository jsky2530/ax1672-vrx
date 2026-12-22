// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <ostream>
#include <vector>
namespace vrx {
class TimingSamples {
 std::vector<double> samples_;
public:
 void add(double ms){if(std::isfinite(ms)&&ms>=0&&samples_.size()<4096)samples_.push_back(ms);}
 void write(std::ostream& out){
  if(samples_.empty()){out<<"null";return;}
  std::sort(samples_.begin(),samples_.end());
  out<<"{\"n\":"<<samples_.size()<<",\"p50\":"<<samples_[samples_.size()/2]
     <<",\"p95\":"<<samples_[std::min(samples_.size()-1,size_t(samples_.size()*.95))]
     <<",\"max\":"<<samples_.back()<<'}';samples_.clear();
 }
};
struct RenderMetrics {
 TimingSamples mailbox,upload,draw,present,gpu_wait,latest_age,oldest_age,event_wait;
 void report(std::ostream& out,const char* backend,bool probe){
  out<<"{\"type\":\"render_timing\",\"backend\":\""<<backend<<"\",\"gpu_probe\":"<<(probe?"true":"false");
  out<<",\"event_wait_ms\":";event_wait.write(out);
  out<<",\"mailbox_copy_ms\":";mailbox.write(out);
  out<<",\"upload_ms\":";upload.write(out);
  out<<",\"draw_submit_ms\":";draw.write(out);
  out<<",\"gpu_finish_wait_ms\":";gpu_wait.write(out);
  out<<",\"present_call_ms\":";present.write(out);
  out<<",\"latest_row_age_ms\":";latest_age.write(out);
  out<<",\"pending_batch_age_ms\":";oldest_age.write(out);
  out<<",\"scanout_ms\":null,\"g2g_ms\":null}"<<std::endl;
 }
};
}
