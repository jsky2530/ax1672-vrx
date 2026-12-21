#!/usr/bin/env bash
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/env.sh"
cmake -S "$VRX_ROOT" -B "$VRX_ROOT/build/app" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DLIBUSB_INCLUDE_DIR="$VRX_TOOLS/include/libusb-1.0" \
  -DLIBUSB_LIBRARY=/usr/lib/x86_64-linux-gnu/libusb-1.0.so.0 \
  -DJPEG_INCLUDE_DIR="$VRX_TOOLS/include" -DJPEG_LIBRARY=/usr/lib/x86_64-linux-gnu/libjpeg.so.8
cmake --build "$VRX_ROOT/build/app" --target ax1672_rx kp_gen -j 4
