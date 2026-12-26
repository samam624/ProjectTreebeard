"""Is the probe's drying rate a proxy for the pot's real water loss? One picture (2026-12-14)

    python MSV4/research/watering/msv4_probe_vs_scale_rate_plot.py

Writes data/sensor_logs/latest/probe_vs_scale_rate.png. Same records as msv4_probe_gain_vs_scale.py.

Both lines are in grams per day so they share one axis:
  scale  the pot's weight loss between consecutive weighings (at least 12 h apart, no watering between),
         drawn at the middle of each pair. Measured; nothing interpolated.
  probe  the fall in soil capacitance over 24 h (6 h medians, the drying-rate plot's view), divided by the
         pot's SETTLED gain: the median pF per gram from day 5 on, in weighed 48 h windows
         (msv4_probe_gain_vs_scale.py). That conversion is the one assumption in the figure.
Where the probe line lies on the scale dots, the probe is a proxy for the pot. Where it runs above them, each
gram the pot lost moved the probe more than the settled gain says (the day 3-5 knee).
Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Probe gain per gram through a drydown".
"""
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_probe_gain_vs_scale as pg  # noqa: E402
import msv4_watering_model as m  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
SCALE_C, PROBE_C = "#257de0", "#f47230"       # categorical slots 1-2, validated (light)
OUT = m.ROOT / "data" / "sensor_logs" / "latest" / "probe_vs_scale_rate.png"
POTS = ((11, "Begonia (sensor 11), small pot", ("10-27", "11-05")),
        (10, "Alocasia (sensor 10), large pot", ("10-10", "10-19", "10-30")))
MIN_PAIR_H = 12


def settled_gain(hours, W, wat, cycles):
    g = []
    for w0, w1 in cycles:
        g += [v for d, v in pg.gain_series(hours, W, wat, w0, w1) if d >= 5.0]
    return median(g)


def scale_points(W, wat, w0, w1):
    pts = sorted((w for w in W if w0 < w["time"] < w1), key=lambda w: w["time"])
    out, a = [], None
    for b in pts:
        if a is None:
            a = b
            continue
        span = (b["time"] - a["time"]).total_seconds() / 3600
        if span < MIN_PAIR_H:
            continue
        mid = a["time"] + (b["time"] - a["time"]) / 2
        out.append(((mid - w0).total_seconds() / 86400, (a["grams"] - b["grams"]) / span * 24))
        a = b
    return out


def probe_points(hours, w0, w1, gain):
    out, t = [], w0 + timedelta(hours=30)
    while t <= w1 - timedelta(hours=1):
        a, b = _block(hours, t), _block(hours, t - timedelta(hours=24))
        if a is not None and b is not None:
            out.append(((t - w0).total_seconds() / 86400, (b - a) / gain))
        t += timedelta(hours=1)
    return out


def _block(hours, t):
    v = [h["cs"] for h in hours if t - timedelta(hours=6) <= h["t"] < t and h["cs"] is not None and (h["open"] or 0) < 0.5]
    return median(v) if len(v) >= 4 else None


