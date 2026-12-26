"""WATER NOW from "the pot has been in its slow drying phase for X days" (maintainer's idea, 2026-12-23). Offline.

    python MSV4/research/watering/msv4_slow_phase_test.py            # sweep, chosen setting, margins, plot
    python MSV4/research/watering/msv4_slow_phase_test.py --no-plot

Per cycle (a watering that restarts the clock, or an insertion), hour by hour and causal:
  speed(i) = median soil C over hours i-48..i-24 minus median over i-24..i, pF/day. In-soil hours only (hot sun
             hours are left out), nothing from the first SETTLE_H hours, at least MIN_N hours in each window.
  peak(i)  = the fastest speed so far in this cycle.
  slow     = speed <= LINE x peak.
  WATER NOW once slow has held for DWELL_D days without a break AND water left (the live rule's) <= LEFT.
This became the live rule the same day (msv4_slope_rule.py, slope.ts, SlopeRule.h). "live" in this script's output is
the rule it replaced (msv4_slope_rule_84h.py): a reference speed fixed 84 h after the watering, a 20 % line held 12 h.
Soil C, the clock through depth steps and water left are that rule's own.

Record: MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md
"""
from __future__ import annotations

import argparse
import sys
from concurrent.futures import ProcessPoolExecutor
from datetime import datetime, timedelta
from itertools import product
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

SETTLE_H, MIN_N, MIN_CYCLE_H = 6, 8, 96
ROOT = Path(__file__).resolve().parents[3]
PLOT = ROOT / "data" / "sensor_logs" / "latest" / "slow_phase_rule.png"


