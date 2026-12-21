// JNI bridge to the unmodified GPL-2.0 fpvDROID DVR input.
package com.fpvdroid.app;
import android.view.Surface;
public final class DvrInput {
 public static native long begin(int width,int height,boolean layer);
 public static native void detach(long handle);
 public static native boolean stopped(long handle);
 public static native boolean open(long handle,Surface surface,int width,int height);
 public static native int run(long handle);
 public static native void close(long handle);
 public static native int dispose(long handle);
 public static native void calmThread(String name);
}
