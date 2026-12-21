/* SPDX-License-Identifier: GPL-2.0-only
 * Explicitly invoked physical test of the Android USB-FD bridge on Linux.
 */
#include "birriasdr.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int birriasdr_open_android_fd(birriasdr_dev_t**,int);
int main(int argc,char **argv){
 if(argc!=2){fprintf(stderr,"usage: ax1672_fd_probe /dev/bus/usb/BBB/DDD\n");return 2;}
 int fd=open(argv[1],O_RDWR|O_CLOEXEC);if(fd<0){perror("open");return 1;}
 birriasdr_dev_t *dev=NULL;int rc=birriasdr_open_android_fd(&dev,fd);
 if(rc){fprintf(stderr,"wrap: %s\n",birriasdr_strerror(rc));close(fd);return 1;}
 if(!(rc=birriasdr_set_center_freq(dev,5800000000ULL)))rc=birriasdr_set_sample_rate(dev,20000000);
 if(!rc)rc=birriasdr_set_tuner_bandwidth(dev,20000000);
 if(!rc)rc=birriasdr_set_tuner_gain_mode(dev,1);
 struct birriasdr_gain gain={5,11,0};if(!rc)rc=birriasdr_set_gain_codes(dev,&gain);
 uint32_t count=0;int16_t *iq=malloc(2097152u*4);
 if(!iq)rc=BIRRIASDR_ERROR_NO_MEMORY;
 if(!rc)rc=birriasdr_read_sync(dev,iq,2097152,&count);
 printf("Android FD bridge on Linux: samples=%u result=%s\n",count,birriasdr_strerror(rc));
 birriasdr_close(dev);free(iq);
 int owns_fd=fcntl(fd,F_GETFD)>=0;printf("Caller FD retained after libusb close: %s\n",owns_fd?"yes":"NO");close(fd);
 return rc||count!=2097152||!owns_fd?1:0;
}
