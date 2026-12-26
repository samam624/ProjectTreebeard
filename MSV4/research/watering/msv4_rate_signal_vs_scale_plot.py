"""The slope rule's rate on R/C instead of C, against the scale (2026-12-15)

    python MSV4/research/watering/msv4_rate_signal_vs_scale_plot.py

Writes data/sensor_logs/latest/rate_signal_vs_scale.png and prints the per-point comparison.
Record: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md, "The rate on R/C".

Each line is a drying speed as a share of the same cycle's speed at 84 h, with the slope rule's arithmetic
(48 h change of the 24 h median, msv4_slope_rule): on soil capacitance (today's rule) and on the history curve's
temperature-corrected ln(R/C) with knocks and depth steps spliced out (msv4_new_history_curve_plot). The scale's
ratio is msv4_slope_vs_scale's (interpolated between weighings, never across a watering), drawn only where a real
weighing lies within 18 h of both window centres.
"""
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_new_history_curve_plot as hc  # noqa: E402
import msv4_slope_vs_scale as svs  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
RD_C, C_C = "#257de0", "#9c9c9c"
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "rate_signal_vs_scale.png"
PICKS = ((11, "Begonia", "10-27"), (11, "Begonia", "11-05"), (10, "Alocasia", "10-10"), (10, "Alocasia", "10-19"))
NEAR_H = 18


def ratio_of(vals, a, b, sign):
    def win(e):
        v = [q for q in vals[max(a, e - 24):e] if q is not None]
        return median(v) if len(v) >= 8 else None
    out, r0 = {}, None
    for i in range(a + 84, b):
        w1, w0 = win(i), win(i - 48)
        if w1 is None or w0 is None:
            continue
        r = sign * (w1 - w0) / 2
        if r0 is None and r > 0:
            r0 = r
        if r0:
            out[i] = r / r0
    return out


def main():
    fig, axes = plt.subplots(2, 2, figsize=(14, 8.8), sharey=True)
    fig.patch.set_facecolor("white")
    fig.subplots_adjust(left=0.07, right=0.97, top=0.82, bottom=0.08, hspace=0.42, wspace=0.08)
    cache = {}
    for ax, (s, name, pick) in zip(axes.flat, PICKS):
        if s not in cache:
            h = wm.load_hours(s, end=wm.SOIL_END[s])
            m = wm.run(h)
            wat = sorted(x.i for g in m["segments"] for x in g.waterings)
            y, lrc = hc.series(h)
            ev = hc.events(y, lrc, wat[0] + 6)
            _, ys = hc.water_left(y, ev, wat[0] + 6, 1.0)
            cs = [x["cs"] if (x["cs"] is not None and (x["open"] or 0) < 0.5) else None for x in h]
            cache[s] = (h, wat, ys, cs, *wm.pot_truth(s))
        h, wat, ys, cs, W, watt = cache[s]
        a = next(i for i in wat if wm.local(h[i]["t"]).strftime("%m-%d") == pick)
        b = next((i for i in wat if i > a), len(h))
        rc, rr = ratio_of(cs, a, b, -1), ratio_of(ys, a, b, 1)
        t0 = h[a]["t"]
        w0 = min(watt, key=lambda w: abs((w - t0).total_seconds()))
        ref, tg = None, w0 + timedelta(hours=84)
        while ref is None and tg <= w0 + timedelta(hours=108):
            ref = svs.scale_rate(W, watt, tg)
            tg += timedelta(hours=1)
        times = [w["time"] for w in W]

        def near(t):
            return any(abs((x - t).total_seconds()) <= NEAR_H * 3600 for x in times)
        sc = []
        for i in range(a + 84, b, 3):
            t = h[i]["t"]
            r = svs.scale_rate(W, watt, t)
            if r is not None and ref and near(t - timedelta(hours=60)) and near(t - timedelta(hours=12)):
                sc.append(((i - a) / 24, 100 * r / ref))
        ax.grid(True, color=GRID, lw=0.8)
        ax.set_axisbelow(True)
        for side in ("top", "right"):
            ax.spines[side].set_visible(False)
        for side in ("left", "bottom"):
            ax.spines[side].set_color(GRID)
        ax.tick_params(colors=INK2, labelsize=9)
        ax.axhline(20, color=INK, lw=1.2, ls=(0, (5, 3)), zorder=1)
        ax.text(3.6, 22, "20 % line (today's rule, on C)", fontsize=8.5, color=INK)
        ax.plot([(i - a) / 24 for i in sorted(rc)], [100 * rc[i] for i in sorted(rc)], color=C_C, lw=1.6, zorder=2)
        ax.plot([(i - a) / 24 for i in sorted(rr)], [100 * rr[i] for i in sorted(rr)], color=RD_C, lw=2.2, zorder=3)
        ax.scatter([d for d, _ in sc], [v for _, v in sc], s=22, facecolor="white", edgecolor=INK, lw=1.2, zorder=4)
        end = (b - a) / 24
        for series, label, dy in ((rr, "rate on R÷C", 6), (rc, "rate on C (today)", -6)):
            if series:
                k = max(series)
                ax.text((k - a) / 24 + 0.12, 100 * series[k] + dy, label, fontsize=8.5, color=INK, va="center")
        if sc:
            d5 = min(sc, key=lambda p: abs(p[0] - 5.0))
            ax.text(d5[0] + 0.1, d5[1] + (-13 if s == 10 else 9), "scale (plant's real use)", fontsize=8.5,
                    color=INK, va="center")
        ax.axvline(end, color="#d9d9d9", lw=1, zorder=0)
        ax.text(end, 128, "you\nwatered", fontsize=8, color=INK2, ha="center", va="top")
        ax.set_xlim(3.3, max(end + 1.6, 9.5))
        ax.set_ylim(-5, 132)
        ax.set_yticks(range(0, 121, 20))
        ax.set_yticklabels([f"{v} %" for v in range(0, 121, 20)])
        ax.set_title(f"{name}, cycle from {wm.local(t0):%b %d}", loc="left", fontsize=11, color=INK)
        if ax in axes[:, 0]:
            ax.set_ylabel("drying speed, % of day-3.5 speed", color=INK2, fontsize=10)
        if ax in axes[1]:
            ax.set_xlabel("days since watering", color=INK2, fontsize=10)
    fig.suptitle("The slope rule's rate on R÷C vs on C, against the plant's real water use", x=0.01, y=0.985,
                 ha="left", fontsize=15, color=INK)
    fig.text(0.01, 0.94,
             "Same arithmetic as the live rule (48 h change of the 24 h median, over the speed at 84 h). Blue: on the "
             "history curve's temperature-corrected R÷C. Grey: on soil capacitance, as today.\n"
             "Open circles: the scale, interpolated between weighings and shown only where a weighing lies within 18 h. "
             "Alocasia 10-19: the bump at days 6-8 is in the weighings.\n"
             "Median gap to the scale over all 72 weighed points: rate on C 0.27, on R÷C 0.15, on R alone 0.13.",
             fontsize=9.5, color=INK2, va="top")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=110)
    print(OUT)


if __name__ == "__main__":
    main()
