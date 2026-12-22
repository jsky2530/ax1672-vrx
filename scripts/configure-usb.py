#!/usr/bin/env python3
"""Generate the Linux ARM / Android cached, ownership-swapping USB reader.
The upstream source and license remain in the pinned BirriaSDR submodule.
Every replacement checks its preimage so an upstream change fails closed.
"""
from pathlib import Path
import sys

def adapt(source):
    replacements = [
        ('    bool pending, dev_mem;',
         '    bool pending, dev_mem;\n    uint64_t completed_ns;'),
        ('    unsigned *lengths;', '''    unsigned *lengths;
    /* Opt-in host completion-to-consumer timing; not device/USB wire time. */
    bool latency_enabled;
    unsigned wake_count;
    uint64_t completed_ns[BS_QUEUE_SLOTS];
    uint64_t latency_start, latency_sum, latency_max, latency_n;
    unsigned latency_peak;'''),
        ('/* Peak and gap bookkeeping for one completion that carried data. */', '''static uint64_t latency_now(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000u + now.tv_nsec;
}

/* Peak and gap bookkeeping for one completion that carried data. */'''),
        ('    reader->dev = dev;', '''    reader->dev = dev;
    const char *latency = getenv("VRX_USB_LATENCY");
    reader->latency_enabled = latency && strcmp(latency, "1") == 0;
    reader->wake_count = BS_WAKE_COUNT;
    const char *wake = getenv("VRX_USB_WAKE_COUNT");
    if (wake && wake[0] >= '1' && wake[0] <= '4' && wake[1] == 0)
        reader->wake_count = (unsigned)(wake[0] - '0');
#ifdef VRX_USB_TIMING_CALLBACK
    reader->latency_enabled = true;
    unsigned requested = vrx_usb_wake_count();
    if (requested >= 1 && requested <= 4) reader->wake_count = requested;
#endif'''),
        ('wake = reader->count >= BS_WAKE_COUNT;',
         'wake = reader->count >= reader->wake_count;'),
        ('    struct bs_reader *reader = slot->reader;\n    pthread_mutex_lock(&reader->mutex);', '''    struct bs_reader *reader = slot->reader;
    if (reader->latency_enabled)
        slot->completed_ns = latency_now();
    pthread_mutex_lock(&reader->mutex);'''),
        ('    reader->lengths[reader->tail] = (unsigned)length;', '''    reader->lengths[reader->tail] = (unsigned)length;
    if (reader->latency_enabled)
        reader->completed_ns[reader->tail] =
            ((struct transfer_slot *)transfer->user_data)->completed_ns;'''),
        ('    struct timespec deadline;\n    int result = 0;', '''    struct timespec deadline;
    uint64_t report_n = 0, report_sum = 0, report_max = 0;
    unsigned report_peak = 0;
    int result = 0;'''),
        ('        reader->lent = true;\n    }\n    pthread_mutex_unlock(&reader->mutex);\n    return result;', '''        reader->lent = true;
        if (reader->latency_enabled) {
            uint64_t now = latency_now();
            uint64_t age = now - reader->completed_ns[reader->head];
            if (!reader->latency_start) reader->latency_start = now;
            reader->latency_sum += age;
            ++reader->latency_n;
            if (age > reader->latency_max) reader->latency_max = age;
            if (reader->count > reader->latency_peak) reader->latency_peak = reader->count;
            if (now - reader->latency_start >= 1000000000u) {
                report_n = reader->latency_n;
                report_sum = reader->latency_sum;
                report_max = reader->latency_max;
                report_peak = reader->latency_peak;
                reader->latency_n = reader->latency_sum = reader->latency_max = 0;
                reader->latency_peak = 0;
                reader->latency_start = now;
            }
        }
    }
    pthread_mutex_unlock(&reader->mutex);
    /* Logging must not hold up the USB event thread's queue lock. */
    if (report_n) {
#ifdef VRX_USB_TIMING_CALLBACK
        vrx_usb_latency_report(report_n, report_sum / (double)report_n / 1e6,
                               report_max / 1e6, report_peak);
#else
        fprintf(stderr, "{\\"event\\":\\"usb_queue_timing\\",\\"count\\":%llu,"
                "\\"completion_to_take_mean_ms\\":%.6f,\\"completion_to_take_max_ms\\":%.6f,"
                "\\"queued_at_take_peak\\":%u}\\n",
                (unsigned long long)report_n, report_sum / (double)report_n / 1e6,
                report_max / 1e6, report_peak);
#endif
    }
    return result;'''),
        ('#include <time.h>',
         '''#include <time.h>
#include <sched.h>
#ifdef VRX_USB_TIMING_CALLBACK
extern unsigned vrx_usb_wake_count(void);
extern void vrx_usb_latency_report(uint64_t count, double mean_ms, double max_ms, unsigned peak);
#endif'''),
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
