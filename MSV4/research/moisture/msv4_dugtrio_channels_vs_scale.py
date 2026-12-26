"""Dugtrio pot: R, soil C, R/C and R*C against the scale, per probe (2026-12-17)

    python MSV4/research/moisture/msv4_dugtrio_channels_vs_scale.py

Writes data/sensor_logs/latest/dugtrio_channels_vs_scale.png. Refresh the caches for sensors 10, 11, 12 first.
Weighings come from MSV3/fleet.json (msv4_boards.slope_depth_test.pot_weights.weighings). Only those with all three
probes in are used, and the plot ends at the last one: board 2 came out on 12-25, and a weighing without it
("boards_in") is lighter by the probe and the soil on it, not by water.

Each channel is a natural log, temperature-corrected to 20 C and plotted as the change since 12-13 21:00 (all three
probes settled), as a centred 6 h median of hourly medians:
  R     ln Rsoil + 0.020 (tip - 20)         the moisture number in use
  C     ln soil C - 0.013 (tip - 20)        implied by the two below (0.020 - 0.033)
  R/C   ln(Rsoil / C) + 0.033 (tip - 20)    the live water-left input (msv4_slope_rule TEMP_K)
  R*C   ln(Rsoil * C) + 0.007 (tip - 20)    the sum, so all four share one temperature model
Left column: against time, with the weighings as vertical guides. Right column: against water lost on the
scale. Between weighings that water is INTERPOLATED (constant rate); only the dots are weighed.
"""
import json
import math
import sys
from datetime import datetime, timedelta
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#191919", "#666666", "#e7e7e7"
PROBES = ((10, "7 cm (sensor 10)", "#257de0"), (11, "5 cm (sensor 11)", "#f47230"), (12, "3 cm (sensor 12)", "#00b894"))
K_R, K_RC = 0.020, 0.033
K_C = K_R - K_RC
CHANNELS = (
    ("R", "ln Rsoil, +2.0 %/C", lambda r, c, t: math.log(r) + K_R * (t - 20)),
    ("soil C", "ln soil C, -1.3 %/C", lambda r, c, t: math.log(c) + K_C * (t - 20)),
    ("R/C", "ln(R/C), +3.3 %/C (water left input)", lambda r, c, t: math.log(r / c) + K_RC * (t - 20)),
    ("R·C", "ln(R·C), +0.7 %/C", lambda r, c, t: math.log(r * c) + (K_R + K_C) * (t - 20)),
)
PST = datetime.now().astimezone().tzinfo
SETTLED = datetime(2026, 12, 13, 21, 0, tzinfo=PST)
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "dugtrio_channels_vs_scale.png"


def weighings():
    fleet = json.loads((wm.ROOT / "MSV3" / "fleet.json").read_text(encoding="utf-8"))
    pw = fleet["msv4_boards"]["slope_depth_test"]["pot_weights"]
    ws = [(datetime.fromisoformat(w["at"]), float(w["grams"])) for w in pw["weighings"]
          if "boards_in" not in w]
    (t0, g0), (t1, g1) = ws[0], ws[1]
    rate = (g0 - g1) / (t1 - t0).total_seconds()
    ws[0] = (SETTLED, g0 - rate * (SETTLED - t0).total_seconds())    # interpolated to the settled start
    return ws


def scale_lost(ws, t):
    """Grams lost since the start at time t, linear between weighings, extended at the last rate."""
    for (ta, ga), (tb, gb) in zip(ws, ws[1:]):
        if t <= tb or (tb, gb) == ws[-1]:
            return ws[0][1] - (ga + (gb - ga) * (t - ta).total_seconds() / (tb - ta).total_seconds())


def smooth(vals, half=3):
    out = []
    for i in range(len(vals)):
        w = [v for v in vals[max(0, i - half):i + half + 1] if v is not None]
        out.append(median(w) if len(w) >= 3 else None)
    return out


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)
    ax.axhline(0, color=INK2, lw=0.8)