def hour_of(text: str) -> int:
    return int(datetime.fromisoformat(text).timestamp() // 3600)


# (label, sensor, air Cd pF, from, to). The air values are the ones stored for the main receiver; sensor 12 has no
# stored value here, so it gets the mean of 10, 11 and 13.
RUNS = [
    ("Begonia", 11, 15.13, "2026-10-13T00:00-07:00", "2026-11-20T11:00-08:00"),
    ("Alocasia", 10, 15.20, "2026-10-06T00:00-07:00", "2026-11-20T11:00-08:00"),
    ("Board 5 pot", 14, 23.7825, "2026-12-04T00:00-08:00", None),
    ("Hoya", 13, 15.11, "2026-12-16T00:00-08:00", None),
    ("Dugtrio 7 cm", 10, 15.20, "2026-12-13T17:00-08:00", None),
    ("Dugtrio 5 cm", 11, 15.13, "2026-12-13T17:00-08:00", None),
    ("Dugtrio 3 cm", 12, 15.15, "2026-12-13T17:00-08:00", None),
]


def load(run):
    label, sensor, air, start, stop = run
    a, b = hour_of(start), hour_of(stop) if stop else 10 ** 9
    rows = [r for r in wm.cloud_hour_rows(sensor) if a <= r["hour"] < b]
    m = wm.run(wm._hours_from_rows(rows, air))
    live = sr.slope_hourly(m)
    C, kept = sr.keep_clock_through_depth(m, sr.water_left_hourly(m)["events"])
    weights = wm.pot_truth(sensor)[0] if stop else []
    n = len(C)
    bounds = sorted(kept | {s.start for s in m["segments"]})
    out = []
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        if i1 - i0 < MIN_CYCLE_H:
            continue

        def win(end):
            v = [C[j] for j in range(max(i0 + SETTLE_H, end - 24), end) if m["ctx"][j] == "soil" and C[j] is not None]
            return median(v) if len(v) >= MIN_N else None

        speed, ratio, peak = [], [], None
        for i in range(i0, i1):
            p, q = win(i - 24), win(i)
            v = None if p is None or q is None else p - q
            if v is not None and v > 0:
                peak = v if peak is None else max(peak, v)
            speed.append(v)
            ratio.append(None if v is None or peak is None else v / peak)
        fired = next((i - i0 for i in range(i0, i1) if live["state"][i] in ("water now", "overdue")), None)
        grams = [((w["time"] - m["hours"][i0]["t"]).total_seconds() / 3600, w["grams"]) for w in weights]
        out.append({"label": label, "sensor": sensor, "start": wm.local(m["hours"][i0]["t"]), "watered": i0 in kept,
                    "speed": speed, "ratio": ratio, "left": live["left"][i0:i1], "live": fired,
                    "hours": i1 - i0, "grams": [g for g in grams if 0 <= g[0] <= i1 - i0]})
    return out


def fire(c, line, dwell_d, left):
    """Hour of WATER NOW in the cycle, or None. A missing speed neither counts nor breaks the run."""
    held = 0
    for i, r in enumerate(c["ratio"]):
        if r is None:
            continue
        held = held + 1 if r <= line else 0
        w = c["left"][i]
        if held >= dwell_d * 24 and (w is None or w <= left):
            return i
    return None


def longest(c, line):
    """Longest unbroken run (hours) at or below the line."""
    best = held = 0
    for r in c["ratio"]:
        if r is not None:
            held = held + 1 if r <= line else 0
            best = max(best, held)
    return best


def stalled(c, at, hours):
    """The cycle with drying stopped for `hours` from hour `at` (cold, dark spell): speed 0, water left held."""
    out = dict(c)
    out["ratio"] = c["ratio"][:at] + [0.0] * hours + c["ratio"][at:]
    out["left"] = c["left"][:at] + [c["left"][at]] * hours + c["left"][at:]
    return out


def stress(cycles, args):
    print(f"\nA stop in drying (speed 0) started every 6 h from day 2, while water left is above {args.left:g} %")
    for length in (2, 3, 4, 5):
        row = []
        for left in (args.left, 1000):
            n = wrong = 0
            for c in cycles:
                for at in range(48, c["hours"], 6):
                    w = c["left"][at]
                    if w is None or w <= args.left:
                        continue
                    n += 1
                    f = fire(stalled(c, at, length * 24), args.line, args.dwell, left)
                    wrong += f is not None and at <= f <= at + length * 24
            row.append(f"{wrong}/{n}")
        print(f"  {length} days: WATER NOW during it {row[0]} with the dryness check, {row[1]} without")


def backstop():
    """When the live rule's 14-day backstop fires on the Dugtrio probes if they just carry on (last day repeated)."""
    print("\nLive rule on the Dugtrio probes, their last recorded day repeated until day 16:")
    for label, sensor, air, start, _ in RUNS[-3:]:
        rows = [r for r in wm.cloud_hour_rows(sensor) if r["hour"] >= hour_of(start)]
        tail = rows[-24:]
        while rows[-1]["hour"] - rows[0]["hour"] < 17 * 24:
            rows += [{**r, "hour": rows[-1]["hour"] + 1 + k} for k, r in enumerate(tail)]
        m = wm.run(wm._hours_from_rows(rows, air))
        live = sr.slope_hourly(m)
        i = next((i for i, s in enumerate(live["state"]) if s == "water now"), None)
        print(f"  {label}: " + ("no WATER NOW" if i is None else
              f"WATER NOW {wm.local(m['hours'][i]['t']):%m-%d %H:%M} with water left {live['left'][i]:.0f} %"))


def name(c):
    return f"{c['label']} {c['start']:%m-%d}"


def days(h):
    return "  -  " if h is None else f"{h / 24:5.1f}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--line", type=float, default=0.25)
    ap.add_argument("--dwell", type=float, default=3.0)
    ap.add_argument("--left", type=float, default=25.0)
    ap.add_argument("--no-plot", action="store_true")
    args = ap.parse_args()
    with ProcessPoolExecutor(max_workers=4) as pool:
        cycles = [c for part in pool.map(load, RUNS) for c in part]

    print("Cycles: length, live rule's WATER NOW (day), lowest speed / peak, lowest water left")
    for c in cycles:
        r = [v for v in c["ratio"] if v is not None]
        w = [v for v in c["left"] if v is not None]
        print(f"  {name(c):20s} {'watering ' if c['watered'] else 'insertion'} {c['hours'] / 24:5.1f} d  live {days(c['live'])}"
              f"  min ratio {min(r):5.2f}  min left {min(w):4.0f} %"
              f"  longest at or below {args.line:.0%}: {longest(c, args.line) / 24:3.1f} d")

    print("\nDay of WATER NOW by setting")
    print("  line dwell left  " + " ".join(f"{name(c)[:3]}{c['start']:%m%d}/{c['sensor']}" for c in cycles))
    for line, dwell, left in product((0.15, 0.20, 0.25, 0.30, 0.35), (1, 2, 3, 4), (25, 35, 1000)):
        print(f"  {line:.2f} {dwell:4.0f}  {left if left < 1000 else 'none':>4}  "
              + " ".join(f"{days(fire(c, line, dwell, left)):>10}" for c in cycles))

    print(f"\nChosen: speed <= {args.line:.0%} of the cycle's peak for {args.dwell:g} days, water left <= {args.left:g} %")
    for c in cycles:
        f = fire(c, args.line, args.dwell, args.left)
        near = min(c["grams"], key=lambda g: abs(g[0] - f), default=None) if f is not None else None
        at = "" if f is None else f" ({c['start'] + timedelta(hours=f):%m-%d %H:%M})"
        print(f"  {name(c):20s} new {days(f)}{at}  live {days(c['live'])}  cycle {c['hours'] / 24:5.1f} d"
              + (f"  nearest weighing {near[1]:.0f} g at day {near[0] / 24:.1f}" if near else ""))
    stress(cycles, args)
    backstop()
    if not args.no_plot:
        plot(cycles, args)


