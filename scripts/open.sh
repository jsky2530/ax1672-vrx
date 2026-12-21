#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$VRX_ROOT"
if ! curl -s --max-time 1 http://127.0.0.1:8167/ -o /dev/null; then
  nohup scripts/run.sh > logs/server.log 2>&1 < /dev/null &
  for i in $(seq 1 40); do
    if curl -s --max-time 1 http://127.0.0.1:8167/ -o /dev/null; then break; fi
    sleep .25
  done
fi
xdg-open "$(cat artifacts/open-url.txt)"