def main():
    ws = weighings()
    added = ws[0][1] - 1982       # dry-soil pot 1925 g + 57 g probes; see fleet.json pot_weights
    data = {}
    for s, _, _ in PROBES:
        hours = [h for h in wm.load_hours(s) if SETTLED <= h["t"] <= ws[-1][0] and h["rsoil"] and h["cs"] and h["tip"]]
        data[s] = (hours, {name: smooth([fn(h["rsoil"], h["cs"], h["tip"]) for h in hours]) for name, _, fn in CHANNELS})

    fig = plt.figure(figsize=(12, 15))
    gs = fig.add_gridspec(5, 2, height_ratios=[0.7, 1, 1, 1, 1], width_ratios=[1.5, 1], hspace=0.35, wspace=0.18)
    ax0 = fig.add_subplot(gs[0, :])
    style(ax0)
    grid_t = [SETTLED + timedelta(hours=k) for k in range(int((ws[-1][0] - SETTLED).total_seconds() // 3600) + 1)]
    ax0.plot([t.astimezone(PST) for t in grid_t], [ws[0][1] - scale_lost(ws, t) for t in grid_t],
             color=INK2, lw=1.5, ls="--", label="interpolated, constant rate between weighings")
    ax0.plot([t.astimezone(PST) for t, _ in ws], [g for _, g in ws], "o", color=INK, ms=8, label="weighed")
    for k, (t, g) in enumerate(ws):
        note = " (start)" if k == 0 else ""
        ax0.annotate(f"{g:.0f} g{note}\n{100 * (g - 1982) / added:.0f} % left", (t.astimezone(PST), g),
                     xytext=(8, -26), textcoords="offset points", fontsize=8, color=INK)
    ax0.set_ylim(ws[-1][1] - 75, ws[0][1] + 15)
    ax0.set_ylabel("pot weight (g)", fontsize=9, color=INK)
    ax0.set_title("Dugtrio pot: scale, and each channel's change since 12-13 21:00 (higher = drier for R, R/C, R·C)",
                  loc="left", fontsize=11, color=INK)
    ax0.legend(fontsize=8, frameon=False, loc="upper right")
    ax0.xaxis.set_major_locator(mdates.DayLocator(tz=PST))
    ax0.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=PST))

    lost_at_w = [ws[0][1] - g for _, g in ws]
    for row, (name, label, _) in enumerate(CHANNELS, start=1):
        axt = fig.add_subplot(gs[row, 0], sharex=ax0)
        axs = fig.add_subplot(gs[row, 1])
        style(axt)
        style(axs)
        for s, plabel, color in PROBES:
            hours, ch = data[s]
            base = ch[name][0]
            y = [None if v is None else v - base for v in ch[name]]
            t = [h["t"].astimezone(PST) for h in hours]
            axt.plot(t, y, color=color, lw=2, label=plabel)
            x = [scale_lost(ws, h["t"]) for h in hours]
            axs.plot(x, y, color=color, lw=2)
            for (tw, _), lw in zip(ws, lost_at_w):
                i = min(range(len(hours)), key=lambda k: abs(hours[k]["t"] - tw))
                if y[i] is not None and abs(hours[i]["t"] - tw) <= timedelta(hours=3):
                    axs.plot(lw, y[i], "o", color=color, ms=8, mec="white", mew=2)
        for tw, _ in ws:
            axt.axvline(tw.astimezone(PST), color=INK2, lw=0.8, ls=":")
        axt.set_ylabel(f"Δ {name} (ln)", fontsize=9, color=INK)
        axt.set_title(label, loc="left", fontsize=9, color=INK2)
        axs.set_xlabel("water lost on the scale since 21:00 (g); dots weighed, line interpolated", fontsize=8, color=INK2)
        axs.set_xlim(left=-3)
        if row == 1:
            axt.legend(fontsize=8, frameon=False, loc="upper left")
        axt.xaxis.set_major_locator(mdates.DayLocator(tz=PST))
        axt.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=PST))
    lims = [a.get_ylim() for a in fig.axes[1:]]
    lo, hi = min(l[0] for l in lims), max(l[1] for l in lims)
    for a in fig.axes[1:]:
        a.set_ylim(lo, hi)
    fig.text(0.01, 0.005, "Centred 6 h median of hourly medians, temperature-corrected to 20 C. Same y-scale on every "
             "channel panel. Water left = (weight - 1925 g dry-soil pot - 57 g probes) / water at 21:00; the moisture already in "
             "the dry soil is not measured.",
             fontsize=8, color=INK2)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130, bbox_inches="tight")
    print(f"wrote {OUT}")
    for s, _, _ in PROBES:
        hours, ch = data[s]
        print(f"sensor {s}: " + "  ".join(
            f"{n} {next(v for v in reversed(ch[n]) if v is not None) - ch[n][0]:+.3f}" for n, _, _ in CHANNELS))


if __name__ == "__main__":
    main()
