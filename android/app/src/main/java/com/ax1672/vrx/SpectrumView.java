// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
import android.content.Context;
import android.graphics.*;
import android.view.*;
import org.json.*;
import java.util.Arrays;
final class SpectrumView extends View {
 interface Tune {void tune(int mhz);}
 private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);private final float[] power=new float[585];private final Tune tune;
 private double[] markers={};
 void markers(double[] values){markers=values;invalidate();}
 private static final int LOW=5362,HIGH=5945;
 SpectrumView(Context c,Tune t){super(c);tune=t;reset();setBackgroundColor(0xff05090d);}
 void reset(){Arrays.fill(power,Float.NaN);invalidate();}
 void add(JSONObject spectrum){JSONArray bins=spectrum.optJSONArray("bins");if(bins==null)return;double centre=spectrum.optDouble("centre_mhz"),span=spectrum.optDouble("rate_msps");
  double[] floorBins=new double[bins.length()];for(int i=0;i<floorBins.length;i++)floorBins[i]=bins.optDouble(i,-100);Arrays.sort(floorBins);double floor=floorBins[Math.max(0,floorBins.length/10)];
  for(int i=0;i<bins.length();i++){double offset=(i/(double)bins.length()-.5)*span;if(Math.abs(offset)>span*.4||Math.abs(offset)<.5)continue;int at=(int)Math.round(centre+offset)-LOW;if(at>=0&&at<power.length)power[at]=(float)(bins.optDouble(i,-100)-floor);}
  invalidate();
 }
 @Override protected void onDraw(Canvas canvas){super.onDraw(canvas);float w=getWidth(),h=getHeight()-35;paint.setStrokeWidth(1);paint.setColor(0xff344454);paint.setTextSize(25);
  for(int f=5400;f<=5900;f+=100){float x=(f-LOW)*w/(HIGH-LOW);canvas.drawLine(x,0,x,h,paint);canvas.drawText(Integer.toString(f),x-25,h+28,paint);}
  paint.setColor(0xff7788cc);for(double f:markers){float x=(float)(f-LOW)*w/(HIGH-LOW);canvas.drawLine(x,h-20,x,h,paint);}
  paint.setColor(0xffabed83);paint.setStrokeWidth(2);Path path=new Path();boolean open=false;
  for(int i=0;i<power.length;i++){if(Float.isNaN(power[i])){open=false;continue;}float x=i*w/(HIGH-LOW),y=h-Math.max(0,Math.min(1,power[i]/60))*h;if(open)path.lineTo(x,y);else path.moveTo(x,y);open=true;}
  paint.setStyle(Paint.Style.STROKE);canvas.drawPath(path,paint);paint.setStyle(Paint.Style.FILL);
 }
 @Override public boolean onTouchEvent(MotionEvent event){if(event.getAction()==MotionEvent.ACTION_UP){performClick();tune.tune(Math.max(LOW,Math.min(HIGH,Math.round(LOW+event.getX()/getWidth()*(HIGH-LOW)))));return true;}return true;}
 @Override public boolean performClick(){super.performClick();return true;}
}
