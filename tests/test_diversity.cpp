// SPDX-License-Identifier: GPL-2.0-only
#include "rssi_selector.h"
#include "combine.h"
#include <cmath>
#include <complex>
#include <cstdio>
#include <random>
#include <vector>
#include <stdexcept>
static void require(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
int main(){
 using C=std::complex<float>;constexpr size_t N=4096;constexpr double fs=40000000;
 std::vector<C> a(N),b(N);std::mt19937 rng(7);std::normal_distribution<float> noise(0,20);
 vrx::RssiSelector rssi(fs);kp::Combiner mrc(fs);double phase=0;
 auto run=[&](double b_level,int blocks,bool combine){
  for(int block=0;block<blocks;block++){
   for(size_t i=0;i<N;i++){
    phase+=.31+.08*std::sin((block*N+i)*.017);C signal=std::polar(1000.f,float(phase));
    a[i]=signal+C(noise(rng),noise(rng))+C(30,10);
    b[i]=signal*std::polar(float(b_level),.7f)+C(noise(rng),noise(rng))+C(-20,5);
   }
   if(combine)mrc.process(a.data(),b.data(),N);else rssi.process(a.data(),b.data(),N);
   for(const auto v:a)require(std::isfinite(v.real())&&std::isfinite(v.imag()),"non-finite IQ after selection");
  }
 };
 run(2.5,800,false);require(rssi.active()==1,"stronger B not selected");
 auto changed=rssi.switches();require(changed==1,"RSSI chattered during stable B");
 run(.2,1800,false);require(rssi.active()==0,"fallback to A failed");
 changed=rssi.switches();run(1.1,700,false);require(rssi.switches()==changed,"3dB hysteresis failed");
 run(1.0,200,true);auto s=mrc.take_stats();require(s.coherence>.8,"upstream MRC lost correlated paths");
 require(s.snr_a_db>10&&s.snr_b_db>10,"upstream MRC ADC scaling is wrong");
 std::printf("PASS: finite IQ, RSSI A/B switching, 3dB hysteresis, fpvDROID MRC (coherence %.3f)\n",s.coherence);
}
