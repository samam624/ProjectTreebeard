#!/bin/bash
# usage: verify.sh BOARD SENSOR ADDRESS   DIS build string, then two advancing wakes
cd "$(dirname "$0")/../../.."
PY=MSV3/.arduino-build/python-portable/runtime/python.exe; L=data/sensor_logs/msv4_prod10_v4_rollout_2026-12-24; F=$L/verify_b$1.txt
( $PY MSV4/scripts/msv4_adv_scan.py --sensor $2 --require-progress --seconds 1330 > $L/progress_b$1.txt 2>&1; echo "progress exit $?" >> $L/progress_b$1.txt ) &
$PY MSV4/scripts/msv4_adv_scan.py --read-build $3 --seconds 1330 > $F 2>&1; r=$?; echo "read-build exit $r" >> $F
wait; cat $F $L/progress_b$1.txt | cut -c1-330
grep -q "MSV4-BUILD:prod10-v4-b$1-2026-12-24" $F && grep -q 262204 $F && grep -q "progress exit 0" $L/progress_b$1.txt && echo "BOARD $1 VERIFIED" || { echo "BOARD $1 NOT VERIFIED"; exit 1; }
