"""Compare soil thresholds offline on cached main-receiver histories.

Run python MSV4/research/watering/replay_water_left.py from the repo root.
Each record is continuous. No watering dates or moisture labels are inputs.
"""
from datetime import datetime, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "common"))
from msv4_watering_model import cloud_hour_rows

# Historical windows only. End before the incomplete local hour of Dec 24.
RUNS = [
    ("Begonia", 11, 15.13, "2026-10-13T00:00-07:00", "2026-11-20T11:00-08:00"),
    ("Alocasia", 10, 15.20, "2026-10-06T00:00-07:00", "2026-11-20T11:00-08:00"),
    ("Unsealed", 14, 23.7825, "2026-12-11T00:00-08:00", None),
    ("Hoya", 13, 15.11, "2026-12-16T00:00-08:00", None),
    ("Dugtrio-7cm", 10, 15.20, "2026-12-13T17:00-08:00", None),
    ("Dugtrio-5cm", 11, 15.13, "2026-12-13T17:00-08:00", None),
    ("Dugtrio-3cm", 12, 15.15, "2026-12-13T17:00-08:00", None),
]


def hour(stamp):
    return int(datetime.fromisoformat(stamp).timestamp() // 3600)


def main():
    lines = []
    for name, sensor, air, start, end in RUNS:
        a, b = hour(start), hour(end or "2026-12-24T00:00-08:00")
        rows = [r for r in cloud_hour_rows(sensor) if a <= r["hour"] < b]
        if not rows:
            raise ValueError(f"Missing {name} history in sensor {sensor} cache")
        for level in (10, 15, 20, 25):
            lines.append(f"{name} {len(rows)} {air} {level}")
            for row in rows:
                fields = [row[k] for k in ("hour", "n", "open", "y", "cd", "cm", "rsoil", "tip")]
                lines.append(" ".join(str(x if x is not None else -100000) for x in fields))

    compiler = os.environ.get("CXX") or shutil.which("g++") or "C:/msys64/ucrt64/bin/g++.exe"
    env = dict(os.environ, PATH=str(Path(compiler).parent) + os.pathsep + os.environ["PATH"])
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "replay.exe"
        subprocess.run([compiler, "-std=c++17", "-O2", HERE.parents[2] / "DisplayCenter/tests/water_left_replay.cpp", "-o", exe],
                       check=True, env=env)
        events = subprocess.run([exe], input="\n".join(lines), text=True, capture_output=True,
                                check=True, env=env).stdout
    print("First alert per cycle (UTC, days since detected watering or insertion)")
    for record in events.splitlines():
        name, level, *pairs = record.split()
        alerts = []
        for pair in pairs:
            at, elapsed = map(int, pair.split("/"))
            stamp = datetime.fromtimestamp(at * 3600, timezone.utc)
            alerts.append(f"{stamp:%m/%d %H}h ({elapsed / 24:.2f}d)")
        print(f"{name:12} {level}%  {', '.join(alerts) or '-'}")


if __name__ == "__main__":
    main()
