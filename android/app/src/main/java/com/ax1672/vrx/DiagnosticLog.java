// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;

import android.content.Context;
import android.os.Build;
import org.json.JSONObject;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.*;

/** One cumulative app-owned JSONL journal across sessions; explicit exports are snapshots. */
final class DiagnosticLog implements Closeable {
    private final LogJournal journal;
    private String error="";
    DiagnosticLog(Context context) {
        File base=context.getExternalFilesDir(null);
        journal=new LogJournal(new File(base!=null?base:context.getFilesDir(),"logs"));
        event("app_open",object("schema",1,"app","0.3.6-experimental","android",Build.VERSION.RELEASE,
            "sdk",Build.VERSION.SDK_INT,"manufacturer",Build.MANUFACTURER,"model",Build.MODEL,
            "video_modes","0=analog NTSC/PAL, 1=HDZero Wide, 2=HDZero Narrow",
            "diversity_modes","0=single, 1=RSSI, 2=Best/SNR, 3=MRC; dual analog/HDZero at 40 MS/s",
            "output_hz","30,60,120; repeated source frames, not measured G2G"));
    }
    static JSONObject object(Object... values) {
        JSONObject out=new JSONObject();
        try {for(int i=0;i<values.length;i+=2)out.put(String.valueOf(values[i]),values[i+1]);}
        catch(org.json.JSONException e){throw new IllegalArgumentException(e);}
        return out;
    }
    synchronized void event(String type,JSONObject data) {
        try {
            journal.append(object("time_utc",new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss.SSSXXX",Locale.US){{setTimeZone(TimeZone.getTimeZone("UTC"));}}.format(new Date()),
                "elapsed_ms",android.os.SystemClock.elapsedRealtime(),"event",type,"data",data).toString());
        } catch(IOException e){error=e.toString();}
    }
    synchronized String description(){return "자동 로그: "+journal.path().getAbsolutePath()+"\n단일 통합 로그 · 앱 재실행 후 이어쓰기"+(error.isEmpty()?"":"\n저장 오류: "+error);}
    synchronized File[] files(){return journal.files();}
    synchronized File snapshot(Context context) throws IOException {return journal.snapshot(new File(context.getCacheDir(),"log-exports"));}
    static void copy(InputStream in,OutputStream out)throws IOException{LogJournal.copy(in,out);}
    @Override public synchronized void close(){try{journal.close();}catch(IOException e){error=e.toString();}}
}
