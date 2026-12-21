#!/usr/bin/env bash
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
if [[ $(uname -m) != aarch64 ]]; then
  echo '64비트 Raspberry Pi OS(aarch64)에서 실행하세요.' >&2; exit 1
fi
if (( EUID == 0 )); then echo '일반 사용자로 실행하세요. 필요한 설치 단계에서만 sudo를 사용합니다.' >&2; exit 1; fi
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git pkg-config libusb-1.0-0-dev libjpeg-dev python3-venv python3-pil python3-qrcode ffmpeg libcap2-bin
git -C "$VRX_ROOT" submodule update --init references/BirriaSDR references/fpvDROID
python3 -m venv --system-site-packages "$VRX_ROOT/.venv"
"$VRX_ROOT/scripts/build-linux.sh"
sudo /usr/sbin/setcap cap_sys_nice=ep "$VRX_ROOT/build/app/ax1672_rx"
mkdir -p "$VRX_ROOT/artifacts" "$VRX_ROOT/logs" "$VRX_ROOT/recordings"
echo '빌드 완료. USB 설정: sudo scripts/setup-pi5-usb.sh "$(id -un)"'
echo '실행: scripts/run-pi5.sh (출력된 접속 링크 사용)'
