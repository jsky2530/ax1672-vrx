#!/usr/bin/env bash
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
VRX_TOOLS="$VRX_ROOT/.tools/root/usr"
export PATH="$VRX_TOOLS/bin:$PATH"
export LD_LIBRARY_PATH="$VRX_TOOLS/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CC="$VRX_TOOLS/bin/x86_64-linux-gnu-gcc-15"
export CXX="$VRX_TOOLS/bin/x86_64-linux-gnu-g++-15"
export CFLAGS="-I\"$VRX_TOOLS/include\""
export CXXFLAGS="$CFLAGS"
