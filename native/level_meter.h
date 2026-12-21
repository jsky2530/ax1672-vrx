// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace vrx {
struct Levels {double power[2]={-120,-120},clip[2]={0,0};};
// Same 1-in-16 sampling and clipping thresholds as the original meter. Accumulate
// exact integer energy first; conversion to dB happens once per bank.
inline Levels measure_levels(const int16_t* iq,size_t count,bool dual,double scale){
 int64_t energy[2]={0,0};uint64_t hits[2]={0,0};size_t points=(count+15)/16;
#if defined(__aarch64__)
 if(dual){
  int64x2_t sums=vdupq_n_s64(0);uint64x2_t clips=vdupq_n_u64(0);
  const int32x4_t limit=vdupq_n_s32(static_cast<int>(scale-2));
  for(size_t i=0;i<count;i+=16){
   const int16x4_t v=vld1_s16(iq+4*i);
   sums=vpadalq_s32(sums,vmull_s16(v,v));
   // Widen before abs so -32768 is representable.
   const uint32x4_t over=vcgeq_s32(vabsq_s32(vmovl_s16(v)),limit);
   clips=vpadalq_u32(clips,vshrq_n_u32(over,31));
  }
  vst1q_s64(energy,sums);vst1q_u64(hits,clips);
 }else
#endif
 {
  for(size_t i=0;i<count;i+=16)for(int p=0;p<(dual?2:1);p++){
   const size_t at=i*(dual?4:2)+2*p;const int64_t re=iq[at],im=iq[at+1];
   energy[p]+=re*re+im*im;
   hits[p]+=(std::abs(re)>=scale-2)+(std::abs(im)>=scale-2);
  }
 }
 Levels result;
 for(int p=0;p<2;p++){
  result.power[p]=10*std::log10(std::max(1e-12,(double(energy[p])/(scale*scale*2))/std::max<size_t>(1,points)));
  result.clip[p]=50.*hits[p]/std::max<size_t>(1,points);
 }
 return result;
}
}
