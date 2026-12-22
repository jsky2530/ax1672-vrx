#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
VRX_ARGS=(-DVRX_NATIVE_VIEWER=ON)
VRX_BUILD=build/app
VRX_FRONT=0
VRX_DEPS=0
for arg in "$@"; do
  case "$arg" in
    --front-buffer) VRX_FRONT=1; VRX_BUILD=build/front-buffer ;;
    --user-deps) VRX_DEPS=1 ;;
    *) echo "Unknown option: $arg" >&2; exit 2 ;;
  esac
done
if [[ $VRX_DEPS == 1 ]]; then
  mkdir -p .native-deps/debs
  (cd .native-deps/debs
   apt-get download libsdl2-dev libsdl2-2.0-0 libsdl2-ttf-dev libsdl2-ttf-2.0-0 libdrm-dev libdrm2
   for package in *.deb; do dpkg-deb -x "$package" ../root; done)
fi
if [[ $VRX_FRONT == 1 ]]; then
  VRX_ARGS+=(-DVRX_DRM_FRONT_BUFFER=ON)
  if [[ -f .native-deps/root/usr/include/xf86drm.h ]]; then
    VRX_ARCH=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
    VRX_ARGS+=("-DDRM_INCLUDE_DIR=$VRX_ROOT/.native-deps/root/usr/include"
      "-DDRM_UAPI_INCLUDE_DIR=$VRX_ROOT/.native-deps/root/usr/include/libdrm"
      "-DDRM_LIBRARY=$VRX_ROOT/.native-deps/root/usr/lib/$VRX_ARCH/libdrm.so")
  fi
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
cmake -S . -B "$VRX_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release "${VRX_ARGS[@]}"
cmake --build "$VRX_BUILD" --target ax1672_viewer -j "${VRX_JOBS:-2}"
echo "Native viewer built. Optional USB thread priority: sudo /usr/sbin/setcap cap_sys_nice=ep $VRX_BUILD/ax1672_viewer"
