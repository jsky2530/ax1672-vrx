#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
VRX_ARGS=(-DVRX_NATIVE_VIEWER=ON)
if [[ ${1:-} == --user-deps ]]; then
  mkdir -p .native-deps/debs
  (cd .native-deps/debs
   apt-get download libsdl2-dev libsdl2-2.0-0 libsdl2-ttf-dev libsdl2-ttf-2.0-0
   for package in *.deb; do dpkg-deb -x "$package" ../root; done)
fi
if [[ -d .native-deps/root/usr/include/SDL2 ]]; then
  VRX_ARCH=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
  VRX_ARGS+=("-DSDL2_INCLUDE_DIR=$VRX_ROOT/.native-deps/root/usr/include/SDL2"
    "-DSDL2_LIBRARY=$VRX_ROOT/.native-deps/root/usr/lib/$VRX_ARCH/libSDL2.so"
    "-DSDL2_TTF_LIBRARY=$VRX_ROOT/.native-deps/root/usr/lib/$VRX_ARCH/libSDL2_ttf.so")
fi
if [[ -r /proc/device-tree/model ]] && grep -aq 'Raspberry Pi 5' /proc/device-tree/model; then
  VRX_ARGS+=(-DCMAKE_C_FLAGS=-mcpu=cortex-a76 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a76)
fi
cmake -S . -B build/app -G Ninja -DCMAKE_BUILD_TYPE=Release "${VRX_ARGS[@]}"
cmake --build build/app --target ax1672_viewer -j "${VRX_JOBS:-2}"
echo 'Native viewer built. Optional USB thread priority: sudo /usr/sbin/setcap cap_sys_nice=ep build/app/ax1672_viewer'
