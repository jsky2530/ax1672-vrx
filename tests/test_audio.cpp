#include "audio_demod.h"
#include <cassert>
#include <iostream>
int main(){
 for(int rate:{20000000,40000000})for(int sub:{6000000,6500000}){
  vrx::AudioDemod decoder(rate,sub);std::vector<int16_t> pcm;std::vector<std::complex<float>> block(4096);
  double rf=0,audio=0;uint64_t sample=0;const int total=rate/5;constexpr double pi=3.141592653589793;
  while(sample<uint64_t(total)){size_t n=std::min<uint64_t>(block.size(),total-sample);for(size_t i=0;i<n;i++,sample++){
   double t=double(sample)/rate;audio+=2*pi*(sub+25000*std::sin(2*pi*1000*t))/rate;
   // Video luminance plus FM-modulated sound; nominal video RF deviation ~3 MHz.
   double composite=.4*std::sin(2*pi*15734*t)+.08*std::cos(audio);
   rf+=2*pi*3000000*composite/rate;block[i]={float(std::cos(rf)),float(std::sin(rf))};
  }decoder.feed(block.data(),n,pcm);}
  assert(std::abs(int(pcm.size())-9600)<2);double real=0,imag=0,power=0;for(size_t i=2400;i<pcm.size();i++){double p=2*pi*1000*i/48000;real+=pcm[i]*std::cos(p);imag+=pcm[i]*std::sin(p);power+=double(pcm[i])*pcm[i];}
  double coherence=2*(real*real+imag*imag)/((pcm.size()-2400)*power);std::cout<<rate<<" / "<<sub<<" samples="<<pcm.size()<<" tone power share="<<coherence<<'\n';assert(coherence>.85);
 }
}
