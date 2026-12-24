#!/bin/bash
# usage: ota.sh BOARD VERSION TAG   one board: update, resend once if it was never activated, then prove it
# (DIS build string + two advancing wakes). Exit 0 only when proven.
cd "$(dirname "$0")/../../.."
PY=MSV3/.arduino-build/python-portable/runtime/python.exe; export PYTHONIOENCODING=utf-8
L=data/sensor_logs/msv4_prod10_v4_rollout_2026-12-24; b=$1; v=$2; tag=$3
Z=MSV4/.arduino-build/msv4-out/MSV4_Moisture_BLE_Sleep-v$v-$tag-signed-ota.zip; F=$L/b${b}_v$v.txt
case $b in 1) s=10; a=F9:18:9B:CA:10:B2;; 2) s=11; a=CB:23:3B:C2:65:28;; 3) s=12; a=E7:5F:AD:54:56:67;;
  4) s=13; a=C1:63:B3:84:D7:D2;; 5) s=14; a=C8:48:67:8B:9F:A3;; *) echo "no board $b"; exit 9;; esac
say(){ echo "[$(date +%H:%M:%S)] $*" | tee -a $F; }
send(){ $PY MSV4/scripts/msv4_ble_ota.py $Z --board $b --no-high-mtu "${@:2}" > $L/ota_b${b}_v$v$1.raw 2>&1; rc=$?
  tr '\r' '\n' < $L/ota_b${b}_v$v$1.raw | grep -v "^ *$" | awk '!/%/ || /100/' | tail -40 | tee -a $F; say "updater exit $rc"; }
say "board $b: $tag ($v)"; send ""
[ $rc -eq 3 ] && { say "still in its bootloader, sending the same package again"; send _resend --skip-jump; }
[ $rc -ne 0 ] && { say "BOARD $b NOT UPDATED OR NOT CONFIRMED"; exit $rc; }
$PY MSV4/scripts/msv4_adv_scan.py --sensor $s --require-progress --stop-on-progress --seconds 1330 > $L/progress_b${b}_v$v.txt 2>&1 & w=$!
$PY MSV4/scripts/msv4_adv_scan.py --read-build $a --seconds 1330 > $L/verify_b${b}_v$v.txt 2>&1; r=$?
wait $w; p=$?
cut -c1-330 $L/verify_b${b}_v$v.txt $L/progress_b${b}_v$v.txt | tee -a $F
if [ $r -eq 0 ] && [ $p -eq 0 ] && grep -q "MSV4-BUILD:$tag" $L/verify_b${b}_v$v.txt && grep -q "software revision: $v" $L/verify_b${b}_v$v.txt
then say "BOARD $b VERIFIED"; else say "BOARD $b NOT VERIFIED (read $r, progress $p)"; exit 5; fi
