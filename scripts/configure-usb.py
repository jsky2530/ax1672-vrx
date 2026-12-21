#!/usr/bin/env python3
"""Generate the Linux ARM cached, ownership-swapping USB reader adaptation.
The upstream source and license remain in the pinned BirriaSDR submodule.
Every replacement checks its preimage so an upstream change fails closed.
"""
from pathlib import Path
import sys

def adapt(source):
    replacements = [
        ('#include <time.h>',
         '''#include <time.h>
#include <sched.h>'''),
        ('''static void *pump_events(void *context)
{
    struct bs_reader *reader = context;''',
         '''static void *pump_events(void *context)
{
    struct bs_reader *reader = context;
    /* Optional low-priority real-time USB completion service. DSP/JPEG stay
     * under normal scheduling. Without CAP_SYS_NICE, continue normally. */
    const char *rt = getenv("VRX_USB_RT");
    if (rt && strcmp(rt, "1") == 0) {
        struct sched_param param = {.sched_priority = 1};
        int rc = pthread_setschedparam(pthread_self(), SCHED_RR, &param);
        fprintf(stderr, "AX1672 USB event scheduling: %s\\n",
                rc ? "normal (RR permission unavailable)" : "RR priority 1");
    }'''),
        ('dev->handle ? libusb_dev_mem_alloc(dev->handle, BS_USB_BYTES) : NULL',
         'NULL /* AX1672 ARM: cacheable buffers, exchanged with queue slots */'),
        ('    uint8_t *queue;',
         '    uint8_t **queue;'),
        ('    memcpy(reader->queue + (size_t)reader->tail * BS_USB_BYTES, transfer->buffer, length);',
         '''    /* Exchange ownership under the queue mutex. The completed buffer
     * stays in its queue slot until the consumer's next take. The transfer
     * receives a spare heap buffer before it is resubmitted. DMA mappings
     * must not be used with this adaptation. */
    uint8_t *spare = reader->queue[reader->tail];
    reader->queue[reader->tail] = transfer->buffer;
    transfer->buffer = spare;'''),
        ('    reader->queue = malloc((size_t)reader->capacity * BS_USB_BYTES);',
         '    reader->queue = calloc(reader->capacity, sizeof(*reader->queue));'),
        ('    memset(reader->queue, 0, (size_t)reader->capacity * BS_USB_BYTES);',
         '''    for (unsigned i = 0; i < reader->capacity; ++i) {
        reader->queue[i] = malloc(BS_USB_BYTES);
        if (!reader->queue[i])
            goto allocation_failed;
        memset(reader->queue[i], 0, BS_USB_BYTES);
    }'''),
        ('        *data = reader->queue + (size_t)reader->head * BS_USB_BYTES;',
         '        *data = reader->queue[reader->head];'),
        ('    free(reader->queue);',
         '''    if (reader->queue)
        for (unsigned i = 0; i < reader->capacity; ++i)
            free(reader->queue[i]);
    free(reader->queue);'''),
    ]
    for old,new in replacements:
        if source.count(old)!=1:
            raise ValueError('BirriaSDR source changed; review USB adaptation: '+old)
        source=source.replace(old,new)
    return source

if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('Usage: configure-usb.py input.c output.c')
    output=Path(sys.argv[2]);result=adapt(Path(sys.argv[1]).read_text())
    if not output.exists() or output.read_text()!=result:output.write_text(result)
