#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
[[ -x build/app/ax1672_viewer ]] || { echo 'Run scripts/build-native.sh first.' >&2; exit 1; }
if [[ $# == 1 && $1 == --help ]]; then exec build/app/ax1672_viewer --help; fi
if [[ ${VRX_HIGH_REFRESH:-1} == 1 ]]; then
  python3 scripts/prefer-high-refresh.py
fi
VRX_REPLAY=0
for arg in "$@"; do [[ $arg != --replay && $arg != --help ]] || VRX_REPLAY=1; done
if [[ $VRX_REPLAY == 0 ]]; then
  # Release only the web receiver, keeping its web UI available.
  python3 - <<'PY'
from pathlib import Path
import urllib.request, urllib.error
p=Path('artifacts/session-token')
if p.exists():
    r=urllib.request.Request('http://127.0.0.1:8167/api/stop', data=b'{}',
        headers={'Cookie':'vrx_session='+p.read_text().strip(),'X-VRX-Request':'1','Content-Type':'application/json'})
    try:
        with urllib.request.urlopen(r,timeout=12) as response: response.read()
    except urllib.error.URLError as error:
        print('Web receiver stop unavailable:', type(error.reason).__name__)
PY
  if [[ -r /proc/device-tree/model ]] && grep -aq 'Raspberry Pi 5' /proc/device-tree/model; then
    scripts/setup-pi5-burst.py
  fi
fi
export VRX_USB_RT=${VRX_USB_RT:-1}
exec build/app/ax1672_viewer "$@"
