/* SPDX-License-Identifier: MIT
 * Reuse upstream's fake USB device; no real device is opened. */
#define main upstream_usb_tests
#include "../references/BirriaSDR/tests/test_usb_stream.c"
#undef main

struct taking {struct bs_reader *reader;int result;uint8_t value;size_t length;uint64_t done;};
static void *take_one(void *context)
{
    struct taking *t = context;
    const uint8_t *data = NULL;
    t->result = bs_reader_take(t->reader, &data, &t->length, 1500);
    t->value = data ? data[0] : 0;
    t->done = bs_now_ns();
    return NULL;
}

int main(void)
{
    setenv("VRX_USB_WAKE_COUNT", "1", 1);
    CHECK(upstream_usb_tests() == 0);
    birriasdr_dev_t dev = {0};
    struct bs_reader *reader;
    reset_mock(0, 0);
    CHECK(bs_reader_create(&dev, 4, &reader) == 0);
    CHECK(bs_reader_start(reader) == 0);
    struct taking t = {.reader = reader};
    pthread_t consumer;
    CHECK(pthread_create(&consumer, NULL, take_one, &t) == 0);
    /* The consumer is waiting; deliver ONE completion, not the normal four.
     * A lost wake would hold it until the 1.5 second take timeout. */
    bs_sleep_us(100000);
    uint64_t released = bs_now_ns();
    pthread_mutex_lock(&mock.mutex);
    mock.limit = 1;
    pthread_mutex_unlock(&mock.mutex);
    CHECK(pthread_join(consumer, NULL) == 0);
    CHECK(t.result == 0 && t.length == 16 && t.value == 1);
    CHECK(t.done >= released && t.done - released < UINT64_C(750000000));
    bs_reader_destroy(reader);
    reset_mock(0, 0);
    puts("PASS: one completion wakes consumer without batching timeout");
    return 0;
}
