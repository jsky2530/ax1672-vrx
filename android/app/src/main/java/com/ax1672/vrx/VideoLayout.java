// SPDX-License-Identifier: GPL-2.0-only
package com.ax1672.vrx;
final class VideoLayout {
    static int[] size(int width,int height,double aspect,boolean stretch){
        if(width<=0||height<=0)return new int[]{0,0};
        if(!stretch){if(width/(double)height>aspect)width=(int)Math.round(height*aspect);else height=(int)Math.round(width/aspect);}
        return new int[]{width,height};
    }
}
