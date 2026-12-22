#!/usr/bin/env bash
# Temporary CPU governor change only: no clock/voltage/boot configuration edits.
set -euo pipefail
VRX_ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $EUID == 0 ]] || { echo "Run with sudo: $0 [--restore]" >&2; exit 1; }
VRX_STATE=/run/ax1672-native-performance
if [[ ${1:-} == --restore ]]; then
  for saved in "$VRX_STATE"/policy*; do
    [[ -f $saved ]] || continue
    policy=${saved##*/}
    read -r governor < "$saved"
    printf '%s\n' "$governor" > "/sys/devices/system/cpu/cpufreq/$policy/scaling_governor"
    rm -- "$saved"
  done
  echo 'Original CPU governor restored. Viewer scheduling capability retained.'
  exit 0
fi
[[ $# == 0 ]] || { echo 'Only --restore is accepted.' >&2; exit 2; }
[[ -x "$VRX_ROOT/build/app/ax1672_viewer" ]] || { echo 'Build the native viewer first.' >&2; exit 1; }
/usr/sbin/setcap cap_sys_nice=ep "$VRX_ROOT/build/app/ax1672_viewer"
install -d -m 700 "$VRX_STATE"
for policy in /sys/devices/system/cpu/cpufreq/policy*; do
  [[ -f $policy/scaling_governor ]] || continue
  grep -qw performance "$policy/scaling_available_governors" || continue
  saved="$VRX_STATE/${policy##*/}"
  [[ -f $saved ]] || cat "$policy/scaling_governor" > "$saved"
  echo performance > "$policy/scaling_governor"
done
echo 'Performance governor enabled until reboot/restore. No overclock or voltage change.'
