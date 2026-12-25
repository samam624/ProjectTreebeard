#!/bin/bash
# usage: ota_fast.sh BOARD VERSION TAG   update one board and read its build string on its first wake.
# It does NOT wait for the second wake: second_wake.py confirms that for every board afterwards from
# the receiver's history, so the radio is free for the next board. Exit 0 = right build is running.
cd "$(dirname "$0")/../../.."
PY=MSV3/.arduino-build/python-portable/runtime/python.exe; export PYTHONIOENCODING=utf-8
L=data/sensor_logs/msv4_led_water_only_rollout_2026-12-24; b=$1; v=$2; tag=$3
Z=MSV4/.arduino-build/msv4-out/MSV4_Moisture_BLE_Sleep-v$v-$tag-signed-ota.zip; F=$L/b${b}_v$v.txt
case $b in 1) a=F9:18:9B:CA:10:B2;; 2) a=CB:23:3B:C2:65:28;; 3) a=E7:5F:AD:54:56:67;;
  4) a=C1:63:B3:84:D7:D2;; 5) a=C8:48:67:8B:9F:A3;; *) echo "no board $b"; exit 9;; esac
say(){ echo "[$(date +%H:%M:%S)] $*" | tee -a $F; }
send(){ $PY MSV4/scripts/msv4_ble_ota.py $Z --board $b --no-high-mtu "${@:2}" > $L/ota_b${b}_v$v$1.raw 2>&1; rc=$?
  tr '\r' '\n' < $L/ota_b${b}_v$v$1.raw | grep -v "^ *$" | awk '!/%/ || /100/' | tail -40 >> $F; say "updater exit $rc"; }
say "board $b: $tag ($v)"; send ""
[ $rc -eq 3 ] && { say "still in its bootloader, sending the same package again"; send _resend --skip-jump; }
[ $rc -ne 0 ] && { say "BOARD $b NOT UPDATED OR NOT CONFIRMED"; exit $rc; }
$PY MSV4/scripts/msv4_adv_scan.py --read-build $a --seconds 1330 > $L/verify_b${b}_v$v.txt 2>&1; r=$?
head -9 $L/verify_b${b}_v$v.txt | cut -c1-220 | tee -a $F
if [ $r -eq 0 ] && grep -q "MSV4-BUILD:$tag" $L/verify_b${b}_v$v.txt && grep -q "software revision: $v" $L/verify_b${b}_v$v.txt
then say "BOARD $b RUNS $v (second wake still to confirm)"; else say "BOARD $b BUILD NOT CONFIRMED (read $r)"; exit 5; fi
