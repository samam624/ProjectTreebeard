#!/bin/bash
# usage: flash_one.sh BOARD ADDRESS [read-before]
cd "$(dirname "$0")/../../.."
PY=MSV3/.arduino-build/python-portable/runtime/python.exe
L=data/sensor_logs/msv4_prod10_v4_rollout_2026-12-24
Z=MSV4/.arduino-build/msv4-out/MSV4_Moisture_BLE_Sleep-v262204-prod10-v4-b$1-2026-12-24-signed-ota.zip
F=$L/board$1.txt
say(){ echo "[$(date +%H:%M:%S)] $*" | tee -a $F; }
if [ "$3" = "read-before" ]; then
  say "read build before the update"; $PY MSV4/scripts/msv4_adv_scan.py --read-build $2 --seconds 1300 2>&1 | tee -a $F
fi
say "update"; $PY MSV4/scripts/msv4_ble_ota.py $Z --board $1 --no-high-mtu > $L/ota_b$1.raw 2>&1; rc=$?
tr '\r' '\n' < $L/ota_b$1.raw | grep -v "^ *$" | awk '!/%/ || /100/' | tail -40 | tee -a $F; say "updater exit $rc"
[ $rc -ne 0 ] && exit $rc
say "read build after"; $PY MSV4/scripts/msv4_adv_scan.py --read-build $2 --seconds 1300 2>&1 | tee -a $F; rb=${PIPESTATUS[0]}; say "read-build exit $rb"
exit $rb
