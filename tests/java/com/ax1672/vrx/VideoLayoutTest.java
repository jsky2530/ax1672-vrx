package com.ax1672.vrx;
import java.util.Arrays;
public class VideoLayoutTest {
 static void check(int w,int h,double aspect,boolean stretch,int ew,int eh){int[] actual=VideoLayout.size(w,h,aspect,stretch);if(!Arrays.equals(actual,new int[]{ew,eh}))throw new AssertionError(Arrays.toString(actual));}
 public static void main(String[] args){
  check(1920,1080,4.0/3,false,1440,1080);
  check(1080,1920,4.0/3,false,1080,810);
  check(1920,1080,4.0/3,true,1920,1080);
  check(1080,1920,16.0/9,true,1080,1920);
  check(1080,1920,16.0/9,false,1080,608);
  check(0,0,4.0/3,false,0,0);
  System.out.println("PASS: portrait/landscape aspect fit, stretch without crop, zero-size layout");
 }
}
