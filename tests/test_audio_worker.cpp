#include "audio_worker.h"
#include <cassert>
#include <future>
#include <iostream>
int main(){
 std::promise<void> entered,release,shared;auto sharedDone=shared.get_future();auto started=entered.get_future();auto gate=release.get_future().share();std::atomic<int> callbacks{0};
 {vrx::AudioWorker worker(40000000,6500000,[&](const int16_t*,size_t n,uint64_t epoch){assert(n>0);assert(epoch==1||epoch==2);if(callbacks++==0){entered.set_value();gate.wait();}if(epoch==2)shared.set_value();});
  std::vector<std::complex<float>> iq(32768,{1,0});worker.push(iq.data(),iq.size(),1);
  assert(started.wait_for(std::chrono::seconds(3))==std::future_status::ready);
  int drops=0;for(int i=0;i<30;i++)drops+=worker.push(iq.data(),iq.size(),1);
  assert(drops>0);std::vector<float> fm(32768,1.f);worker.push_fm(fm.data(),fm.size(),2);release.set_value();assert(sharedDone.wait_for(std::chrono::seconds(3))==std::future_status::ready);
 }
 std::cout<<"Blocked audio sink does not block producer; bounded queue drops; epoch/stop join passed\n";
}
