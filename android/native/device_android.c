/* SPDX-License-Identifier: MIT
 * Android USB-permission descriptor entrypoint. Upstream device API stays intact.
 */
#include "../../references/BirriaSDR/src/device.c"
int bs_android_wrap(birriasdr_dev_t*,int);
int birriasdr_open_android_fd(birriasdr_dev_t **out,int fd)
{
    if(!out || fd<0)return BIRRIASDR_ERROR_INVALID;
    *out=NULL;
    birriasdr_dev_t *dev=calloc(1,sizeof(*dev));
    if(!dev)return BIRRIASDR_ERROR_NO_MEMORY;
    dev->lock_fd=-1;dev->interface_number=-1;
    atomic_init(&dev->run_state,BS_IDLE);atomic_init(&dev->frequency,0);atomic_init(&dev->bandwidth,0);
    if(pthread_mutex_init(&dev->control_mutex,NULL)){free(dev);return BIRRIASDR_ERROR_NO_MEMORY;}
    dev->gain=(struct birriasdr_gain){1,4,0};
    int result=bs_android_wrap(dev,fd);
    if(result<0){bs_usb_close(dev);pthread_mutex_destroy(&dev->control_mutex);free(dev);return result;}
    atomic_store(&dev->bandwidth,dev->backend->default_bandwidth);
    atomic_store(&dev->packet_detect_suppression,0u);atomic_store(&dev->receive_chain,0u);atomic_store(&dev->channel_filter,0u);
    *out=dev;return 0;
}
