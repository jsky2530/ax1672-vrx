/* SPDX-License-Identifier: BSD-3-Clause-Clear
 * Android USB permission bridge, using the upstream register transport unchanged.
 * libusb wraps the FD granted by Android; Java owns it until receiver shutdown.
 */
#include "../../references/BirriaSDR/src/usb.c"
int bs_android_wrap(birriasdr_dev_t *dev, int fd)
{
    struct libusb_init_option options = {.option=LIBUSB_OPTION_NO_DEVICE_DISCOVERY};
    int result = libusb_init_context(&dev->usb, &options, 1);
    if (result < 0) return bs_usb_error(result);
    BS_TRY(bs_usb_error(libusb_wrap_sys_device(dev->usb, (intptr_t)fd, &dev->handle)));
    libusb_device *usb = libusb_get_device(dev->handle);
    struct libusb_device_descriptor descriptor;
    BS_TRY(bs_usb_error(libusb_get_device_descriptor(usb,&descriptor)));
    if(descriptor.idVendor!=0x0e8d || descriptor.idProduct!=0x7961)
        return BIRRIASDR_ERROR_UNSUPPORTED;
    const struct bs_usb_id *id=bs_lookup_id(descriptor.idVendor,descriptor.idProduct);
    if(!id || !id->qualified || libusb_get_device_speed(usb)<LIBUSB_SPEED_SUPER)
        return BIRRIASDR_ERROR_UNSUPPORTED;
    dev->backend=id->backend;
    dev->min_frequency=id->min_frequency;dev->max_frequency=id->max_frequency;
    dev->frequency=dev->backend->default_frequency;dev->rate=dev->backend->default_rate;dev->decimation=1;
    BS_TRY(find_interface(dev,usb));
    result=libusb_kernel_driver_active(dev->handle,dev->interface_number);
    if(result==1)return BIRRIASDR_ERROR_BUSY;
    if(result<0 && result!=LIBUSB_ERROR_NOT_SUPPORTED)return bs_usb_error(result);
    result=libusb_claim_interface(dev->handle,dev->interface_number);
    if(result<0){dev->interface_number=-1;return bs_usb_error(result);}
    dev->io=(struct bs_io){.context=dev,.read32=usb_read32,.write32=usb_write32,
      .write32x2=usb_write32x2,.write_block=usb_write_block,.read_block=usb_read_block};
    return dev->backend->identify(dev);
}
