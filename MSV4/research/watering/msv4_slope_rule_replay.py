"""Replay a slope-based WATER NOW rule against the live water-balance model (2026-12-08).

    python MSV4/research/watering/msv4_slope_rule_replay.py [--step-h 13] [--levels 0.3,0.2]

The slope rule, hour by hour and causally, on the model's own spliced soil capacitance (run()["cs"]):
  - every watering the model detects (confirmed or not, merged pours included) starts a cycle;
  - rate(t) = (median of the 24 h ending 48 h before t - median of the 24 h ending at t) / 2, per day,
    from IN-SOIL hours only (at least 8 in each window);
  - the cycle's reference r0 is the first rate, 84 h after the watering (12 h settle + 72 h of windows);
  - WATER NOW once rate / r0 <= LEVEL has held for HOLD_H consecutive hours, until the next watering.
No teaching, no absolute level, no interval: the soil's own slowdown is the whole signal.

Scored on the real records and on disturbed copies of them (the model's sweep cases, plus pulls with
an additive reseat offset and reinsertions at another depth, modelled as a gain change on the soil
capacitance). The reference for each disturbed case is the same method's first alert in the same
cycle on the undisturbed record: how far a disturbance moves the alert, not whether it is right.
The splice decisions in run()["cs"] are taken about 3 h after each event, so the replay is causal
to within those hours.

Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Slope rule replay" (2026-12-08).
"""
from __future__ import annotations

import argparse
import copy
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as wm  # noqa: E402

HOLD_H = 12
VERBOSE = "-v" in sys.argv
# Default: every rise the model takes as a watering restarts the slope clock (plant-safe: late).
# --confirmed-only restarts only on confirmed waterings. Tested 2026-12-08: far worse (s10 knocks 55
# cycles >12 h early, worst -195 h; s11 30, worst -120 h), because a skipped rise leaves an alert running.
CONFIRMED_ONLY = "--confirmed-only" in sys.argv
REF_AT_H = 12 + 72
MIN_PER_WINDOW = 8
UTC = timezone.utc


