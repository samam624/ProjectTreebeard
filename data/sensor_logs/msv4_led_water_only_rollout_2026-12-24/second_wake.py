"""Confirm each updated board slept and woke again, from the main receiver's stored history.

    python data/sensor_logs/msv4_led_water_only_rollout_2026-12-24/second_wake.py 5 4 2 3 1

An update restarts the wake count at 1. A board passes when its newest count is 2 or more and every
count since that restart follows the one before it (a missed packet leaves a gap, never a drop).
Read only. Run it with the full Python on PATH; it calls cloud/scripts/fetch_supabase_history.py.
"""
import csv
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def check(board: int) -> tuple[bool, str]:
    out = Path(tempfile.mkdtemp()) / f"b{board}.csv"
    subprocess.run([sys.executable, str(ROOT / "cloud/scripts/fetch_supabase_history.py"), "--receiver", "MSV2088A3104A7AC",
                    "--sensor", str(board + 9), "--raw", "--since-hours", "3", "--csv", str(out)],
                   check=True, stdout=subprocess.DEVNULL)
    rows = [(r["timestamp_iso"][11:19], int(float(r["wake"])), r["raw_battery_mv"], r["rssi"])
            for r in csv.DictReader(out.open(encoding="utf-8"))]
    start = max((i for i in range(1, len(rows)) if rows[i][1] <= rows[i - 1][1]), default=None)
    if start is None:
        return False, f"board {board}: no restart in the last 3 h, newest count {rows[-1][1] if rows else None}"
    since = rows[start:]
    ok = len(since) >= 2 and since[-1][1] >= 2
    return ok, f"board {board}: {'OK  ' if ok else 'WAIT'} since the last restart (UTC, count, mV, dBm) {since}"


if __name__ == "__main__":
    with ThreadPoolExecutor(1) as pool:
        results = list(pool.map(check, map(int, sys.argv[1:])))
    print("\n".join(text for _, text in results))
    sys.exit(0 if all(ok for ok, _ in results) else 1)
