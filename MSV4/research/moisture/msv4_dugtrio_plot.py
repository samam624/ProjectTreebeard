"""Dugtrio test progress: all three sealed MSV4 probes in one bare-soil pot, tips at 7 / 5 / 3 cm (2026-12-15)

    python MSV4/research/moisture/msv4_dugtrio_plot.py

Writes data/sensor_logs/latest/dugtrio_progress.png. Refresh the caches first:
    python cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor N --raw --cache   (N = 10, 11, 12)

Placements, depths and weighings come from MSV3/fleet.json msv4_boards.slope_depth_test (the maintainer's statements).
Hourly medians from msv4_watering_model.load_hours. Panels:
  Rsoil, soil C            raw per probe
  R*C                      soil relaxation time; geometry cancels, so the three depths should overlap
  drying since setup       ln(R / soil C) + 0.012 x (tip - 20 C), minus the probe's lowest 6 h median so far (causal floor);
                           right axis: the same rise as "water left" with the Begonia span 4.25 (the built, undeployed
                           water-left-v1 definition, MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md)
  tip temperature + pot weight
"""
import json
import math
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
DEPTH_C = {10: "#257de0", 11: "#f47230", 12: "#00b894"}
TEMP_K = 0.012
SPAN = 4.25
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "dugtrio_progress.png"
PST = datetime.now().astimezone().tzinfo


def test_record():
    fleet = json.loads((wm.ROOT / "MSV3" / "fleet.json").read_text(encoding="utf-8"))
    return fleet["msv4_boards"]["slope_depth_test"]


def good(h):
    return h.get("rsoil") and h.get("cs") and h["cs"] > 0 and (h["open"] or 0) < 0.5 and h.get("tip") is not None


def style(ax, ylabel):
    ax.set_ylabel(ylabel, color=INK2, fontsize=9)
    ax.grid(True, color=GRID, lw=0.8)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)


