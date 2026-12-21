#!/usr/bin/env bash
# Native system toolchain: Raspberry Pi OS 64-bit, Debian, Ubuntu.
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cmake -S "$VRX_ROOT" -B "$VRX_ROOT/build/app" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$VRX_ROOT/build/app" --target ax1672_rx kp_gen -j "${VRX_JOBS:-2}"
