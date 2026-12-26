"""Water left with the R/C span learned at each watering, against the scale (2026-12-17)

    python MSV4/research/watering/msv4_per_watering_span.py

Writes data/sensor_logs/latest/per_watering_span_vs_scale.png and prints, per cycle, the learned span and the
probe-minus-scale error at every weighing.

Probe, causal, no user input: the live water-left curve (msv4_slope_rule.water_left_hourly, same floor, same
temperature correction) with SPAN replaced, cycle by cycle, by the rise above the floor at the last hour before the
previous probe-detected watering ("wetter" event). That is: 0 % = where you watered last time. Before any watering
has been seen, the default 4.25 is used. The fixed-4.25 curve is drawn for comparison.

Scale, the same definition in grams: 100 % = the first weighing after this watering (only if within 24 h), 0 % = the
last weighing before the previous watering. A cycle whose anchors were not weighed has no scale percent.
Sensors 11 (Begonia) and 10 (Alocasia), up to SOIL_END (2026-11-20), from msv4_watering_model.pot_truth.
"""
import sys
from datetime import timedelta, timezone
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#191919", "#666666", "#e7e7e7"
LEARNED, FIXED = "#257de0", "#9c9c9c"
DEFAULT_SPAN = rule.WATER_LEFT["SPAN"]
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "per_watering_span_vs_scale.png"
NAMES = {11: "Begonia (sensor 11)", 10: "Alocasia (sensor 10)"}


def analyse(s):
    hours = wm.load_hours(s, end=wm.SOIL_END[s].astimezone(timezone.utc))
    m = wm.run(hours)
    out = rule.water_left_hourly(m, dict(rule.WATER_LEFT, SPAN=1.0))
    r = [None if v is None else (100 - v) / 100 for v in out["left"]]     # rise above the live (segment) floor
    n = len(hours)
    wets = [k for k, kind, _ in out["events"] if kind == "wetter"]
    settle = rule.WATER_LEFT.get("SETTLE_H", 0)
    # per-cycle floor: the wettest settled value since this watering (the live floor is segment-wide)
    floor = [None] * n
    for j, k in enumerate(wets):
        end = wets[j + 1] if j + 1 < len(wets) else n
        f = None
        for i in range(k + settle, end):
            if r[i] is not None:
                f = r[i] if f is None else min(f, r[i])
            floor[i] = f
    # the dry point: r at the last hour with a value before each watering; the first watering of a record only
    # ends the insertion transient, so it teaches nothing
    pre = {}
    for j, k in enumerate(wets):
        prev = [i for i in range(k) if r[i] is not None]
        if j > 0 and prev:
            pre[k] = r[prev[-1]]
    cycles = []     # (watering index, learned span or None, dry point in force)
    for j, k in enumerate(wets):
        dry = pre.get(k)        # 0 % for the cycle that starts here = where this watering happened
        prev_floor = floor[[i for i in range(k) if floor[i] is not None][-1]] if j > 0 and any(
            floor[i] is not None for i in range(k)) else None
        cycles.append((k, dry, None if dry is None or prev_floor is None else dry - prev_floor))
    learned = [None] * n        # 0 % = the previous watering's dry point, 100 % = this cycle's floor
    fixed = [None] * n          # the live curve, segment floor and SPAN 4.25
    for j, (k, dry, _) in enumerate(cycles):
        end = cycles[j + 1][0] if j + 1 < len(cycles) else n
        for i in range(k, end):
            if r[i] is None:
                continue
            fixed[i] = 100 * (1 - r[i] / DEFAULT_SPAN)
            if dry is not None and floor[i] is not None and dry - floor[i] > 0.2:
                learned[i] = 100 * (dry - r[i]) / (dry - floor[i])

    W, wat = wm.pot_truth(s)
    pre_g, post_g = {}, {}
    for w0 in wat:
        b = [w["grams"] for w in W if w0 - timedelta(hours=12) <= w["time"] <= w0]
        a = [w["grams"] for w in W if w0 - timedelta(minutes=5) <= w["time"] <= w0 + timedelta(hours=36)]
        if b:
            pre_g[w0] = min(b)
        if a:
            post_g[w0] = max(a)
    scale, used = [], []
    for j, w0 in enumerate(wat):
        nxt = wat[j + 1] if j + 1 < len(wat) else wm.SOIL_END[s]
        if j + 1 < len(wat) and w0 in post_g and nxt in pre_g:
            used.append((w0, post_g[w0] - pre_g[nxt]))
        if j == 0 or wat[j - 1] not in pre_g or w0 not in post_g:
            continue
        lo, hi = pre_g[wat[j - 1]], post_g[w0]
        for w in W:
            if w0 < w["time"] < nxt - timedelta(minutes=5) and w["grams"] <= hi:
                scale.append((w["time"], 100 * (w["grams"] - lo) / (hi - lo), w0, hi - lo))
    return hours, learned, fixed, cycles, scale, used, wat


