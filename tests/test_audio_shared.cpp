#include "video.h"
#include "audio_demod.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){for(int rate:{20000000,40000000})for(int sub:{6000000,6500000}){
 kp::FrontEnd front(rate,0,[](const kp::Frame&){});vrx::AudioDemod audio(front.fs_demod(),sub);
 std::vector<kp::cf> block(8192);std::vector<float> fm;std::vector<int16_t> pcm;double rf=0,sound=0;uint64_t sample=0;constexpr double pi=3.141592653589793;
 while(sample<uint64_t(rate/5)){size_t n=std::min<uint64_t>(block.size(),rate/5-sample);for(size_t i=0;i<n;i++,sample++){double t=double(sample)/rate;sound+=2*pi*(sub+25000*std::sin(2*pi*1000*t))/rate;rf+=2*pi*3000000*(.4*std::sin(2*pi*15734*t)+.08*std::cos(sound))/rate;block[i]={float(std::cos(rf)),float(std::sin(rf))};}front.demod(block.data(),n,fm);audio.feed_fm(fm.data(),fm.size(),pcm);}
 assert(std::abs(int(pcm.size())-9600)<8);double re=0,im=0,power=0;for(size_t i=2400;i<pcm.size();i++){double p=2*pi*1000*i/48000;re+=pcm[i]*std::cos(p);im+=pcm[i]*std::sin(p);power+=double(pcm[i])*pcm[i];}double share=2*(re*re+im*im)/((pcm.size()-2400)*power);assert(share>.85);std::cout<<rate<<" / "<<sub<<" shared FM tone power="<<share<<'\n';
}}
