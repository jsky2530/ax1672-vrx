# Android 0.3.7 latency changes

The Android renderer already uses fpvDROID's strip updates, latest-picture queue,
EGL front-buffer path where supported, and composition-aligned fallback otherwise.
Pi's direct DRM scanout implementation is not an Android backend. No root access,
driver replacement, or new rendering framework is required by this update.

## Changes

- Android now builds the generated cached USB reader also used on ARM Linux.
  Completed transfer buffers exchange ownership with queue slots instead of copying
  the entire completion into a second buffer. Transfers use ordinary heap buffers
  instead of requesting USB DMA mappings, whose CPU access properties depend on
  the kernel. This is not a claim of zero-copy from USB hardware to the decoder.
- For analog reception started with **저지연 수신·출력** enabled, wake the consumer
  on the first completion rather than waiting for four, and deliver callbacks of
  32,768 complex samples instead of 65,536. At two 40 MS/s paths, callback packing
  represents about 0.410 ms instead of 0.819 ms. These are batching intervals,
  not measured G2G savings. USB transfer size, queued-transfer depth and framing
  recovery are unchanged; raw byte chunks are not discarded to manufacture latency.
- With low latency disabled, wake batching returns to four and callbacks to 65,536
  on the next receiver start. Starts in HDZero mode retain those original sizes.
  The cached ownership reader remains in use in all modes.
- Native telemetry includes the USB completion-to-consumer queue, previously
  excluded from the application's IQ queue timer. Reporting uses the existing
  consolidated JSONL diagnostic log without printing once per transfer.

## Diagnostic fields

| Field | Meaning |
|---|---|
| `usb_reader` | `cached_ownership_swap` for this build |
| `usb_wake_completions` | Wake threshold selected at receiver start |
| `usb_callback_samples` | Complex samples per callback, both paths combined |
| `usb_completion_count` | Consumed completions in the latest reporting window |
| `usb_completion_to_take_mean_ms` / `usb_completion_to_take_max_ms` | Callback arrival to consumer take, including parked time |
| `usb_queued_at_take_peak` | Queue occupancy observed when taking a completion, including the lent buffer |
| `usb_timing_age_ms` | Age of the last report; -1 means no report yet |

The report updates about once per second while data is consumed. The measurement
excludes the chip's internal buffers, on-wire USB/kernel-to-callback time,
unpacking after take, DSP and display scanout. Do not add it directly to G2G or
interpret stale reports as current USB activity. The existing renderer `front`
field reports actual front-buffer activation, separately from the requested setting.

## Validation and device test

The generated reader's fake-USB tests exercise ownership, ordered backpressure,
allocation/submission failures and cancellation with both wake policies. A waiting
consumer test delivers only one completion and checks that it does not wait for
the batching timeout. The Android arm64 APK is compiled with the real callback
bridge. S20 FE runtime, thermals, power use, RF continuity and external G2G have
not been measured for this version: the user requested an APK without connecting
the phone.

For an A/B test, keep camera/VTX, phone refresh rate, recording/audio and display
position unchanged. Compare 0.3.6 and 0.3.7 with low latency/front buffer enabled,
then compare low latency disabled if stability or CPU use regresses. Save the
consolidated log after each run. The second comparison also changes partial-frame
display, so it does not isolate the USB changes by itself.

Relevant upstream implementations: pinned `references/BirriaSDR/src/usb_stream.c`,
`references/libusb/libusb/os/linux_usbfs.c`, and fpvDROID's
`native/render/{screen.h,front_buffer.cpp}`. Android's official
[front-buffer rendering documentation](https://developer.android.com/develop/ui/views/touch-and-input/stylus-input/advanced-stylus-features)
also distinguishes front-buffer updates from conventional buffered rendering.