def plot(cycles, args):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    show = [c for c in cycles if c["start"].month == 12 and c["start"].day >= 11 or c["label"] == "Begonia" and c["watered"]]
    fig, axes = plt.subplots(2, 1, figsize=(11, 8.5), sharex=True)
    colour = {"Begonia": "#9aa0a6", "Board 5 pot": "#257de0", "Hoya": "#f47230", "Dugtrio 7 cm": "#00795c",
              "Dugtrio 5 cm": "#00b894", "Dugtrio 3 cm": "#7fd8c0"}
    seen = set()
    for c in show:
        x = [i / 24 for i in range(c["hours"])]
        col, lab = colour[c["label"]], c["label"] if c["label"] not in seen else None
        seen.add(c["label"])
        lw = 1.2 if c["label"] == "Begonia" else 2.2
        axes[0].plot(x, [None if r is None else 100 * r for r in c["ratio"]], color=col, lw=lw, label=lab)
        axes[1].plot(x, c["left"], color=col, lw=lw)
        f = fire(c, args.line, args.dwell, args.left)
        if f is not None:
            axes[0].plot(f / 24, 100 * (c["ratio"][f] or 0), "o", ms=9, color=col, mec="black", zorder=5)
            axes[1].plot(f / 24, c["left"][f], "o", ms=9, color=col, mec="black", zorder=5)
    axes[0].axhline(100 * args.line, color="#dc3c3d", ls="--", lw=1.2)
    axes[1].axhline(args.left, color="#dc3c3d", ls="--", lw=1.2)
    axes[0].set_ylabel("Drying speed, % of this cycle's fastest day")
    axes[1].set_ylabel("Water left, %")
    axes[1].set_xlabel("Days since the watering (or insertion)")
    axes[0].set_ylim(-5, 105)
    axes[0].legend(ncol=3, frameon=False, loc="upper right")
    axes[0].set_title(f"WATER NOW (dots) after {args.dwell:g} days at or below {args.line:.0%} of peak speed, "
                      f"with water left at or below {args.left:g} %")
    for a in axes:
        a.grid(alpha=0.25)
        a.spines[["top", "right"]].set_visible(False)
    fig.tight_layout()
    fig.savefig(PLOT, dpi=150)
    print(f"\nWrote {PLOT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
