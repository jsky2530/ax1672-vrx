#include "level_meter.h"
#include <cassert>
#include <random>
#include <vector>
#include <iostream>
int main(){
 std::mt19937 rng(51);std::uniform_int_distribution<int> value(-32768,32767);
 for(bool dual:{false,true})for(double scale:{8192.,32768.})for(size_t count:{0,1,15,16,17,4096,32768}){
  std::vector<int16_t> iq(count*(dual?4:2));for(auto&v:iq)v=value(rng);
  if(iq.size()>=2){iq[0]=-32768;iq[1]=32767;}
  double power[2]={0,0},clip[2]={0,0};size_t points=0;
  for(size_t i=0;i<count;i+=16){for(int p=0;p<(dual?2:1);p++){
   size_t at=i*(dual?4:2)+2*p;double re=iq[at],im=iq[at+1];
   power[p]+=(re*re+im*im)/(scale*scale*2);clip[p]+=(std::abs(re)>=scale-2)+(std::abs(im)>=scale-2);
  }points++;}
  auto got=vrx::measure_levels(iq.data(),count,dual,scale);
  for(int p=0;p<2;p++){
   double expected=10*std::log10(std::max(1e-12,power[p]/std::max<size_t>(1,points)));
   assert(std::abs(got.power[p]-expected)<1e-10);
   assert(std::abs(got.clip[p]-50.*clip[p]/std::max<size_t>(1,points))<1e-12);
  }
 }
 std::cout<<"PASS: level/clip equivalence, dual/single, ADC/replay scales and boundary lengths\n";
}
