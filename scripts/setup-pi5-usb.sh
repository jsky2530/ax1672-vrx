#!/usr/bin/env bash
# Headless SSH users also need device permissions; desktop uaccess alone is insufficient.
set -euo pipefail
if (( EUID != 0 )) || [[ $# != 1 ]]; then echo '사용법: sudo scripts/setup-pi5-usb.sh 사용자명' >&2; exit 1; fi
VRX_USER=$1
id "$VRX_USER" >/dev/null
if [[ $VRX_USER == root ]]; then echo '일반 사용자명을 지정하세요.' >&2; exit 1; fi
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
"$VRX_ROOT/scripts/setup-device.sh"
getent group ax1672 >/dev/null || groupadd --system ax1672
usermod -a -G ax1672 "$VRX_USER"
cat > /etc/udev/rules.d/70-ax1672-vrx.rules <<'RULE'
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="0e8d", ATTR{idProduct}=="7961", GROUP="ax1672", MODE="0660", TAG+="uaccess"
RULE
udevadm control --reload-rules
echo '로그아웃 후 다시 로그인하고 AX1672를 3초 이상 분리했다가 USB 3 포트에 연결하세요.'
