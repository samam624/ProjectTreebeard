"""The slope water-now rule as the displays run it: reference for receiver-snapshot slope.ts (2026-12-08).

    python MSV4/scripts/msv4_slope_rule.py --export-parity cloud/supabase/functions/receiver-snapshot/fixtures
    python MSV4/scripts/msv4_slope_rule.py --show 10      # hour-by-hour verdicts on a sensor's raw cache

The maintainer chose this rule for the DisplayCenter on 2026-12-08: it is signal-size agnostic (no
absolute level, no step size, no learned habit) and repeatable. Decisions that day: the bar shows the
slowdown as a percent, the threshold is 15-20 % ("30 is too much") -> 0.2, a backstop at 14 days, and
OVERDUE 48 h after WATER NOW.

Hour by hour, on the watering model's own record (msv4_watering_model.run(): air / hot / gap context,
watering detection, splices, and the spliced soil capacitance):
  - A cycle starts at every rise the model takes as a watering (confirmed or not: plant-safe, late) and
    at every new segment (a long absence: LEARNING until the next watering there).
  - rate(t) = (median soil C over the 24 h ending 48 h before t - median over the 24 h ending at t) / 2,
    per day, from in-soil hours only (at least 8 in each window).
  - The reference r0 is the first positive rate from 84 h after the watering (12 h settle + 72 h windows).
  - WATER NOW once rate / r0 <= LEVEL has held for HOLD_H consecutive hours, or BACKSTOP_H after the
    watering, whichever is first. OVERDUE from OVERDUE_AFTER_H after that.
  - Display percent while drying: the median ratio of the last 24 h mapped so ratio 1 -> 100 % and
    LEVEL -> 0 %, clamped to 0..100 and never rising within a cycle. 100 % until the reference exists.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msv4_watering_model as wm  # noqa: E402

SLOPE = {
    "LEVEL": 0.2,
    "REF_AT_H": 12 + 72,
    "HOLD_H": 12,
    "BACKSTOP_H": 14 * 24,
    "OVERDUE_AFTER_H": 48,
    "DISPLAY_MEDIAN_H": 24,
    "MIN_PER_WINDOW": 8,
}


def slope_hourly(m: dict, S: dict = SLOPE) -> dict:
    """Per hour: state ("learning" | "ok" | "water now" | "overdue"), display percent (ok only),
    ratio, and the index of the cycle's watering (None while learning)."""
    cs, ctx = m["cs"], m["ctx"]
    n = len(cs)
    waterings = {w.i for seg in m["segments"] for w in seg.waterings}
    seg_starts = {seg.start for seg in m["segments"]}
    bounds = sorted(waterings | seg_starts)

    def win(end):
        v = [cs[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= S["MIN_PER_WINDOW"] else None

    def rate(i):
        a, b = win(i), win(i - 48)
        return None if a is None or b is None else (b - a) / 2

    state = ["learning"] * n
    percent = [None] * n
    ratio = [None] * n
    cycle = [None] * n
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        if i0 not in waterings:
            continue  # a new segment with no watering yet: learning
        r0 = None
        run = 0
        fired = None
        shown = 100.0
        for i in range(i0, i1):
            cycle[i] = i0
            if fired is None and i - i0 >= S["REF_AT_H"]:
                r = rate(i)
                if r0 is None and r is not None and r > 0:
                    r0 = r
                if r0 is not None and r is not None:
                    ratio[i] = r / r0
                run = run + 1 if (ratio[i] is not None and ratio[i] <= S["LEVEL"]) else 0
                if run >= S["HOLD_H"]:
                    fired = i
            if fired is None and i - i0 >= S["BACKSTOP_H"]:
                fired = i
            if fired is not None:
                state[i] = "overdue" if i - fired >= S["OVERDUE_AFTER_H"] else "water now"
                continue
            state[i] = "ok"
            recent = [ratio[j] for j in range(max(i0, i - S["DISPLAY_MEDIAN_H"] + 1), i + 1) if ratio[j] is not None]
            if recent:
                p = (median(recent) - S["LEVEL"]) / (1 - S["LEVEL"]) * 100
                shown = min(shown, max(0.0, min(100.0, p)))
            percent[i] = shown
    return {"state": state, "percent": percent, "ratio": ratio, "cycle": cycle}


def export_parity(out_dir: Path) -> None:
    """slope-<name>.json for every water-balance-<name>.json fixture: the same rows through run() and
    slope_hourly(). slope.test.ts reads the rows from the water-balance fixture and compares."""
    for src in sorted(out_dir.glob("water-balance-*.json")):
        fx = json.loads(src.read_text(encoding="utf-8"))
        rows = fx["rows"]
        air = fx["autoCdAir"] if fx["cdAir"] is None else fx["cdAir"]
        m = wm.run(wm._hours_from_rows(rows, air))
        out = slope_hourly(m)
        r9 = lambda v: None if v is None else round(v, 9)
        fixture = {"name": fx["name"], "rowsFrom": src.name, "slope": SLOPE, "state": out["state"],
                   "percent": [r9(p) for p in out["percent"]], "ratio": [r9(r) for r in out["ratio"]]}
        path = out_dir / src.name.replace("water-balance-", "slope-")
        path.write_text(json.dumps(fixture, separators=(",", ":")), encoding="utf-8")
        fires = sum(1 for a, b in zip(out["state"], out["state"][1:]) if a == "ok" and b == "water now")
        print(f"  {path.name}: {len(out['state'])} hours, {fires} water-now transition(s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--export-parity", type=Path)
    ap.add_argument("--show", type=int, help="sensor id: print state changes on its raw cache")
    args = ap.parse_args()
    if args.export_parity:
        export_parity(args.export_parity)
    if args.show:
        hours = wm.load_hours(args.show, end=wm.SOIL_END.get(args.show))
        m = wm.run(hours)
        out = slope_hourly(m)
        prev = None
        for i, st in enumerate(out["state"]):
            if st != prev:
                p = out["percent"][i]
                print(f"{wm.local(hours[i]['t']):%m-%d %H:%M}  {st}" + (f"  {p:.0f} %" if p is not None else ""))
                prev = st


if __name__ == "__main__":
    main()
