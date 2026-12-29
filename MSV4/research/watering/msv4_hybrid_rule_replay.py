"""When would a moisture line, a days count and the two combined have asked for water? Offline, recorded pots.

    python MSV4/research/watering/msv4_hybrid_rule_replay.py

Rule and results: DisplayCenter/docs/PUMP_WATERING_RULE.md. Water left comes from the receiver's own code
(water_left_replay.cpp --hours). Days count from the waterings that code finds, or from the first soil hour.
A cycle ends at the next real watering, so a rule that had not fired by then is shown as "-" with the days it had.
"""
from bisect import bisect_left
from datetime import datetime, timedelta, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "common")]
import msv4_watering_model as wm
from replay_water_left import RUNS, hour

ROOT = HERE.parents[2]
PST = timezone(timedelta(hours=-8))
CUTOFF = 30                 # above this the soil is "clearly wet": days alone may not water (maintainer, 2026-12-28)
KEYS = ("hour", "n", "open", "y", "cd", "cm", "rsoil", "tip")
# pot: (moisture line %, days). 10 % is the cards' starting line, 14 days the maintainer's choice for the pump.
SETTINGS = {
    "Begonia": [(10, 14)],
    "Alocasia": [(10, 14), (40, 14), (10, 10)],
    "Unsealed": [(10, 14)],
    "Hoya": [(10, 14)],
    "Dugtrio-7cm": [(10, 14)],
    "Dugtrio-3cm": [(10, 14)],
}


# replay_water_left.py starts this window at midnight, in the old dry pothos pot. The probe reached the Begonia's wet soil at 18:00.
STARTS = {"Unsealed": "2026-12-11T18:00-08:00"}


def combined(left, days, line, limit, cutoff=CUTOFF):
    """The rule itself: "water", "check" or "wait". `left` is water left in %, None without an estimate."""
    if left is not None and left <= line:
        return "water"
    if days < limit:
        return "wait"
    return "water" if left is not None and left <= max(cutoff, line) else "check"


def self_test():
    cases = [((8, 2, 10, 14), "water"), ((25, 13, 10, 14), "wait"), ((25, 14, 10, 14), "water"),
             ((30, 14, 10, 14), "water"), ((31, 14, 10, 14), "check"), ((90, 3, 10, 14), "wait"),
             ((None, 15, 10, 14), "check"), ((None, 3, 10, 14), "wait"), ((38, 14, 40, 14), "water")]
    for args, want in cases:
        assert combined(*args) == want, (args, want, combined(*args))


def build(folder):
    compiler = os.environ.get("CXX") or shutil.which("g++") or "C:/msys64/ucrt64/bin/g++.exe"
    env = dict(os.environ, PATH=str(Path(compiler).parent) + os.pathsep + os.environ["PATH"])
    exe = Path(folder) / "replay.exe"
    subprocess.run([compiler, "-std=c++17", "-O2", ROOT / "DisplayCenter/tests/water_left_replay.cpp", "-o", exe],
                   check=True, env=env)
    return exe, env


def cycles(exe, env, name, sensor, air, start, end):
    """[(first hour, end hour or None, [(hour, water left or None)])], one entry per watering or insertion."""
    a, b = hour(start), hour(end) if end else 1 << 31
    rows = [r for r in wm.cloud_hour_rows(sensor) if a <= r["hour"] < b]
    text = f"{name} {len(rows)} {air} 10\n" + "\n".join(
        " ".join(str(r[k] if r[k] is not None else -100000) for k in KEYS) for r in rows)
    lines = subprocess.run([exe, "--hours"], input=text, text=True, capture_output=True, check=True, env=env).stdout
    out = []
    for p in (line.split() for line in lines.splitlines()[1:]):
        if len(p) != 5 or int(p[1]) < 0:
            continue                                   # in air, or no soil hour yet
        t, first, wet, left = int(p[0]), int(p[1]), int(p[2]), float(p[4])
        begin = wet if wet >= 0 else first
        if not out or out[-1][0] != begin:
            if out:
                out[-1][1] = t
            out.append([begin, None, []])
        out[-1][2].append((t, left if left == left else None))
    return out


def grams_at(pot, t, begin, end):
    """Weight at hour t, straight line between the weighings of this cycle. None outside them."""
    weighings, waterings = pot
    hours = [w.timestamp() / 3600 for w in waterings]
    # The code knows the hour of a watering, the log the minute: the pot is weighed just before and just after.
    exact = lambda h: min((w for w in hours if abs(w - h) <= 3), key=lambda w: abs(w - h), default=h)
    first, last = exact(begin), exact(end) if end else 1 << 31
    inside = sorted((w["time"].timestamp() / 3600, w["grams"]) for w in weighings
                    if first <= w["time"].timestamp() / 3600 <= last)
    i = bisect_left(inside, (t, 0))
    if not 0 < i < len(inside):
        return None
    (t0, g0), (t1, g1) = inside[i - 1], inside[i]
    return g0 + (g1 - g0) * (t - t0) / (t1 - t0)


def main():
    self_test()
    stamp = lambda h: datetime.fromtimestamp(h * 3600, PST).strftime("%m-%d")
    with tempfile.TemporaryDirectory() as folder:
        exe, env = build(folder)
        for name, sensor, air, start, end in RUNS:
            if name not in SETTINGS:
                continue
            pot = wm.pot_truth(sensor) if name in ("Begonia", "Alocasia") else ([], [])
            found = cycles(exe, env, name, sensor, air, STARTS.get(name, start), end)
            for line, limit in SETTINGS[name]:
                print(f"\n{name}: moisture line {line} %, {limit} days, clearly wet above {CUTOFF} %")
                for begin, stop, hours in found:
                    if hours[-1][0] - begin < 48:
                        continue
                    fired = {}
                    for t, left in hours:
                        days = (t - begin) / 24
                        settled = t - begin >= 6       # the receiver gives no verdict while the pot drains
                        if settled and left is not None and left <= line:
                            fired.setdefault("moisture", (t, left))
                        if days >= limit:
                            fired.setdefault("days", (t, left))
                        verdict = combined(left if settled else None, days, line, limit)
                        if verdict != "wait":
                            fired.setdefault(verdict, (t, left))
                    text = []
                    for key, label in (("moisture", "moisture"), ("days", "days"), ("water", "both: water"),
                                       ("check", "both: check")):
                        if key not in fired:
                            text.append(f"{label} -")
                            continue
                        t, left = fired[key]
                        g = grams_at(pot, t, begin, stop)
                        text.append(f"{label} d{(t - begin) / 24:.1f} "
                                    f"({'?' if left is None else f'{left:.0f} %'}{f', {g:.0f} g' if g else ''})")
                    last = next((x for _, x in reversed(hours) if x is not None), None)
                    ended = f"watered d{(stop - begin) / 24:.1f}" if stop else f"record ends d{(hours[-1][0] - begin) / 24:.1f}"
                    print(f"  {stamp(begin)}: {' | '.join(text)} | {ended} at {last:.0f} %")


if __name__ == "__main__":
    main()
