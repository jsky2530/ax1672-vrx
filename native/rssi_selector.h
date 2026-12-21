// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
namespace vrx {
// Relative AC power, not calibrated dBm. Hysteresis and dwell prevent chatter.
// A switch rotates the new path into the old path's phase to avoid a single-sample FM spike.
class RssiSelector {
 using cf=std::complex<float>;
 double fs_,power_[2]={0,0};cf dc_[2]={{0,0},{0,0}},rotation_{1,0};
 uint64_t age_=0;bool initialized_=false;int active_=0;unsigned switches_=0;
public:
 explicit RssiSelector(double fs):fs_(fs){}
 int active() const{return active_;}
 unsigned switches() const{return switches_;}
 double power(int p) const{return power_[p];}
 void process(cf* a,const cf* b,size_t n){
  constexpr size_t block=4096;
  for(size_t start=0;start<n;start+=block){
   const size_t count=std::min(block,n-start);cf mean[2]{};double sum[2]={0,0};std::complex<double> cross{};
   for(size_t i=start;i<start+count;i+=4){mean[0]+=a[i];mean[1]+=b[i];}
   const double points=(count+3)/4;mean[0]/=points;mean[1]/=points;
   const float k=initialized_?static_cast<float>(1-std::exp(-static_cast<double>(count)/fs_/.02)):1;
   for(int p=0;p<2;p++)dc_[p]+=(mean[p]-dc_[p])*k;
   for(size_t i=start;i<start+count;i+=4){cf x=a[i]-dc_[0],y=b[i]-dc_[1];sum[0]+=std::norm(x);sum[1]+=std::norm(y);cross+=std::complex<double>(x*std::conj(y));}
   for(int p=0;p<2;p++)power_[p]+=(sum[p]/points-power_[p])*k;
   initialized_=true;age_+=count;
   if(age_>=fs_*.02 && power_[1-active_]>power_[active_]*1.9952623){
    const auto length=std::abs(cross);cf phase=length>1e-20?cf(cross/length):cf(1,0);
    rotation_*=active_?std::conj(phase):phase;rotation_/=std::max(1e-20f,std::abs(rotation_));
    active_=1-active_;age_=0;switches_++;
   }
   const cf* from=active_?b:a;const float dr=dc_[active_].real(),di=dc_[active_].imag(),wr=rotation_.real(),wi=rotation_.imag();
   for(size_t i=start;i<start+count;i++){float re=from[i].real()-dr,im=from[i].imag()-di;a[i]={re*wr-im*wi,re*wi+im*wr};}
  }
 }
};
}
