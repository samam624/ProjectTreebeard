"""Where the slope rule's 20 % line sits on each plant, and where you actually watered. One picture (2026-12-15)

    python MSV4/research/watering/msv4_slope_threshold_plot.py

Writes data/sensor_logs/latest/slope_threshold_by_plant.png. Same soil records as msv4_watering_model.py
(sensor 11 Begonia, sensor 10 Alocasia, October-November 2026, scale-weighed).

Every y value is a drying speed as a percent of that cycle's day-3.5 speed, so all panels share one axis:
  probe  the live rule's ratio (msv4_slope_rule.slope_hourly, no level gate, no backstop): the 48 h fall of
         the 24 h median soil capacitance, over the reference speed taken at 84 h. Exactly what the card uses.
  scale  msv4_slope_vs_scale.py's scale ratio: (W at t-60 h - W at t-12 h) / 2, the centres of the probe's
         median windows, over the same rate at 84 h (or the first hour within 24 h the weighings cover).
         Weights interpolated between weighings, never across a watering; sampled every 3 h, and drawn only
         where a real weighing lies within 18 h of both window centres (no long straight-line bridges).
         A ratio of 1 means the pot is losing water as fast as on day 2-3.
The 20 % line is the value chosen on 2026-12-08 ("15-20 %"); nothing here fitted it.
Record: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md.
"""
import sys
from datetime import timedelta
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402
import msv4_slope_vs_scale as svs  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
PLANT_C = {11: "#257de0", 10: "#f47230"}     # categorical slots 1-2, validated (light)
LINE_C = "#1f1f1f"
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "slope_threshold_by_plant.png"
POTS = ((11, "Begonia (sensor 11)", "healthy all season", "10-27"),
        (10, "Alocasia (sensor 10)", "overwatered (leaves weeping)", "10-19"))
NO_ALERT = {**sr.SLOPE, "LEVEL": -9, "BACKSTOP_H": 10**6}
THRESH = 0.2
HOLD_H = 12
NEAR_H = 18   # a scale sample is drawn only if a real weighing lies within 18 h of each window centre


def cycles(s):
    hours = wm.load_hours(s, end=wm.SOIL_END[s])
    m = wm.run(hours)
    ratio = sr.slope_hourly(m, NO_ALERT)["ratio"]
    idx = sorted(x.i for g in m["segments"] for x in g.waterings)
    W, wat = wm.pot_truth(s)
    out = []
    for a, b in zip(idx, idx[1:] + [len(hours)]):
        t0 = hours[a]["t"]
        pts = [((i - a) / 24, ratio[i]) for i in range(a, b) if ratio[i] is not None]
        last = sorted(r for r in ratio[max(a, b - 12):b] if r is not None)
        fire, run = None, 0
        for i in range(a + sr.SLOPE["REF_AT_H"], b):
            run = run + 1 if ratio[i] is not None and ratio[i] <= THRESH else 0
            if run >= HOLD_H:
                fire = (i - a) / 24
                break
        out.append(dict(t0=t0, days=(b - a) / 24, probe=pts, at_water=last[len(last) // 2] if last else None,
                        fire=fire, scale=scale_ratio(W, wat, t0, hours[b - 1]["t"])))
    return out


def scale_ratio(W, wat, t0, t1):
    """msv4_slope_vs_scale.py's scale ratio, every 3 h through the cycle (its reference rule included)."""
    h = timedelta(hours=1)
    ref, tg = None, t0 + sr.SLOPE["REF_AT_H"] * h
    while ref is None and tg <= t0 + (sr.SLOPE["REF_AT_H"] + 24) * h:
        ref = svs.scale_rate(W, wat, tg)
        tg += h
    if not ref or ref <= 0:
        return []
    times = [w["time"] for w in W]

    def near(t):
        return any(abs((x - t).total_seconds()) <= NEAR_H * 3600 for x in times)
    out, t = [], t0 + sr.SLOPE["REF_AT_H"] * h
    while t <= t1:
        r = svs.scale_rate(W, wat, t)
        if r is not None and near(t - 60 * h) and near(t - 12 * h):
            out.append(((t - t0).total_seconds() / 86400, r / ref))
        t += 3 * h
    return out


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=9)
    ax.set_xlim(0, 12.3)
    ax.set_ylim(-5, 125)
    ax.set_yticks(range(0, 101, 20))
    ax.set_yticklabels([f"{v} %" for v in range(0, 101, 20)])


