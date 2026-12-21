// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>
namespace vrx {
// Analog FM -> sound subcarrier -> 48 kHz mono. The RF discriminator uses
// fpvDROID demod.cpp's polynomial; separate loops allow SIMD. Mix/boxcar to
// 1 MHz before the recursive channel filter, rather than running four poles
// and double-precision atan2 at 40 million samples per second.
class AudioDemod {
 using C=std::complex<float>;
 float a_=1-std::exp(-2*3.141592653589793f*95000/1000000),dc_=0,deemph_=0,clock_=0;
 C previous_{1,0},filtered_[4]{},audio_previous_{1,0},sum_{};
 std::vector<C> oscillator_;std::vector<float> re_,im_,angle_;
 size_t phase_=0;int divider_,count_=0,low_count_=0;
public:
 explicit AudioDemod(double fs=40000000,double carrier=6500000):divider_(int(fs/1000000)){
  oscillator_.resize(int(fs/500000));for(size_t i=0;i<oscillator_.size();i++){double p=-2*3.141592653589793*carrier*i/fs;oscillator_[i]={float(std::cos(p)),float(std::sin(p))};}
 }
 void feed(const std::complex<float>* iq,size_t n,std::vector<int16_t>& pcm){
  if(!n)return;
  re_.resize(n);im_.resize(n);angle_.resize(n);
  for(size_t i=0;i<n;i++){C prev=i?iq[i-1]:previous_;re_[i]=iq[i].real()*prev.real()+iq[i].imag()*prev.imag();im_[i]=iq[i].imag()*prev.real()-iq[i].real()*prev.imag();}previous_=iq[n-1];
  for(size_t i=0;i<n;i++){float x=std::abs(re_[i]),y=std::abs(im_[i]);angle_[i]=std::min(x,y)/(std::max(x,y)+1e-20f);}
  for(size_t i=0;i<n;i++){float t=angle_[i],s=t*t;angle_[i]=((-0.0464964749f*s+0.15931422f)*s-0.327622764f)*s*t+t;}
  for(size_t i=0;i<n;i++){float t=angle_[i];t=std::abs(im_[i])>std::abs(re_[i])?1.57079637f-t:t;t=re_[i]<0?3.14159274f-t:t;angle_[i]=im_[i]<0?-t:t;}
  feed_fm(angle_.data(),n,pcm);
 }
 // Real FM discriminator samples; amplitude units cancel in sound FM detection.
 void feed_fm(const float* fm,size_t n,std::vector<int16_t>& pcm){
  for(size_t i=0;i<n;i++){
   sum_+=fm[i]*oscillator_[phase_];if(++phase_==oscillator_.size())phase_=0;
   if(++count_<divider_)continue;
   count_=0;C mixed=sum_/float(divider_);sum_={};
   for(auto &state:filtered_){state+=a_*(mixed-state);mixed=state;}
   if(++low_count_<4)continue;
   low_count_=0;
   C d=mixed*std::conj(audio_previous_);audio_previous_=mixed;
   float signal=std::atan2(d.imag(),d.real());dc_+=.0005f*(signal-dc_);signal-=dc_;
   deemph_+=.05193606f*(signal-deemph_); // 75 us at 250 kHz
   clock_+=48000;if(clock_<250000)continue;clock_-=250000;
   pcm.push_back(static_cast<int16_t>(std::clamp(deemph_*20000.f,-32767.f,32767.f)));
  }
 }
};
}
