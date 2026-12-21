# Third-party source and licenses

This combined receiver is GPL-2.0-only. Source pins are in `references.lock.json`.

- **fpvDROID** (Auburn/fpvDROID): GPL-2.0. The unmodified analog and HDZero DSP source is compiled from `references/fpvDROID/native/dsp`. Preserve its `THIRD_PARTY_NOTICES.md`, including Play RX / kepyur credits. The unmodified `native/radio/combine.cpp` is also linked for Best and MRC diversity. The Android app also links the unmodified `native/render` renderer and `Screen` / `FrontBuffer` implementation, and its unmodified `native/jni/dvr.cpp` GPU recording input. `native/hdz_watch_ax.*` and `native/hdz_select_ax.*` are GPL-2.0 adaptations of its HDZero threaded watch and selector: native AX1672 CS16 input replaces Realtek packed words, with the Realtek six-sample path skew and DC-filter inverse removed. The unmodified HDZero goggles OSD font is included under the MIT notice in fpvDROID-NOTICES.txt. RSSI selection is implemented locally. This project does not use its Realtek radio register layer.
- **fpvforlaptap** (jiwanlee0502-create/fpvforlaptap): GPL-2.0. Consulted for the desktop controls, channel scanning and recording workflow. Its Windows/Realtek backend is not claimed to support AX1672 and is not linked here.
- **BirriaSDR research fork** (Tangy-Soup/BirriaSDR-research): MIT overall; some transport/backend files BSD-3-Clause-Clear. Preserve `LICENSE`, `LICENSES/`, and individual file headers. Android adds descriptor-opening adapters in `android/native/device_android.c` and `usb_android.c`; original sources remain unchanged.
- **libusb 1.0.29**: LGPL-2.1-or-later (`references/libusb/COPYING`). Android builds a static library from this pinned source. Desktop uses the system libusb shared library. Complete relinkable source/build scripts are included.
- **libjpeg-turbo**: system shared library on desktop; the locally extracted development package contains the upstream license notices.
- **imageio-ffmpeg**: BSD-2-Clause Python package; its bundled FFmpeg executable has its own GPL/LGPL notices in the installed package. Used to make H.264 MP4 recordings; not included in the Android APK.
- Python web dependencies are pinned in `requirements.lock`; browser test dependency Playwright is development-only.

When redistributing APKs or binaries, provide the corresponding project source and these exact reference revisions and preserve their license texts. The Android app's bundled assets include the relevant license notices.

- **AndroidX Core 1.15.0**: Apache-2.0. Used for the Android version-compatible non-exported USB permission receiver; transitive AndroidX components retain their own packaged notices.

- **Pi USB adaptations**: Linux ARM builds optionally compile a generated copy of BirriaSDR's `usb_stream.c` using cacheable heap buffers, exchanging buffer ownership instead of copying completions, and optional SCHED_RR priority 1 for its event thread; the pinned submodule stays unchanged. `scripts/setup-pi5-burst.py` adapts the MIT-licensed BirriaSDR Authors' `tools/flipper-one/birria_burst.c` at flipperdevices/BirriaSDR revision `2ec8116`, with exact AX1672 descriptor/RAM validation, a board-specific address, burst 15, and host re-enumeration verification. These settings are volatile.
