#!/usr/bin/env python3
"""Volatile AX1672 USB burst configuration. Never flashes firmware.
Based on BirriaSDR tools/flipper-one/birria_burst.c (MIT, BirriaSDR Authors).
This board's verified descriptor is at 0x7c053020, not Flipper One's address.
"""
import ctypes as c
import pathlib
import sys
import time

BASE = 0x7c053020

def patch_word(descriptor, ram, target):
    # Only the exact tested configuration layout is supported. Match all bytes
    # before writing; a different ROM/layout must be investigated separately.
    if len(descriptor) != 135 or descriptor[:25] != bytes.fromhex(
            '09028700010105a0140904000009ffffff0107058402000400'):
        raise RuntimeError('Unsupported USB descriptor layout; no write performed')
    if descriptor[25:27] != b'\x06\x30' or descriptor[27] not in (0, 3, 15):
        raise RuntimeError('Unsupported burst descriptor; no write performed')
    if ram[:len(descriptor)] != descriptor:
        raise RuntimeError('Descriptor RAM does not match device; no write performed')
    if target not in (0, 3, 15):
        raise ValueError('burst must be 0, 3 or 15')
    return descriptor[24:27] + bytes([target])

def devices():
    found=[]
    for p in pathlib.Path('/sys/bus/usb/devices').iterdir():
        try:
            if (p/'idVendor').read_text().strip()=='0e8d' and (p/'idProduct').read_text().strip()=='7961':
                found.append(p)
        except OSError:
            pass
    return found

def main():
    target=0 if sys.argv[1:]==['--restore'] else 15
    if sys.argv[1:] and sys.argv[1:]!=['--restore']:
        raise RuntimeError('Usage: setup-pi5-burst.py [--restore]')
    found=devices()
    if len(found)!=1:
        raise RuntimeError('Exactly one AX1672 must be connected')
    port=found[0]
    if (port/'speed').read_text().strip()!='5000':
        raise RuntimeError('AX1672 must be on a USB 3 port')
    u=c.CDLL('libusb-1.0.so.0');ptr=c.c_void_p
    u.libusb_init.argtypes=[c.POINTER(ptr)]
    u.libusb_exit.argtypes=[ptr]
    u.libusb_open_device_with_vid_pid.argtypes=[ptr,c.c_uint16,c.c_uint16]
    u.libusb_open_device_with_vid_pid.restype=ptr
    for name in ('libusb_close','libusb_reset_device'):
        getattr(u,name).argtypes=[ptr]
    for name in ('libusb_claim_interface','libusb_release_interface'):
        getattr(u,name).argtypes=[ptr,c.c_int]
    u.libusb_control_transfer.argtypes=[ptr,c.c_uint8,c.c_uint8,c.c_uint16,c.c_uint16,ptr,c.c_uint16,c.c_uint]
    ctx=ptr();handle=None;claimed=False
    if u.libusb_init(c.byref(ctx)):
        raise RuntimeError('libusb init failed')
    try:
        handle=u.libusb_open_device_with_vid_pid(ctx,0x0e8d,0x7961)
        if not handle:raise RuntimeError('Cannot open AX1672; check USB permissions')
        if u.libusb_claim_interface(handle,0):raise RuntimeError('Stop the receiver and other USB users first')
        claimed=True
        def transfer(kind,request,value,index,length,payload=None):
            b=(c.c_ubyte*length)()
            if payload is not None:b[:]=payload
            rc=u.libusb_control_transfer(handle,kind,request,value,index,b,length,1000)
            if rc!=length:raise RuntimeError(f'USB control transfer failed: {rc}')
            return bytes(b)
        descriptor=transfer(0x80,6,0x200,0,135)
        ram=b''.join(transfer(0xdf,0x63,(BASE+i)>>16,(BASE+i)&65535,4) for i in range(0,136,4))
        word=patch_word(descriptor,ram,target)
        # Even the no-op case validates the complete descriptor and RAM layout.
        if descriptor[27]!=target:
            a=BASE+24
            transfer(0x5f,0x66,a>>16,a&65535,4,word)
            check=transfer(0x80,6,0x200,0,135)
            if check!=descriptor[:27]+bytes([target])+descriptor[28:]:
                transfer(0x5f,0x66,a>>16,a&65535,4,descriptor[24:28])
                raise RuntimeError('Verification failed; original word restored')
            rc=u.libusb_reset_device(handle)
            if rc not in (0,-4,-5):raise RuntimeError(f'USB reset failed: {rc}; reconnect AX1672 to restore')
        # Re-enumeration changes the device address and applies fresh udev ACLs.
    finally:
        if handle:
            if claimed:u.libusb_release_interface(handle,0)
            u.libusb_close(handle)
        u.libusb_exit(ctx)
    for _ in range(100):
        try:
            raw=(port/'descriptors').read_bytes();i=0;endpoint=None
            while i+2<=len(raw) and raw[i]>=2:
                size,kind=raw[i:i+2]
                if kind==5:endpoint=raw[i+2]
                if kind==48 and endpoint==0x84 and raw[i+2]==target:
                    print(f'AX1672 USB burst {target} verified. Power removal restores the ROM default.')
                    return
                i+=size
        except (OSError,IndexError):pass
        time.sleep(.1)
    raise RuntimeError('Host descriptor did not update; reconnect AX1672 to restore')

if __name__=='__main__':
    try:main()
    except (OSError,RuntimeError) as e:
        print(f'USB burst setup: {e}',file=sys.stderr);sys.exit(1)
