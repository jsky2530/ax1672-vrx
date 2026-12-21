#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
if [[ ! -x build/app/ax1672_rx ]]; then scripts/build.sh; fi
exec .venv/bin/python server.py "$@"
