"""Dugtrio pot: the new water-left curve (R/C) against the moisture number in use (Rsoil), per probe (2026-12-15)

    python MSV4/research/moisture/msv4_dugtrio_moisture_compare.py

Writes data/sensor_logs/latest/dugtrio_moisture_compare.png. Refresh the caches for sensors 10, 11, 12 first.
  water left    the built rule's own curve (msv4_slope_rule.water_left_hourly): temperature-corrected ln(R/C),
                6 h median, against the segment's wet floor, span 4.25. Left axis, percent.
  number in use the moisture number each probe reports now: log10 Rsoil with the 2 %/C tip correction,
                10000 per decade of ohms, higher = wetter. Hourly median, right axis, raw units.
Both axes run wetter-up. The printout compares each signal's drying since the first steady hour with its
hour-to-hour wobble (residual from a centred 7 h median).
"""
import sys
from datetime import datetime, timezone
from pathlib import Path
from statistics import median, pstdev

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
NEW_C, OLD_C = "#257de0", "#f47230"
PROBES = ((10, "7 cm tip (sensor 10)"), (11, "5 cm tip (sensor 11)"), (12, "3 cm tip (sensor 12)"))
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "dugtrio_moisture_compare.png"
PST = datetime.now().astimezone().tzinfo
START = datetime(2026, 12, 13, 19, 0, tzinfo=PST).astimezone(timezone.utc)   # all three in by 18:36


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    ax.spines["top"].set_visible(False)
    for side in ("left", "bottom", "right"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)


def drying_vs_wobble(vals):
    """(change from the first 6 h median to the last 6 h median, sd of the residual from a centred 7 h median)."""
    v = [x for x in vals if x is not None]
    if len(v) < 20:
        return None, None
    resid = [v[i] - median(v[i - 3:i + 4]) for i in range(3, len(v) - 3)]
    return median(v[-6:]) - median(v[:6]), pstdev(resid)


def main():
    fig, axes = plt.subplots(4, 1, figsize=(11, 12), sharex=True, gridspec_kw=dict(height_ratios=[1, 1, 1, 0.7]))
    last = None
    lines = []
    for ax, (s, label) in zip(axes, PROBES):
        hours = wm.load_hours(s)
        m = wm.run(hours)
        left = rule.water_left_hourly(m)["left"]
        keep = [i for i, h in enumerate(hours) if h["t"] >= START and m["ctx"][i] == "soil"]
        t = [hours[i]["t"].astimezone(PST) for i in keep]
        wl = [left[i] for i in keep]
        num = [hours[i]["y"] for i in keep]
        last = max(last or t[-1], t[-1])
        ax.plot(t, wl, color=NEW_C, lw=2, label="water left, R/C (built rule), %")
        ax.set_ylabel("water left (%)", color=NEW_C, fontsize=9)
        ax2 = ax.twinx()
        ax2.plot(t, num, color=OLD_C, lw=1.6, label="moisture number in use, Rsoil 2 %/C")
        ax2.set_ylabel("number in use (units)", color=OLD_C, fontsize=9)
        style(ax)
        style(ax2)
        ax.set_title(label, loc="left", color=INK, fontsize=10)
        ax.set_zorder(ax2.get_zorder() + 1)
        ax.patch.set_visible(False)
        wv = [w for w in wl if w is not None]
        if wv:
            ax.annotate(f"{wv[-1]:.0f} %", (t[max(k for k, w in enumerate(wl) if w is not None)], wv[-1]),
                        xytext=(4, 0), textcoords="offset points", color=NEW_C, fontsize=8, va="center")
        for name, vals in (("water left %", wl), ("number in use", num)):
            d, w = drying_vs_wobble(vals)
            if d is not None:
                lines.append(f"s{s} {name:14s} drying {d:+9.2f}   hourly wobble sd {w:7.3f}   drying/wobble {abs(d) / w:6.1f}")
        if ax is axes[0]:
            h1, l1 = ax.get_legend_handles_labels()
            h2, l2 = ax2.get_legend_handles_labels()
            ax.legend(h1 + h2, l1 + l2, loc="lower left", fontsize=8, frameon=False)
        axes[3].plot(t, [hours[i]["tip"] for i in keep], lw=1.1, label=label.split(" (")[0])

    style(axes[3])
    axes[3].set_ylabel("tip temp (C)", color=INK2, fontsize=9)
    axes[3].legend(loc="upper left", fontsize=8, frameon=False)
    axes[3].xaxis.set_major_locator(mdates.HourLocator(byhour=[0, 12], tz=PST))
    axes[3].xaxis.set_major_formatter(mdates.DateFormatter("%m-%d %H:%M", tz=PST))
    first = START.astimezone(PST)
    fig.suptitle("Dugtrio pot: new water-left curve (R/C) vs the moisture number in use (Rsoil), wetter is up on both\n"
                 f"{first:%m-%d %H:%M} to {last:%m-%d %H:%M} PST, hourly, no watering since setup",
                 color=INK, fontsize=12, x=0.02, ha="left")
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print(OUT)
    print("\n".join(lines))


if __name__ == "__main__":
    main()
