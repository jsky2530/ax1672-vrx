package com.ax1672.vrx;
import java.util.concurrent.*;

/** One USB command owner, with a heartbeat readable without entering JNI. */
final class ControlExecutor extends ThreadPoolExecutor {
    volatile long startedNanos;
    ControlExecutor() { super(1,1,0,TimeUnit.MILLISECONDS,new LinkedBlockingQueue<Runnable>()); }
    @Override protected void beforeExecute(Thread thread,Runnable task) { startedNanos=System.nanoTime(); }
    @Override protected void afterExecute(Runnable task,Throwable error) { startedNanos=0; }
    long busyMillis() { long start=startedNanos;return start==0?0:TimeUnit.NANOSECONDS.toMillis(System.nanoTime()-start); }
}