def main():
    fig, axes = plt.subplots(2, 3, figsize=(15, 8.6), sharex=True)
    fig.patch.set_facecolor("white")
    fig.subplots_adjust(left=0.06, right=0.97, top=0.83, bottom=0.08, hspace=0.62, wspace=0.2)
    row_titles = []
    for row, (s, title, picks) in enumerate(POTS):
        hours = m.load_hours(s, end=m.SOIL_END[s].astimezone(m.timezone.utc))
        W, wat = m.pot_truth(s)
        bounds = list(zip(wat, wat[1:] + [m.SOIL_END[s]]))
        cycles = [(a, b) for a, b in bounds if m.local(a).strftime("%m-%d") in picks]
        gain = settled_gain(hours, W, wat, cycles)
        ymax = 0
        data = []
        for w0, w1 in cycles:
            sp, pp = scale_points(W, wat, w0, w1), probe_points(hours, w0, w1, gain)
            data.append((w0, w1, sp, pp))
            ymax = max([ymax] + [v for _, v in sp])
        top = ymax * 1.6
        for col in range(3):
            ax = axes[row][col]
            if col >= len(data):
                ax.axis("off")
                continue
            w0, w1, sp, pp = data[col]
            ax.axvspan(3, 5, color="#f3f3f3", zorder=0)
            ax.plot([d for d, _ in pp], [min(v, top * 0.98) for _, v in pp], color=PROBE_C, lw=2, zorder=3)
            ax.plot([d for d, _ in sp], [v for _, v in sp], color=SCALE_C, lw=1.2, zorder=2)
            ax.scatter([d for d, _ in sp], [v for _, v in sp], s=34, color=SCALE_C, edgecolor="white", lw=1.5, zorder=4)
            clipped = [d for d, v in pp if v >= top * 0.98]
            if clipped:
                ax.annotate(f"probe off the top here\n(up to {max(v for _, v in pp):.0f} g/day)",
                            (clipped[len(clipped) // 2], top * 0.98), xytext=(0, -34), textcoords="offset points",
                            ha="left", fontsize=8.5, color=INK2, arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8))
            # direct labels at the right end of each line, pushed apart when the ends are close
            if pp and sp:
                yp, ys = min(pp[-1][1], top * 0.98), sp[-1][1]
                gap = top * 0.07
                if abs(yp - ys) < gap:
                    mid = (yp + ys) / 2
                    yp, ys = (mid + gap / 2, mid - gap / 2) if yp >= ys else (mid - gap / 2, mid + gap / 2)
                x = max(pp[-1][0], sp[-1][0]) + 0.2
                ax.text(x, yp, "probe", color=INK, fontsize=9, va="center")
                ax.text(x, ys, "scale", color=INK, fontsize=9, va="center")
            ax.set_ylim(min([0] + [v for _, v in sp]) - top * 0.04, top)
            ax.axhline(0, color=INK2, lw=0.8, zorder=1)
            ax.set_xlim(0, 12.5)
            ax.set_title(f"cycle from {m.local(w0):%b %d}  ({(w1 - w0).total_seconds() / 86400:.1f} days)",
                         loc="left", fontsize=10.5, color=INK)
            ax.grid(True, color=GRID, lw=0.8)
            ax.set_axisbelow(True)
            for side in ("top", "right"):
                ax.spines[side].set_visible(False)
            for side in ("left", "bottom"):
                ax.spines[side].set_color(GRID)
            ax.tick_params(colors=INK2, labelsize=9)
            if col == 0:
                ax.set_ylabel("water lost, grams per day", color=INK2, fontsize=10)
                row_titles.append((ax, f"{title}: probe converted at {gain:.3f} pF per gram (its settled value from day 5)"))
            if col == 0:
                ax.text(4, top * 0.02, "day 3-5", ha="center", va="bottom", fontsize=8.5, color=INK2)
            if row == 1:
                ax.set_xlabel("days since watering", color=INK2, fontsize=10)
    axes[0][2].text(0.02, 0.92, "How to read it\n\n"
                    "Blue dots: what the pot really lost,\nfrom your scale, between weighings.\n\n"
                    "Orange: what the probe's drop says\nthe pot lost.\n\n"
                    "Orange ON the blue dots: the probe is\na good stand-in for the pot.\n"
                    "Orange ABOVE them: the probe is\nexaggerating the drying (early days).",
                    transform=axes[0][2].transAxes, fontsize=10, color=INK, va="top")
    fig.suptitle("Is the probe's drying rate a stand-in for the pot's real water loss?", x=0.01, y=0.985, ha="left",
                 fontsize=15, color=INK)
    fig.text(0.01, 0.94, "Measured: scale weighings and probe soil capacitance, October-November 2026. "
             "One assumption: the probe is converted to grams with each pot's settled pF per gram.",
             fontsize=9.5, color=INK2)
    for ax, text in row_titles:
        box = ax.get_position()
        fig.text(box.x0, box.y1 + 0.045, text, fontsize=11.5, color=INK, fontweight="bold")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=110)
    print(OUT)


if __name__ == "__main__":
    main()
