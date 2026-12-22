# fpvDROID / AX1672 latency comparison (2026-12-22)

Reviewed fpvDROID `a03c0bb8685ceb8563658a37144c06b020eeb72e` and its
wifi-sdr submodule `a79f7010d1dcbfcae50a0ea06d918a926a5d96a5`.
This is a source comparison, not a matched hardware G2G benchmark.

## Reported measurements

[fpvDROID README](https://github.com/Auburn/fpvDROID/blob/a03c0bb8685ceb8563658a37144c06b020eeb72e/README.md)
reports 9 ms first pixel / 17 ms average at the top. Its separate measured-latency
section reports 13 ms first change / 22 ms half-picture change on a Pixel 8 Pro at
120 Hz, filmed at 240 fps. These are distinct reported results; neither establishes
the AX1672/Pi/camera/monitor floor. First change and half-picture change must be
measured separately, with the same camera, target position and display settings.

## Source differences

| Stage | fpvDROID | Current Pi native viewer |
|---|---|---|
| Partial decoding | 32 field-line strips | Already uses the fpvDROID strip decoder |
| Pending picture | Accumulate changed rows, latest data wins | Already coalesces changed rows in one mailbox |
| Display | Where supported, EGL single-buffer drawing; only changed screen band is drawn | SDL/KMS swaps display buffers; partial texture upload still draws the scene |
| Unsupported front buffer | Schedule strips near compositor composition time | Direct KMS bypasses desktop compositor, but does not mean front-buffer drawing |
| Transport | RTL8812BU bank has 8,192 samples (~0.205 ms at 40 MS/s) | Birria callback packs 65,536 complex samples (~0.819 ms for two 40 MS/s paths) |
| Host USB wake | Different wifi-sdr transport | Birria wakes waiting consumer after four completed transfers; 20 ms take timeout is not a mandatory sleep |
| Device timing | Firmware shipping timestamps, late-bank rejection/skip | Host callback timestamp previously excluded the earlier USB completion queue |

The two sample batches occur at different API boundaries and cannot be treated as
equivalent end-to-end transport delays. Pending USB transfer depth and maximum FIFO
capacity do not equal occupied queue latency. Large USB buffers must not simply be
dropped: framing and sample-loss reporting must stay correct.

Relevant upstream sources: [screen.h](https://github.com/Auburn/fpvDROID/blob/a03c0bb8685ceb8563658a37144c06b020eeb72e/native/render/screen.h),
[front_buffer.cpp](https://github.com/Auburn/fpvDROID/blob/a03c0bb8685ceb8563658a37144c06b020eeb72e/native/render/front_buffer.cpp),
and the pinned `third_party/wifi-sdr/src/{receiver.cpp,stream88xx.h,stream88xx.cpp}`.
The Pi session previously reported neither `EGL_KHR_mutable_render_buffer` nor
`EGL_ANDROID_front_buffer_auto_refresh`. Copying Android EGL enablement therefore
does not enable that path on this Pi. A separate DRM scanout implementation would
need measured synchronization and tearing behavior.

## New diagnostic (not enabled by default)

For a build with `VRX_CACHED_USB=ON` (default on ARM Linux):

```sh
scripts/run-native.sh --usb-latency
# Or pass --usb-latency through scripts/run-direct.sh.
```

`VRX_USB_LATENCY=1` also enables the generated Birria reader diagnostic.
Once per second of consumed data, stderr emits `usb_queue_timing` with count,
`completion_to_take_mean_ms`, `completion_to_take_max_ms`, and
`queued_at_take_peak` (includes the transfer currently being lent).
The timestamp is taken at the libusb completion callback before locking; it
survives parked transfers and queue buffer ownership swaps. Logging occurs outside
the queue lock. No extra timestamp calls run when disabled.

This measures completion callback to consumer take, including parked time. It
excludes device SRAM, USB wire/kernel-to-callback time, subsequent unpacking, DSP,
display scanout, and panel response. It is not G2G. Diagnostic logging can itself
perturb scheduling; compare runs with it disabled as well.

Next controlled experiments: use this metric to determine whether the hidden
queue is actually old; then compare wake threshold and callback size independently,
tracking recovery/sample loss and CPU load. Investigate direct scanout separately.
Do not conclude that the adapter adds tens of milliseconds from the current host
metrics alone.
