package com.ax1672.vrx;
import java.util.Arrays;
public class PcmRingTest {
 public static void main(String[] args){PcmRing r=new PcmRing(5);assert !r.put(new short[]{1,2,3,4});assert Arrays.equals(r.read(3),new short[]{1,2,3});assert !r.put(new short[]{5,6,7});assert Arrays.equals(r.read(10),new short[]{4,5,6,7});r.put(new short[]{1,2,3,4});assert r.put(new short[]{8,9});assert Arrays.equals(r.read(9),new short[]{8,9});assert r.put(new short[]{1,2,3,4,5,6});assert Arrays.equals(r.read(9),new short[]{2,3,4,5,6});r.put(new short[]{1});r.clear();assert r.read(3).length==0;System.out.println("PASS PCM ring wrap, overflow, newest samples, clear");}
}
