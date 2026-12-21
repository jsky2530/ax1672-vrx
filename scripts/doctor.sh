#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
.venv/bin/python - <<'PY'
from server import device_info
from pathlib import Path
import json,subprocess
print('AX1672 장치:')
print(json.dumps(device_info(),indent=2,ensure_ascii=False))
for f in ('build/app/ax1672_rx','artifacts/ax1672-vrx-debug.apk'):
 print(f, '준비됨' if Path(f).is_file() else '없음')
print('Android 연결:')
subprocess.run(['adb','devices'])
print('USB 5000 이상, accessible=true, drivers=[] 이면 SDR 수신 준비 상태입니다.')
PY
