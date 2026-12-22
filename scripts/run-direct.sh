#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
if [[ ${1:-} == --help ]]; then
  exec python3 scripts/direct-kms-session.py --help
fi
if ! sudo -n true 2>/dev/null; then
  # Mouse-only desktop: make password entry possible before switching VTs.
  if command -v squeekboard >/dev/null; then
    if ! pgrep -x squeekboard >/dev/null; then squeekboard >/dev/null 2>&1 & fi
    for attempt in 1 2 3; do
      if gdbus call --session --dest sm.puri.OSK0 --object-path /sm/puri/OSK0 --method sm.puri.OSK0.SetVisible true >/dev/null 2>&1; then break; fi
      sleep .3
    done
  fi
  echo 'Enter your Raspberry Pi password. Only console switching needs administrator access.'
fi
exec sudo /usr/bin/python3 "$VRX_ROOT/scripts/direct-kms-session.py" "$@"
