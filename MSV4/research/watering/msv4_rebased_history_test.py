"""History chart of water left on one scale per segment (offline, 2026-12-15)

    python MSV4/research/watering/msv4_rebased_history_test.py

Maintainer, 2026-12-15: "this makes the plot super confusing when the bounds are discontinous across waterings, is
there a better way to do this where there is no discontinuity?" The built chart draws each hour against the wet floor
known at that hour, so when a watering is wetter than anything since insertion the floor drops and every earlier
point was on a different scale. Rebased: every hour of a segment is drawn against that segment's latest floor,
left_rebased = left - 100 * (floor_then - floor_latest) / SPAN, so the whole segment is one scale and the last point
is the card's number. Rule decisions are unchanged (they stay causal); only the History drawing would change.

Prints each watering's value just before it on both scales and writes
data/sensor_logs/latest/water_left_rebased.png.
"""
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "water_left_rebased.png"
INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
BUILT_C, REB_C, WATER_C = "#9aa4b2", "#257de0", "#2a9d63"


def rebased(m, wl):
    left, floors = wl["left"], wl["floors"]
    starts = sorted(s.start for s in m["segments"]) + [len(left)]
    out = [None] * len(left)
    for a, b in zip(starts, starts[1:]):
        fl = [floors[i] for i in range(a, b) if floors[i] is not None]
        if not fl:
            continue
        final = fl[-1]
        for i in range(a, b):
            if left[i] is not None:
                out[i] = left[i] - 100 * (floors[i] - final) / rule.WATER_LEFT["SPAN"]
    return out


def records():
    yield "Begonia (sensor 11, season)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(11, end=wm.SOIL_END[11]))
    yield "Alocasia (sensor 10, season)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(10, end=wm.SOIL_END[10]))
    yield "sensor 14 (board 5, now)", wm.hours_from_cloud_rows(wm.cloud_hour_rows(14), 23.7825)


def main():
    recs = list(records())
    fig, axes = plt.subplots(len(recs), 1, figsize=(12, 3.6 * len(recs)))
    for ax, (name, h) in zip(axes, recs):
        m = wm.run(h)
        wl = rule.water_left_hourly(m)
        built, reb = wl["left"], rebased(m, wl)
        t = lambda i: wm.local(h[i]["t"]).strftime("%m-%d %H:%M")
        waters = sorted(k for k, kind, _ in wl["events"] if kind == "wetter")
        last = lambda arr, i: next((arr[j] for j in range(i, max(0, i - 12), -1) if arr[j] is not None), None)
        moves = sum(1 for i in range(1, len(h)) if wl["floors"][i] is not None and wl["floors"][i - 1] is not None
                    and wl["floors"][i] < wl["floors"][i - 1] - 0.05)
        print(f"\n{name}: hours where the floor dropped more than 0.05: {moves}")
        for k in waters:
            print(f"  just before the {t(k)} watering: built {last(built, k - 1):5.1f} %, one scale {last(reb, k - 1):5.1f} %")
        print(f"  last hour {t(len(h) - 1)}: built {last(built, len(h) - 1):5.1f} %, one scale {last(reb, len(h) - 1):5.1f} %")
        xs = [wm.local(x["t"]) for x in h]
        nan = lambda arr: [v if v is not None else float("nan") for v in arr]
        ax.plot(xs, nan(built), color=BUILT_C, lw=1.2, label="as drawn now (scale moves when the floor drops)")
        ax.plot(xs, nan(reb), color=REB_C, lw=2.0, label="one scale per segment (latest floor)")
        for k in waters:
            ax.axvline(xs[k], color=WATER_C, lw=1.0, alpha=0.8)
        ax.axhline(100, color=INK2, lw=0.8, ls="--")
        ax.axhline(rule.SLOPE["HOLD_LEFT"], color=INK2, lw=0.8, ls=":")
        ax.set_title(name, loc="left", fontsize=10, color=INK)
        ax.set_ylabel("water left, %", color=INK2, fontsize=9)
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=xs[0].tzinfo))
        ax.grid(True, color=GRID, lw=0.8)
        for side in ("top", "right"):
            ax.spines[side].set_visible(False)
        ax.tick_params(colors=INK2, labelsize=8)
    axes[0].legend(frameon=False, fontsize=8, loc="upper right")
    fig.suptitle("Water left: as drawn now vs one scale per segment. Green = watering, dashed = 100 %, dotted = 25 %",
                 fontsize=10, color=INK, x=0.01, ha="left")
    fig.tight_layout()
    fig.savefig(OUT, dpi=130)
    print(f"\nwrote {OUT}")


if __name__ == "__main__":
    main()
