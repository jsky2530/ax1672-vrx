#!/usr/bin/env bash
set -euo pipefail
if (( EUID != 0 )); then exec sudo bash "$0" "$@"; fi
RULE=/etc/udev/rules.d/70-ax1672-vrx.rules
CONF=/etc/modprobe.d/ax1672-vrx.conf
if [[ ${1:-} == --restore ]]; then
  rm -f "$RULE" "$CONF"
  udevadm control --reload-rules
  modprobe mt7921u
  echo 'Wi-Fi 모드 복구 설정 완료. AX1672를 뺐다가 다시 꽂으세요.'
  exit 0
fi
# Refuse to detach a dongle that currently carries network traffic.
for iface in /sys/class/net/*; do
  driver=$(basename "$(readlink -f "$iface/device/driver" 2>/dev/null)" 2>/dev/null || true)
  if [[ $driver == mt7921u ]]; then
    name=${iface##*/}
    if ip -o addr show dev "$name" scope global | grep -q 'inet'; then
      echo "중단: $name 에 IP 주소가 있습니다. AX1672의 네트워크 연결을 먼저 해제하세요." >&2
      exit 1
    fi
  fi
done
cat > "$RULE" <<'RULE'
# AX1672 VRX: local active desktop user can access only this USB model.
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="0e8d", ATTR{idProduct}=="7961", MODE="0660", TAG+="uaccess"
RULE
cat > "$CONF" <<'CONF'
# AX1672 VRX: prevent vendor firmware loading before the SDR opens the adapter.
# Applies to mt7921u USB Wi-Fi adapters; does not affect PCIe/internal Wi-Fi.
# Undo: scripts/setup-device.sh --restore
blacklist mt7921u
CONF
chmod 644 "$RULE" "$CONF"
udevadm control --reload-rules
modprobe -r mt7921u
udevadm trigger --subsystem-match=usb --attr-match=idVendor=0e8d --attr-match=idProduct=7961
echo '설정 완료. AX1672를 뽑고 3초 기다린 뒤 다시 꽂으세요. 재부팅은 필요 없습니다.'