def at(hours, series, t):
    i = min(range(len(hours)), key=lambda k: abs(hours[k]["t"] - t))
    return series[i] if abs(hours[i]["t"] - t) <= timedelta(hours=1) else None


def main():
    pst = wm.timezone(timedelta(hours=-8))
    fig, axes = plt.subplots(2, 1, figsize=(12, 9))
    for ax, s in zip(axes, (11, 10)):
        hours, ll, fl, cycles, scale, used, wat = analyse(s)
        t = [h["t"] for h in hours]
        print(f"\n=== {NAMES[s]}")
        print("  probe rise at each watering above that cycle's floor (the learned span):")
        for k, dry, sp in cycles:
            print(f"    {hours[k]['t'].astimezone(pst):%m-%d %H:%M}  " + ("(first watering of the record)" if dry is None
                  else f"span {sp:.2f}" if sp is not None else "n/a"))
        print("  scale, water used per cycle (post-watering weight - next pre-watering weight):")
        for w0, g in used:
            print(f"    from {w0:%m-%d}: {g:.0f} g")
        by = {}
        for tw, pct, w0, rng in scale:
            a, b = at(hours, ll, tw), at(hours, fl, tw)
            if a is not None:
                by.setdefault((w0, rng), []).append((tw, pct, a, b))
        for (w0, rng), rows in by.items():
            print(f"  cycle from {w0:%m-%d} (scale range {rng:.0f} g): weighing  scale  learned  fixed-4.25")
            for tw, pct, a, b in rows:
                print(f"    {tw:%m-%d %H:%M}  {pct:6.0f}  {a:6.0f}  {b:6.0f}")
        ax.plot(t, fl, color=FIXED, lw=1.5, label=f"probe now: segment floor, fixed span {DEFAULT_SPAN}")
        ax.plot(t, ll, color=LEARNED, lw=2, label="probe, per watering: 0 % = previous watering, 100 % = this cycle's wettest")
        ax.plot([x[0] for x in scale], [x[1] for x in scale], "o", color=INK, ms=6, mec="white", mew=1.5,
                label="scale, same per-watering definition (weighed)")
        for k, _, _ in cycles:
            ax.axvline(hours[k]["t"], color=INK2, lw=0.8, ls=":")
        ax.axhline(0, color=INK2, lw=0.8)
        ax.set_ylim(-80, 130)
        ax.set_ylabel("water left (%)", fontsize=9, color=INK)
        ax.set_title(NAMES[s], loc="left", fontsize=10, color=INK)
        ax.grid(True, color=GRID, lw=0.8)
        for side in ("top", "right"):
            ax.spines[side].set_visible(False)
        ax.tick_params(colors=INK2, labelsize=8)
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=pst))
        ax.legend(fontsize=8, frameon=False, loc="lower left")
    fig.text(0.01, 0.005, "Dotted lines: probe-detected waterings. Scale: 0 % = last weighing before the previous watering, "
             "100 % = heaviest weighing within 36 h after this one. No dots where an anchor was not weighed.",
             fontsize=8, color=INK2)
    fig.tight_layout(rect=(0, 0.02, 1, 1))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print(f"\nwrote {OUT}")


if __name__ == "__main__":
    main()
