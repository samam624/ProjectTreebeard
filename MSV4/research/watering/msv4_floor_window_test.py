"""Water left with a 6 h wet floor instead of the built 24 h one (offline, 2026-12-15)

HISTORY: compares variants of the lowest-ever floor. Since 2026-12-24 the rule uses the median of the last three
waterings and ignores FLOOR_TRACKS_SHOWN, so rerunning this no longer reproduces its results.

    python MSV4/research/watering/msv4_floor_window_test.py

Maintainer, 2026-12-15, after the History chart showed 163 % for ~10 h after sensor 14's 12-11 watering: "the
refresh times are so long, what would 6 hour medians look like?". Built: the wet floor (100 %) is the lowest
median of the last 24 in-soil values (needs 12), the curve is the 6 h median, so for ~10 h after a watering the
curve is wetter than the floor and reads over 100 %. Variant: the floor is the lowest median of the last 6 values
(needs 6). Third: the built 24 h floor that also follows the shown 6 h median (floor = min(floor, curve)), so
the curve cannot pass 100 %. Everything else as built (span 4.25,
temperature correction, step classifier, depth clock, hold at 25 %).

Prints, per record: hours over 100 %, peak, how far the variant reads below the built curve once both floors
have settled, and every C-rate alert of the full rule (use_left=True) under each floor with water left there.
Writes data/sensor_logs/latest/water_left_floor_6h_vs_24h.png.
"""
import sys
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "water_left_floor_6h_vs_24h.png"
INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
BUILT_C, SIX_C, WATER_C = "#257de0", "#f47230", "#2a9d63"
VARIANTS = (("24 h floor (before 12-15)", 24, 12, False), ("6 h floor", 6, 6, False),
            ("24 h floor + follows curve (built)", 24, 12, True))


def records():
    yield "Begonia (sensor 11, season)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(11, end=wm.SOIL_END[11]))
    yield "Alocasia (sensor 10, season)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(10, end=wm.SOIL_END[10]))
    yield "sensor 14 (board 5, now)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(14), 23.7825)


def with_floor(n, k, track, fn):
    old = (rule.WATER_LEFT["FLOOR_N"], rule.WATER_LEFT["FLOOR_MIN"])
    rule.WATER_LEFT["FLOOR_N"], rule.WATER_LEFT["FLOOR_MIN"] = n, k
    rule.WATER_LEFT["FLOOR_TRACKS_SHOWN"] = track
    try:
        return fn()
    finally:
        rule.WATER_LEFT["FLOOR_N"], rule.WATER_LEFT["FLOOR_MIN"] = old
        rule.WATER_LEFT.pop("FLOOR_TRACKS_SHOWN", None)


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)


def main():
    recs = list(records())
    fig, axes = plt.subplots(len(recs), 1, figsize=(12, 3.6 * len(recs)))
    for ax, (name, h) in zip(axes, recs):
        m = wm.run(h)
        t = lambda i: wm.local(h[i]["t"]).strftime("%m-%d %H:%M")
        res = {}
        for label, n, k, tr in VARIANTS:
            res[label] = with_floor(n, k, tr, lambda: (rule.water_left_hourly(m), rule.slope_hourly(m)))
        wl0 = res[VARIANTS[0][0]][0]
        waters = sorted(k for k, kind, _ in wl0["events"] if kind == "wetter")
        print(f"\n{name}: {len(h)} h, waterings (R/C steps) " + ", ".join(t(k) for k in waters))
        lefts = {}
        for label, *_ in VARIANTS:
            wl, sl = res[label]
            left = wl["left"]
            lefts[label] = left
            over = [v for v in left if v is not None and v > 100.5]
            alerts = [i + 1 for i, (a, b) in enumerate(zip(sl["state"], sl["state"][1:]))
                      if a == "ok" and b == "water now"]
            last = lambda i: next((left[j] for j in range(i, max(0, i - 12), -1) if left[j] is not None), None)
            print(f"  {label:20s} hours over 100 %: {len(over):3d}, peak {max(v for v in left if v is not None):5.0f} %"
                  f" | WATER NOW starts: " + (", ".join(f"{t(i)} ({last(i):.0f} % left)" for i in alerts) or "none"))
        # Offset once both floors have settled: hours at least 24 h after the segment start / last watering.
        starts = sorted({s.start for s in m["segments"]} | set(waters))
        settled = [i for i in range(len(h)) if any(0 <= i - s for s in starts)
                   and i - max(s for s in starts if s <= i) >= 24]
        for other in VARIANTS[1:]:
            diffs = [lefts[VARIANTS[0][0]][i] - lefts[other[0]][i] for i in settled
                     if lefts[VARIANTS[0][0]][i] is not None and lefts[other[0]][i] is not None]
            if diffs:
                print(f"  {other[0]} reads lower than built by median {median(diffs):.1f} points "
                      f"(range {min(diffs):.1f} to {max(diffs):.1f}) from 24 h after each watering on")

        xs = [wm.local(x["t"]) for x in h]
        for (label, *_), c, lw in zip(VARIANTS, (BUILT_C, SIX_C, "#8a5cd6"), (2.0, 1.3, 1.3)):
            ax.plot(xs, [v if v is not None else float("nan") for v in lefts[label]], color=c, lw=lw, label=label)
        for k in waters:
            ax.axvline(xs[k], color=WATER_C, lw=1.0, alpha=0.8)
        ax.axhline(100, color=INK2, lw=0.8, ls="--")
        ax.axhline(rule.SLOPE["HOLD_LEFT"], color=INK2, lw=0.8, ls=":")
        ax.set_title(name, loc="left", fontsize=10, color=INK)
        ax.set_ylabel("water left, %", color=INK2, fontsize=9)
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=xs[0].tzinfo))
        style(ax)
    axes[0].legend(frameon=False, fontsize=8, loc="upper right")
    fig.suptitle("Water left: wet floor from 24 h medians (built) vs 6 h medians. Green = watering, dashed = 100 %, "
                 "dotted = 25 % hold", fontsize=10, color=INK, x=0.01, ha="left")
    fig.tight_layout()
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print(f"\nwrote {OUT}")


if __name__ == "__main__":
    main()