def slope_states(m: dict, level: float) -> list[str]:
    cs, ctx = m["cs"], m["ctx"]
    n = len(cs)
    starts = sorted({w.i for seg in m["segments"] for w in seg.waterings if w.confirmed or not CONFIRMED_ONLY})

    def win(end):
        v = [cs[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= MIN_PER_WINDOW else None

    def rate(i):
        a, b = win(i), win(i - 48)
        return None if a is None or b is None else (b - a) / 2

    state = ["-"] * n
    for k, i0 in enumerate(starts):
        i1 = starts[k + 1] if k + 1 < len(starts) else n
        ir = i0 + REF_AT_H
        if ir >= i1:
            continue
        r0 = rate(ir)
        if r0 is None or r0 <= 0:
            continue
        run = 0
        for i in range(ir, i1):
            r = rate(i)
            run = run + 1 if (r is not None and r / r0 <= level) else 0
            if run >= HOLD_H:
                for j in range(i, i1):
                    state[j] = "water now"
                break
    return state


def first_alerts(m: dict, states: list[str], waterings: list[datetime], end: datetime) -> list[datetime | None]:
    """First alert hour in each real (weighed) cycle, from 6 h after its watering: until the model has
    measured the step (STEP_POST_H), the previous cycle's alert is still showing."""
    hours = m["hours"]
    bounds = [w.astimezone(UTC) for w in waterings] + [end.astimezone(UTC)]
    out = []
    for a, b in zip(bounds, bounds[1:]):
        hit = next((hours[i]["t"] for i in range(len(hours)) if a + timedelta(hours=6) <= hours[i]["t"] < b
                    and states[i] in ("water now", "overdue")), None)
        out.append(hit)
    return out


def pull_cases(sensor: int, base: list[dict], step_h: int) -> list[tuple[str, list[dict]]]:
    """Pull out for 3/12/30 h and push back with a reseat offset; or reinsert at another depth
    (soil capacitance and stored number scaled from that hour on)."""
    cases = []
    first = {10: datetime(2026, 10, 20, 8, tzinfo=UTC), 11: datetime(2026, 10, 29, 8, tzinfo=UTC)}[sensor]
    stop = datetime(2026, 11, 19, tzinfo=UTC)
    t = first
    while t < stop:
        for hours_out, dy, dcs in ((3, +900, +1.0), (12, -900, -1.0), (30, +600, +0.6)):
            cases.append((f"s{sensor} pull {wm.local(t):%m-%d %H} {hours_out} h {dcs:+.1f} pF",
                          wm.inject(base, t, "pull", hours_out, delta_y=dy, delta_cs=dcs)))
        for gain in (0.7, 1.4):
            rec = copy.deepcopy(base)
            i0 = next(i for i, h in enumerate(rec) if h["t"] >= t)
            for j in range(i0, min(i0 + 3, len(rec))):
                rec[j].update({"open": 0.0, "y": 0.0, "cm": 2.6, "rsoil": 85000.0, "cs": None})
            for h in rec[i0 + 3:]:
                if h["cs"] is not None:
                    h["cs"] *= gain
                if h["y"]:
                    h["y"] *= gain ** 0.5
            cases.append((f"s{sensor} reinsert {wm.local(t):%m-%d %H} gain x{gain}", rec))
        t += timedelta(hours=step_h * 3)
    return cases


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--step-h", type=int, default=13)
    ap.add_argument("--levels", default="0.3,0.2")
    ap.add_argument("--confirmed-only", action="store_true", help="only confirmed waterings restart the slope clock")
    ap.add_argument("-v", action="store_true", help="print every case that moved an alert more than 12 h earlier")
    args = ap.parse_args()
    levels = [float(x) for x in args.levels.split(",")]
    sweep = wm.sweep_cases(args.step_h)

    for sensor in (10, 11):
        weighings, waterings = wm.pot_truth(sensor)
        end = wm.SOIL_END[sensor]
        base = wm.load_hours(sensor, end=end)
        cases = [(name, rec) for name, s, rec in sweep if s == sensor]
        cases += pull_cases(sensor, base, args.step_h)
        methods = ["balance (live)"] + [f"slope <= {lv}" for lv in levels]

        def alerts_for(rec):
            m = wm.run(rec, end.astimezone(UTC))
            per = {"balance (live)": first_alerts(m, m["state"], waterings, end)}
            for lv in levels:
                per[f"slope <= {lv}"] = first_alerts(m, slope_states(m, lv), waterings, end)
            return per

        ref = alerts_for(base)
        print(f"\n=== sensor {sensor}: real record, first alert per weighed cycle (day after watering, pot g)")
        for meth in methods:
            cells = []
            for w0, hit in zip(waterings, ref[meth]):
                if hit is None:
                    cells.append(f"{w0:%m-%d}: none")
                else:
                    g = wm.weight_at(weighings, hit, waterings)
                    cells.append(f"{w0:%m-%d}: d{(hit - w0.astimezone(UTC)).total_seconds() / 86400:.1f}"
                                 + (f" {g:.0f} g" if g else ""))
            print(f"  {meth:16s} " + " | ".join(cells))

        print(f"--- sensor {sensor}: {len(cases)} disturbed records; alert moved vs the same method undisturbed")
        groups = {"knock": "knock", "watering-like": "watering-like", "pull": "pull", "reinsert": "reinsert", "stress": "stress"}
        tallies = {meth: {g: {"n": 0, "earlier12": 0, "worst_early": 0.0, "lost": 0, "new": 0, "later12": 0}
                          for g in groups} for meth in methods}
        for name, rec in cases:
            g = next((v for k, v in groups.items() if k in name), None)
            if g is None:
                continue
            got = alerts_for(rec)
            for meth in methods:
                t = tallies[meth][g]
                for a, b in zip(ref[meth], got[meth]):
                    if a is None and b is None:
                        continue
                    t["n"] += 1
                    if a is not None and b is None:
                        t["lost"] += 1
                    elif a is None and b is not None:
                        t["new"] += 1
                    else:
                        d = (b - a).total_seconds() / 3600
                        if d < -12 and VERBOSE:
                            print(f"      {meth}: {name}: {d:+.0f} h ({a:%m-%d %H} -> {b:%m-%d %H} UTC)")
                        t["earlier12"] += d < -12
                        t["later12"] += d > 12
                        t["worst_early"] = min(t["worst_early"], d)
        for meth in methods:
            print(f"  {meth}")
            for g, t in tallies[meth].items():
                if t["n"]:
                    print(f"    {g:14s} cycles {t['n']:4d} | >12 h earlier {t['earlier12']:3d} (worst {t['worst_early']:+.0f} h) "
                          f"| alert where none before {t['new']:3d} | >12 h later {t['later12']:3d} | alert lost {t['lost']:3d}")


if __name__ == "__main__":
    main()
