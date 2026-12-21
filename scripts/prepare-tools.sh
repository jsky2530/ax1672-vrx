#!/usr/bin/env bash
# Ubuntu development toolchain, installed locally without root. Network is needed once.
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
mkdir -p .tools/debs .tools/root artifacts logs recordings
python3 - <<'PY'
from pathlib import Path
import json,subprocess
for name,info in json.loads(Path('references.lock.json').read_text()).items():
 p=Path('references')/name
 if not (p/'.git').exists():
  subprocess.run(['git','clone',info['url'],str(p)],check=True)
  subprocess.run(['git','-C',str(p),'checkout',info['commit']],check=True)
 actual=subprocess.check_output(['git','-C',str(p),'rev-parse','HEAD'],text=True).strip()
 if actual!=info['commit']:raise SystemExit(f'{name}: pinned revision differs; inspect before building')
PY
(
 cd .tools/debs
 apt-get download gcc-15-x86-64-linux-gnu g++-15-x86-64-linux-gnu cpp-15-x86-64-linux-gnu \
 libgcc-15-dev libstdc++-15-dev cmake cmake-data ninja-build libusb-1.0-0-dev libjpeg-turbo8-dev \
 libjsoncpp26 librhash1 pkgconf pkgconf-bin libpkgconf7
 for package in *.deb; do dpkg-deb -x "$package" ../root; done
)
PYTHON_BIN=${VRX_PYTHON:-$(command -v python3.12 || command -v python3)}
"$PYTHON_BIN" -m venv .venv
.venv/bin/pip install -r requirements.lock
scripts/build.sh
build/app/dsp/kp_gen artifacts/test-ntsc --frames 12 --label F4 --mhz 5800 --centre 5800
printf '\nDesktop tools ready. Android setup: scripts/prepare-android.sh\n'