def line20(ax, label=True):
    ax.axhline(THRESH * 100, color=LINE_C, lw=1.4, ls=(0, (5, 3)), zorder=2)
    if label:
        ax.text(0.1, THRESH * 100 + 2, "20 % line (WATER NOW)", ha="left", va="bottom", fontsize=9, color=INK)


def main():
    data = {s: cycles(s) for s, *_ in POTS}
    fig, axes = plt.subplots(2, 3, figsize=(16, 9.4), gridspec_kw=dict(width_ratios=[1, 1, 0.62]))
    fig.patch.set_facecolor("white")
    fig.subplots_adjust(left=0.055, right=0.985, top=0.83, bottom=0.075, hspace=0.5, wspace=0.22)

    # Row 1: one cycle up close per plant, probe against the scale (same arithmetic, same axis)
    for col, (s, name, health, pick) in enumerate(POTS):
        c = next(c for c in data[s] if wm.local(c["t0"]).strftime("%m-%d") == pick)
        ax = axes[0][col]
        style(ax)
        ax.axvspan(0, sr.SLOPE["REF_AT_H"] / 24, color="#f3f3f3", zorder=0)
        ax.text(sr.SLOPE["REF_AT_H"] / 48, 112, "learning the\nday-3.5 speed\n(card shows 100 %)", ha="center",
                va="center", fontsize=8.5, color=INK2)
        line20(ax)
        ax.plot([d for d, _ in c["probe"]], [100 * r for _, r in c["probe"]], color=PLANT_C[s], lw=2, zorder=3)
        sp = c["scale"]
        seg = []
        for k, p in enumerate(sp):
            if seg and p[0] - seg[-1][0] > 0.2:
                ax.plot([d for d, _ in seg], [100 * r for _, r in seg], color=INK, lw=1.6, ls=(0, (1, 1.6)), zorder=3)
                seg = []
            seg.append(p)
        if seg:
            ax.plot([d for d, _ in seg], [100 * r for _, r in seg], color=INK, lw=1.6, ls=(0, (1, 1.6)), zorder=3)
        # the scale's value at the probe's 20 % hour, else at your watering: only where a sample lies within 0.15 d
        mark = c["fire"] if c["fire"] is not None else c["days"]
        near = [p for p in sp if abs(p[0] - mark) <= 0.15]
        if near:
            q = min(near, key=lambda p: abs(p[0] - mark))
            when = "at the 20 % hour" if c["fire"] is not None else "when you watered"
            ax.scatter([q[0]], [100 * q[1]], s=46, color="white", edgecolor=INK, lw=1.5, zorder=5)
            ax.annotate(f"{when}, the plant was\nstill using {100 * q[1]:.0f} % of its early water",
                        (q[0], 100 * q[1]), xytext=(-14, 22), textcoords="offset points", ha="right",
                        fontsize=8.5, color=INK, arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8),
                        bbox=dict(boxstyle="square,pad=0.15", fc="white", ec="none"))
        if c["fire"] is not None:
            ax.axvline(c["fire"], color=INK2, lw=0.8, zorder=1)
            ax.text(c["fire"] + 0.1, 98, f"20 % would fire\nday {c['fire']:.1f}", fontsize=8.5, color=INK2, va="top")
        ax.annotate("you watered", (c["days"], 100 * c["at_water"]), xytext=(4, -30 if c["at_water"] < 0.25 else -52), textcoords="offset points",
                    ha="center", fontsize=8.5, color=INK, arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8))
        ax.scatter([c["days"]], [100 * c["at_water"]], s=70, color=PLANT_C[s], edgecolor="white", lw=2, zorder=5)
        # direct labels near the right end
        if sp:
            ax.text(sp[-1][0] + 0.25, 100 * sp[-1][1] + 6, "scale\n(real water use)", fontsize=9, color=INK,
                    va="bottom")
        lp = next(p for p in c["probe"] if p[0] >= 4.7)
        ax.text(lp[0] - 0.25, 100 * lp[1] - 4, "probe", fontsize=9, color=INK, va="top", ha="right")
        ax.set_title(f"{name}, cycle from {wm.local(c['t0']):%b %d}: probe vs scale", loc="left", fontsize=10.5,
                     color=INK)
        if col == 0:
            ax.set_ylabel("drying speed, % of its day-3.5 speed", color=INK2, fontsize=10)

    # Row 2: every cycle per plant, where you watered
    for col, (s, name, health, _) in enumerate(POTS):
        ax = axes[1][col]
        style(ax)
        line20(ax)
        for c in data[s]:
            ax.plot([d for d, _ in c["probe"]], [100 * r for _, r in c["probe"]], color=PLANT_C[s], lw=1.3,
                    alpha=0.55, zorder=3)
            if c["at_water"] is not None:
                ax.scatter([c["days"]], [100 * c["at_water"]], s=60, color=PLANT_C[s], edgecolor="white", lw=2,
                           zorder=5)
        ax.set_title(f"{name}, {health}: all {len(data[s])} cycles", loc="left", fontsize=10.5, color=INK)
        ax.text(0.1, 112, "dot = where you watered", fontsize=9, color=INK2, va="center")
        ax.set_xlabel("days since watering", color=INK2, fontsize=10)
        if col == 0:
            ax.set_ylabel("probe drying speed, % of day-3.5 speed", color=INK2, fontsize=10)
    axes[0][0].set_xlabel("days since watering", color=INK2, fontsize=10)
    axes[0][1].set_xlabel("days since watering", color=INK2, fontsize=10)

    # Column 3, bottom: the probe ratio at each watering, both plants on one line
    ax = axes[1][2]
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    ax.spines["left"].set_color(GRID)
    ax.spines["bottom"].set_color(GRID)
    ax.grid(True, axis="y", color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    ax.axhline(THRESH * 100, color=LINE_C, lw=1.4, ls=(0, (5, 3)))
    for x, (s, name, health, _) in enumerate(POTS):
        vals = [c["at_water"] for c in data[s] if c["at_water"] is not None]
        offs = [(-0.12 + 0.06 * (k % 5)) for k in range(len(vals))]
        ax.scatter([x + o for o in offs], [100 * v for v in vals], s=60, color=PLANT_C[s], edgecolor="white", lw=2,
                   zorder=4)
        lo, hi = min(vals), max(vals)
        ax.text(x, 100 * hi + 6, f"{100 * lo:.0f}-{100 * hi:.0f} %", ha="center", fontsize=9.5, color=INK)
    ax.set_xticks([0, 1])
    ax.set_xticklabels(["Begonia\nhealthy", "Alocasia\noverwatered"], fontsize=9.5, color=INK)
    ax.set_xlim(-0.6, 1.6)
    ax.set_ylim(-5, 125)
    ax.set_yticks(range(0, 101, 20))
    ax.set_yticklabels([f"{v} %" for v in range(0, 101, 20)])
    ax.tick_params(colors=INK2, labelsize=9)
    ax.set_title("Probe speed when you watered", loc="left", fontsize=10.5, color=INK)

    # Column 3, top: how to read it
    ax = axes[0][2]
    ax.axis("off")
    ax.text(0.0, 1.0,
            "How to read it\n\n"
            "Every line is drying speed as a % of\n"
            "the same cycle's speed on day 3.5.\n"
            "100 % = drying as fast as day 2-3.\n\n"
            "Colored line: the probe (what the card\n"
            "uses). Dotted black: your scale, the\n"
            "plant's real water use, same arithmetic.\n\n"
            "Top row: the probe slows down much\n"
            "faster than the pot does. When the\n"
            "Begonia's probe hit 20 %, the plant\n"
            "was still drinking at about half its\n"
            "early speed (FAO-56: mild stress).\n\n"
            "Bottom row: the healthy Begonia was\n"
            "watered BELOW the line; the Alocasia,\n"
            "which was overwatered, was watered\n"
            "well ABOVE it, and its probe rarely\n"
            "reached 20 % at all.",
            transform=ax.transAxes, fontsize=10, color=INK, va="top", linespacing=1.25)

    fig.suptitle("Where the 20 % comes from, and why one number may not fit every plant", x=0.01, y=0.985,
                 ha="left", fontsize=15, color=INK)
    fig.text(0.01, 0.935,
             "The 20 % was chosen by hand on 2026-12-08 (\"15-20 %\"), not fitted. It is the probe's drying speed "
             "falling to one fifth of its day-3.5 speed, held 12 h.\n"
             "Measured: probe soil capacitance and scale weighings, October-November 2026. "
             "Scale speeds are interpolated between weighings inside one cycle only.",
             fontsize=9.5, color=INK2, va="top")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=110)
    print(OUT)
    for s, name, *_ in POTS:
        for c in data[s]:
            sc = c["scale"]
            print(f"{name:22s} {wm.local(c['t0']):%m-%d} {c['days']:4.1f} d  probe at water "
                  f"{c['at_water'] if c['at_water'] is None else round(c['at_water'], 3)}  20% fires "
                  f"{c['fire'] and round(c['fire'], 1)}  scale pts {[(round(d, 1), round(r, 2)) for d, r in sc]}")


if __name__ == "__main__":
    main()
