#!/bin/bash
# usage: flash_sealed.sh BOARD...   one at a time, stop at the first board that does not boot
cd "$(dirname "$0")/../../.."
PY=MSV3/.arduino-build/python-portable/runtime/python.exe
L=data/sensor_logs/msv4_prod10_v4_rollout_2026-12-24
say(){ echo "[$(date +%H:%M:%S)] $*" | tee -a $F; }
show(){ tr '\r' '\n' < $1 | grep -v "^ *$" | awk '!/%/ || /100/' | tail -40 | tee -a $F; }
for b in "$@"; do
  F=$L/board$b.txt; Z=MSV4/.arduino-build/msv4-out/MSV4_Moisture_BLE_Sleep-v262204-prod10-v4-b$b-2026-12-24-signed-ota.zip
  say "board $b: update"
  $PY MSV4/scripts/msv4_ble_ota.py $Z --board $b --no-high-mtu > $L/ota_b$b.raw 2>&1; rc=$?; show $L/ota_b$b.raw; say "board $b updater exit $rc"
  if [ $rc -eq 3 ]; then   # sent, never activated: the documented fix is the same package again
    say "board $b: still in its bootloader, sending the same package again"
    $PY MSV4/scripts/msv4_ble_ota.py $Z --board $b --no-high-mtu --skip-jump > $L/ota_b${b}_resend.raw 2>&1; rc=$?; show $L/ota_b${b}_resend.raw; say "board $b resend exit $rc"
  fi
  [ $rc -ne 0 ] && { say "STOPPED at board $b, nothing after it was touched"; exit $rc; }
done
say "all booted: $*"
