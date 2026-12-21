#!/usr/bin/env bash
# Native system toolchain: Raspberry Pi OS 64-bit, Debian, Ubuntu.
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
VRX_CPU_ARGS=()
if [[ -r /proc/device-tree/model ]] && tr -d '\0' < /proc/device-tree/model | grep -q 'Raspberry Pi 5'; then
  VRX_CPU_ARGS=(-DCMAKE_C_FLAGS=-mcpu=cortex-a76 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a76)
fi
cmake "${VRX_CPU_ARGS[@]}" -S "$VRX_ROOT" -B "$VRX_ROOT/build/app" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$VRX_ROOT/build/app" --target ax1672_rx kp_gen -j "${VRX_JOBS:-2}"
