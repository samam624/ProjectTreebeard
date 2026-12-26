"""Dugtrio pot: how fast each probe's signal moves per gram of water the scale says left (2026-12-17)

    python MSV4/research/moisture/msv4_dugtrio_rate_vs_scale.py

Reads the weighings from MSV3/fleet.json (msv4_boards.slope_depth_test.pot_weights.weighings) and the cached
receiver history for sensors 10, 11, 12 (refresh the caches first). For each pair of weighings it prints the change
in each signal per 100 g lost, and the change in calendar-day medians, which are not affected by the temperature
coefficient.

Only weighings with all three probes in are used. Board 2 came out on 12-25, and a weighing without it ("boards_in" in
fleet.json) is lighter by the probe and the soil on it, not by water.

Signals, all natural log, higher = drier:
  R raw    ln Rsoil
  R 2%/C   ln Rsoil + 0.02 (tip - 20)        the correction in the moisture number in use
  R 0.75   ln Rsoil + 0.0075 (tip - 20)      the season-wide R tempco (-0.71 to -0.78 %/C, 12-15)
  R/C      ln(Rsoil / C) + 0.033 (tip - 20)  the water-left curve's input (msv4_slope_rule)

Point values are the median of the 3 h ending at each weighing. The first weighing (18:39) is moved to 21:00 so all
three probes have settled after insertion, with the scale interpolated at the first interval's rate.
"""
import json
import math
import sys
from datetime import datetime, timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as wm  # noqa: E402

PST = datetime.now().astimezone().tzinfo
SETTLED = datetime(2026, 12, 13, 21, 0, tzinfo=PST)
SIGNALS = {
    "R raw": lambda r, c, t: math.log(r),
    "R 2%/C": lambda r, c, t: math.log(r) + 0.02 * (t - 20),
    "R 0.75": lambda r, c, t: math.log(r) + 0.0075 * (t - 20),
    "R/C": lambda r, c, t: math.log(r / c) + 0.033 * (t - 20) if c else None,
}


def weighings():
    fleet = json.loads((wm.ROOT / "MSV3" / "fleet.json").read_text(encoding="utf-8"))
    pw = fleet["msv4_boards"]["slope_depth_test"]["pot_weights"]
    ws = [(datetime.fromisoformat(w["at"]), w["grams"]) for w in pw["weighings"] if "boards_in" not in w]
    (t0, g0), (t1, g1) = ws[0], ws[1]
    rate = (g0 - g1) / ((t1 - t0).total_seconds() / 3600)
    ws[0] = (SETTLED, g0 - rate * (SETTLED - t0).total_seconds() / 3600)
    return ws, pw["with_dry_soil_g"] + pw["with_all_three_probes_g"] - pw["with_moist_soil_g"]


def value(hours, fn, when, window_h=3):
    v = [fn(h["rsoil"], h["cs"], h["tip"]) for h in hours
         if when - timedelta(hours=window_h) < h["t"] <= when and h["rsoil"] and h["tip"]]
    v = [x for x in v if x is not None]
    return median(v) if v else None


def day_median(hours, fn, day):
    v = [fn(h["rsoil"], h["cs"], h["tip"]) for h in hours
         if h["t"].astimezone(PST).date() == day and h["rsoil"] and h["tip"]]
    v = [x for x in v if x is not None]
    return median(v) if v else None


def main():
    ws, base = weighings()
    added = ws[0][1] - base
    print(f"scale: base (dry-soil pot + probes) {base:.0f} g; water at 21:00 12-13 {added:.0f} g")
    for (ta, ga), (tb, gb) in zip(ws, ws[1:]):
        hrs = (tb - ta).total_seconds() / 3600
        print(f"  {ta:%m-%d %H:%M} -> {tb:%m-%d %H:%M}: {ga - gb:.0f} g in {hrs:.1f} h = {24 * (ga - gb) / hrs:.1f} g/day")
    print(f"  water left now {100 * (ws[-1][1] - base) / added:.0f} % of the {added:.0f} g at 21:00 12-13")
    days = []
    d = SETTLED.date() + timedelta(days=1)
    while d < ws[-1][0].date():
        days.append(d)
        d += timedelta(days=1)
    for s, tip_cm in ((10, 7), (11, 5), (12, 3)):
        hours = [h for h in wm.load_hours(s) if h["t"] >= SETTLED - timedelta(hours=3)]
        print(f"\nsensor {s} ({tip_cm} cm tip)")
        for name, fn in SIGNALS.items():
            pts = [value(hours, fn, t) for t, _ in ws]
            if None in pts:
                missing = ", ".join(f"{t:%m-%d %H:%M}" for (t, _), p in zip(ws, pts) if p is None)
                print(f"  {name:7s} no reading in the 3 h before {missing}: refresh the cache")
                continue
            per100 = [100 * (pts[i + 1] - pts[i]) / (ws[i][1] - ws[i + 1][1]) for i in range(len(ws) - 1)]
            dm = [day_median(hours, fn, dd) for dd in days]
            steps = " ".join(f"{dm[i + 1] - dm[i]:+.3f}" for i in range(len(dm) - 1))
            total = pts[-1] - pts[0]
            print(f"  {name:7s} per 100 g by interval: {' '.join(f'{x:6.3f}' for x in per100)}"
                  f" | day-median steps {steps} | since 21:00 {total:+.3f}"
                  f" | ln span if linear {total / ((ws[0][1] - ws[-1][1]) / added):.2f}")


if __name__ == "__main__":
    main()
