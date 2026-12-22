# AX1672 VRX

Experimental analog FPV receiver for AX1672, with Android and Linux/browser interfaces. Based on BirriaSDR and fpvDROID; see [third-party notices](THIRD_PARTY_NOTICES.md). Licensed GPL-2.0-only.

## Raspberry Pi 5

[한국어 설치 및 실행 안내](docs/RASPBERRY_PI_5.md)

Use 64-bit Raspberry Pi OS and a USB 3 port. Native ARM64 build/install scripts are included. The native persistent front-buffer backend has been tested at 1080p 240Hz, including mouse controls and desktop restoration. The user reports G2G in the 30 ms range on their camera/monitor setup; this is not a guarantee for other panels. GitHub CI builds and tests both x86_64 and ARM64 on Ubuntu; these artifacts are not portable Pi OS binary releases.

```bash
git clone https://github.com/jsky2530/ax1672-vrx.git
cd ax1672-vrx
scripts/setup-pi5.sh
sudo scripts/setup-pi5-usb.sh "$(id -un)"
# Log out/in, unplug AX1672 for 3 seconds, then reconnect.
scripts/run-pi5.sh
```

Open the token-bearing URL printed by the server on a local or LAN browser. The AX1672 is used as a receiver, so use onboard Wi-Fi/Ethernet for networking.

For direct monitor output (no browser), build and launch the optional persistent scanout backend:

```bash
scripts/build-native.sh --front-buffer --user-deps
python3 scripts/install-native-desktop.py
scripts/run-direct.sh --front-buffer
```

The original **AX1672 Direct HDMI** backend remains available. See the Pi guide for permissions, controls, timing definitions and limitations.

## Linux desktop

Install CMake, Ninja, C/C++ compiler, libusb development files, libjpeg development files, Python 3 with Pillow/qrcode and FFmpeg. Initialize `references/BirriaSDR` and `references/fpvDROID` submodules, run `scripts/build-linux.sh`, then `python3 server.py`. `scripts/setup-device.sh` configures USB permissions and disables the conflicting mt7921u Wi-Fi driver. The web interface supports channel controls, analog video, diversity options, logs and video-only MP4 recording. Only expose the server to a trusted LAN.

## Android

**0.3.7 experimental:** cached USB buffer ownership exchange, immediate consumer wake and smaller analog callbacks in low-latency mode, plus USB queue timing in the consolidated log. [Changes and validation](docs/ANDROID_LATENCY.md). The arm64 debug APK uses the same signing certificate as 0.3.6. S20 FE RF stability, thermals and G2G have not yet been tested for this version.

[APK downloads](https://github.com/jsky2530/ax1672-vrx/releases). Local build output: `artifacts/ax1672-vrx-0.3.7-debug.apk`.

The `android/` project uses the Gradle wrapper, JDK 21, Android SDK and NDK versions declared in its build files. Initialize all submodules before building. `scripts/build-apk.sh` supports the original local development tool layout; Android Studio can use its own SDK setup.

Features include analog reception, diversity, fullscreen/rotation controls, front-buffer display, received audio, MP4 recording and recording status, saved preferences/logs and receiver recovery. Hardware-dependent features remain experimental. Android performance measurements do not establish Raspberry Pi performance. HDZero is not part of the Pi validation scope; line-selection combining remains future work.

## Source and validation

Pinned dependency revisions are in `references.lock.json` and git submodules. Linux CI builds the receiver and runs queue, audio, diversity and service tests. Hardware reception, USB stability, recording throughput and end-to-end latency require physical testing. No private field logs or device identifiers are included.
