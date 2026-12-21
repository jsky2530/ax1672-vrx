// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
/** Primitive PCM ring; caller holds the RadioAudio monitor. */
final class PcmRing {
 private final short[] data;private int head=0,size=0;
 PcmRing(int capacity){data=new short[capacity];}
 void clear(){head=0;size=0;}
 boolean put(short[] input){
  boolean dropped=size+input.length>data.length;if(dropped)clear();
  int n=Math.min(input.length,data.length),offset=input.length-n,tail=(head+size)%data.length,first=Math.min(n,data.length-tail);
  System.arraycopy(input,offset,data,tail,first);System.arraycopy(input,offset+first,data,0,n-first);size+=n;return dropped;
 }
 short[] read(int maximum){int n=Math.min(Math.max(0,maximum),size),first=Math.min(n,data.length-head);short[] out=new short[n];System.arraycopy(data,head,out,0,first);System.arraycopy(data,0,out,first,n-first);head=(head+n)%data.length;size-=n;return out;}
}
