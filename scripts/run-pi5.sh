#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
[[ -x build/app/ax1672_rx ]] || scripts/build-linux.sh
[[ -x .venv/bin/python ]] || { echo '먼저 scripts/setup-pi5.sh를 실행하세요.' >&2; exit 1; }
export IMAGEIO_FFMPEG_EXE=${IMAGEIO_FFMPEG_EXE:-$(command -v ffmpeg)}
export VRX_USB_RT=${VRX_USB_RT:-1}
exec .venv/bin/python server.py "$@"
