package com.ax1672.vrx;
import android.app.Activity;
import android.content.Intent;
import android.os.*;
import android.widget.TextView;

/** Separate-process rescue: native USB joins cannot be interrupted by Java. */
public final class RecoveryActivity extends Activity {
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        TextView message=new TextView(this);message.setText("수신 응답 없음 · 앱을 다시 시작합니다\n진행 중이던 녹화는 저장되지 않을 수 있습니다.");
        message.setGravity(android.view.Gravity.CENTER);setContentView(message);
        int oldPid=getIntent().getIntExtra("old_pid",-1);
        // Non-exported activity; only a process of our own application may be killed.
        android.app.ActivityManager manager=(android.app.ActivityManager)getSystemService(ACTIVITY_SERVICE);
        java.util.List<android.app.ActivityManager.RunningAppProcessInfo> processes=manager.getRunningAppProcesses();
        if(processes!=null)for(android.app.ActivityManager.RunningAppProcessInfo process:processes)
            if(process.pid==oldPid&&process.uid==android.os.Process.myUid()&&process.processName.equals(getPackageName()))android.os.Process.killProcess(oldPid);
        new Handler(Looper.getMainLooper()).postDelayed(()->{
            startActivity(new Intent(this,MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK).putExtra("watchdog_resume",true));
            finish();
        },800);
    }
}