def main():
    test = test_record()
    depth = {10: 70, 11: 50, 12: 30}
    for ins in test.get("insertions", []):
        s = int(str(ins["board"]).split("sensor ")[1].split(")")[0]) if "sensor" in str(ins["board"]) else None
        if s in depth and ins.get("depth_mm"):
            depth[s] = ins["depth_mm"]
    # all three in by 18:36 PST; start each probe at its first steady soil hour after 19:00
    start = datetime(2026, 12, 13, 19, 0, tzinfo=PST).astimezone(timezone.utc)

    data = {}
    for s in (10, 11, 12):
        hours = [h for h in wm.load_hours(s) if h["t"] >= start and good(h)]
        t = [h["t"].astimezone(PST) for h in hours]
        r = [h["rsoil"] / 1000 for h in hours]
        c = [h["cs"] for h in hours]
        rc = [h["rsoil"] * h["cs"] * 1e-12 * 1e6 for h in hours]           # us
        y = [math.log(h["rsoil"] / h["cs"]) + TEMP_K * (h["tip"] - 20) for h in hours]
        y6 = [median(y[max(0, i - 5):i + 1]) for i in range(len(y))]
        floor, rise = math.inf, []
        for v in y6:
            floor = min(floor, v)
            rise.append(v - floor)
        data[s] = dict(t=t, r=r, c=c, rc=rc, rise=rise, tip=[h["tip"] for h in hours])

    weigh = [(datetime.fromisoformat(w["at"]).astimezone(PST), w["grams"]) for w in test["pot_weights"]["weighings"]]

    fig, axes = plt.subplots(5, 1, figsize=(11, 13), sharex=True,
                             gridspec_kw=dict(height_ratios=[1, 1, 1, 1.15, 0.9]))
    last = max(d["t"][-1] for d in data.values())
    first = min(d["t"][0] for d in data.values())
    fig.suptitle(f"Dugtrio test: three sealed MSV4 probes in one bare-soil pot, no watering since setup\n"
                 f"{first:%m-%d %H:%M} to {last:%m-%d %H:%M} PST ({(last - first).total_seconds() / 86400:.1f} days), hourly medians",
                 color=INK, fontsize=12, x=0.02, ha="left")

    for s, d in data.items():
        lab = f"{depth[s] / 10:.0f} cm tip (board {s - 9}, sensor {s})"
        kw = dict(color=DEPTH_C[s], lw=1.6, label=lab)
        axes[0].plot(d["t"], d["r"], **kw)
        axes[1].plot(d["t"], d["c"], **kw)
        axes[2].plot(d["t"], d["rc"], **kw)
        axes[3].plot(d["t"], d["rise"], **kw)
        axes[4].plot(d["t"], d["tip"], color=DEPTH_C[s], lw=1.0, alpha=0.8)
        for ax, v, fmt in ((axes[0], d["r"][-1], "{:.2f}"), (axes[1], d["c"][-1], "{:.1f}"),
                           (axes[2], d["rc"][-1], "{:.3f}"), (axes[3], d["rise"][-1], "{:.2f}")):
            ax.annotate(fmt.format(v), (d["t"][-1], v), xytext=(4, 0), textcoords="offset points",
                        color=DEPTH_C[s], fontsize=8, va="center")

    style(axes[0], "Rsoil (kohm)")
    style(axes[1], "soil C (pF)")
    style(axes[2], "R x C (us)")
    style(axes[3], "drying since setup\nd ln(R/C), temp-corr.")
    style(axes[4], "tip temp (C)")
    axes[0].legend(loc="upper left", fontsize=8, frameon=False)
    axes[2].text(0.01, 0.92, "geometry cancels in R x C: the three depths should overlap", transform=axes[2].transAxes,
                 color=INK2, fontsize=8, va="top")

    sec = axes[3].secondary_yaxis("right", functions=(lambda x: 100 * (1 - x / SPAN), lambda p: SPAN * (1 - p / 100)))
    sec.set_ylabel("water left % (span 4.25)", color=INK2, fontsize=9)
    sec.tick_params(colors=INK2, labelsize=8)
    axes[3].text(0.01, 0.92, "rise of ln(R/C) above each probe's lowest 6 h median; water-left-v1 holds WATER NOW until <= 25 % "
                 f"(rise >= {SPAN * 0.75:.2f})", transform=axes[3].transAxes, color=INK2, fontsize=8, va="top")

    wax = axes[4].twinx()
    wax.plot([w[0] for w in weigh], [w[1] for w in weigh], "s--", color=INK, ms=6, lw=1)
    for t, g in weigh:
        wax.annotate(f"{g} g", (t, g), xytext=(5, 4), textcoords="offset points", fontsize=8, color=INK)
    wax.set_ylabel("pot weight (g)", color=INK, fontsize=9)
    wax.tick_params(colors=INK2, labelsize=8)
    wax.spines["top"].set_visible(False)

    axes[4].xaxis.set_major_locator(mdates.HourLocator(byhour=[0, 12], tz=PST))
    axes[4].xaxis.set_major_formatter(mdates.DateFormatter("%m-%d %H:%M", tz=PST))
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print(OUT)
    for s, d in data.items():
        i0 = 0
        print(f"s{s} {depth[s]} mm: R {d['r'][i0]:.2f}->{d['r'][-1]:.2f} kohm ({100 * (d['r'][-1] / d['r'][i0] - 1):+.0f} %), "
              f"C {d['c'][i0]:.1f}->{d['c'][-1]:.1f} pF ({100 * (d['c'][-1] / d['c'][i0] - 1):+.0f} %), "
              f"RC {d['rc'][i0]:.3f}->{d['rc'][-1]:.3f} us, rise {d['rise'][-1]:.2f} "
              f"(water left {100 * (1 - d['rise'][-1] / SPAN):.0f} %), tip {d['tip'][-1]:.1f} C")


if __name__ == "__main__":
    main()
