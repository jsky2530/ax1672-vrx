#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
if [[ ! -f "$VRX_ROOT/artifacts/ax1672-vrx-debug.apk" ]]; then "$VRX_ROOT/scripts/build-apk.sh"; fi
if [[ $# -gt 0 ]]; then exec adb -s "$1" install -r "$VRX_ROOT/artifacts/ax1672-vrx-debug.apk"; fi
exec adb install -r "$VRX_ROOT/artifacts/ax1672-vrx-debug.apk"
