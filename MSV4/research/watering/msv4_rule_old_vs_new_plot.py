"""WATER NOW: the rule until 2026-12-23 (msv4_slope_rule_84h.py) against the live one (msv4_slope_rule.py), every
recorded MSV4 pot, hour by hour and causal.

    python MSV4/research/watering/msv4_rule_old_vs_new_plot.py      # table and two plots in data/sensor_logs/latest/

Old: drying speed over 48 h against a reference fixed 84 h after the watering, at or below 20 % for 12 h, water left
<= 25 %; a reminder at 14 days whatever the soil. New: speed over 24 h against the cycle's fastest so far, at or below
25 % for 72 h, water left <= 25 %; the 14-day reminder needs the same. The new settings were chosen on these cycles.
"""
from __future__ import annotations

import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule as new_rule  # noqa: E402
import msv4_slope_rule_84h as old_rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402
from msv4_slow_phase_test import RUNS, hour_of  # noqa: E402

OUT = Path(__file__).resolve().parents[3] / "data" / "sensor_logs" / "latest"
MIN_CYCLE_H = 96
OLD, NEW, INK, MUTED, GRID = "#f47230", "#257de0", "#191919", "#666666", "#e3e3e3"
ALERT = ("water now", "overdue")


def load(run):
    label, sensor, air, start, stop = run
    a, b = hour_of(start), hour_of(stop) if stop else 10 ** 9
    m = wm.run(wm._hours_from_rows([r for r in wm.cloud_hour_rows(sensor) if a <= r["hour"] < b], air))
    o, w = old_rule.slope_hourly(m), new_rule.slope_hourly(m)
    _, kept = new_rule.keep_clock_through_depth(m, new_rule.water_left_hourly(m)["events"])
    bounds = sorted(kept | {s.start for s in m["segments"]})
    out = []
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else len(m["hours"])
        if i1 - i0 < MIN_CYCLE_H:
            continue
        fire = [next((i - i0 for i in range(i0, i1) if r["state"][i] in ALERT), None) for r in (o, w)]
        out.append({"label": label, "sensor": sensor, "start": wm.local(m["hours"][i0]["t"]), "watered": i0 in kept,
                    "open": k + 1 == len(bounds) and stop is None, "hours": i1 - i0, "old": fire[0], "new": fire[1],
                    "r_old": o["ratio"][i0:i1], "r_new": w["ratio"][i0:i1], "left": w["left"][i0:i1]})
    return out


def main():
    with ProcessPoolExecutor(max_workers=4) as pool:
        cycles = [c for part in pool.map(load, RUNS) for c in part]
    d = lambda h: "   -" if h is None else f"{h / 24:4.1f}"
    for c in cycles:
        print(f"{c['label']:13s} {c['start']:%m-%d %H:%M} {'watering ' if c['watered'] else 'insertion'} "
              f"{c['hours'] / 24:5.1f} d  old {d(c['old'])}  new {d(c['new'])}{'  running' if c['open'] else ''}")
    import matplotlib
    matplotlib.use("Agg")
    matplotlib.rcParams.update({"font.family": ["Segoe UI", "DejaVu Sans"], "font.size": 11, "text.color": INK,
                                "axes.edgecolor": GRID, "xtick.color": MUTED, "ytick.color": INK})
    days_plot(cycles)
    speed_plot(cycles)


def key(c):
    return c["label"], f"{c['start']:%m-%d}"


# What is known about the soil, from the maintainer's own checks and weighings (fleet.json, the 12-23 record).
NOTE = {
    ("Hoya", "12-17"): "Bone dry to the touch on day 6. Old rule stayed silent.",
    ("Board 5 pot", "12-11"): "Bone dry to the touch on day 12.",
    ("Begonia", "10-18"): "You watered on day 9.", ("Begonia", "10-27"): "You watered on day 9.",
    ("Begonia", "11-05"): "You watered on day 9.", ("Begonia", "11-14"): "Test ended, probe pulled.",
    ("Alocasia", "11-15"): "Overwatered. Test ended, probe pulled.",
    ("Dugtrio 7 cm", "12-13"): "Surface still moist on day 10.",
    ("Dugtrio 5 cm", "12-13"): "Same pot.", ("Dugtrio 3 cm", "12-13"): "Same pot.",
    ("Board 5 pot", "12-04"): "Ended by the Dec 11 watering.",
}
ORDER = ["Hoya", "Board 5 pot", "Begonia", "Dugtrio 7 cm", "Dugtrio 5 cm", "Dugtrio 3 cm", "Alocasia"]


def days_plot(cycles):
    import matplotlib.pyplot as plt
    from matplotlib.lines import Line2D
    rows = sorted(cycles, key=lambda c: (ORDER.index(c["label"]), key(c) == ("Board 5 pot", "12-04"), c["start"]))
    fig, ax = plt.subplots(figsize=(13, 8.2))
    y, ticks, last = 0.0, [], None
    for c in rows:
        group = c["label"].split()[0]
        y += 1.0 if last in (None, group) else 1.5
        last = group
        end = c["hours"] / 24
        ax.plot([0, end], [y, y], color="#c9c9c9", lw=5, solid_capstyle="butt", zorder=1)
        if c["open"]:
            ax.plot(end, y, ">", color=MUTED, ms=8, zorder=2)
        else:
            ax.plot([end, end], [y - .3, y + .3], color=INK, lw=2.2, zorder=2)
        for name, col, mark, dy in (("old", OLD, "s", 0), ("new", NEW, "o", 0)):
            if c[name] is not None:
                x = c[name] / 24
                ax.plot(x, y + dy, mark, ms=12, color=col, mec="white", mew=2, zorder=4)
                other = c["new" if name == "old" else "old"]
                left = other is not None and c[name] < other
                ax.annotate(f"{x:.1f}", (x, y), xytext=(-11 if left else 11, 9), textcoords="offset points",
                            ha="right" if left else "left", va="center", fontsize=10, zorder=5)
        if c["old"] is None and c["new"] is None:
            ax.annotate("no alert from either", (end / 2, y), xytext=(0, 9), textcoords="offset points", ha="center",
                        va="center", fontsize=9.5, color=MUTED)
        ax.text(14.7, y, NOTE.get(key(c), "Judged overwatered; no alert wanted." if c["label"] == "Alocasia" else ""),
                va="center", fontsize=10.5, color=MUTED)
        ticks.append((y, f"{c['label']}, {c['start'].strftime('%b')} {c['start'].day}"))
    ax.axvline(14, color=OLD, ls=(0, (4, 3)), lw=1.4, zorder=0)
    ax.set_ylim(y + .8, -0.9)
    ax.text(13.9, -0.45, "Day 14: old rule alerts even in wet soil", ha="right", va="center", fontsize=10.5)
    ax.set_yticks([t[0] for t in ticks], [t[1] for t in ticks])
    ax.set_xlim(0, 20)
    ax.set_xticks(range(0, 15, 2))
    ax.set_xlabel("Days since watering or insertion", x=0.35, color=MUTED)
    ax.grid(axis="x", color=GRID, lw=.8)
    ax.set_axisbelow(True)
    ax.tick_params(length=0)
    ax.spines[:].set_visible(False)
    fig.suptitle("When each rule says WATER NOW", x=0.012, y=0.985, ha="left", fontsize=17, fontweight="bold")
    fig.legend(handles=[Line2D([], [], marker="s", ls="", ms=10, color=OLD, label="Old rule"),
                        Line2D([], [], marker="o", ls="", ms=10, color=NEW, label="New rule"),
                        Line2D([], [], marker="|", ls="", ms=13, mew=2.2, color=INK, label="Cycle ended (watered or moved)"),
                        Line2D([], [], marker=">", ls="", ms=8, color=MUTED, label="Still drying")],
               loc="upper left", bbox_to_anchor=(0.004, 0.952), ncol=4, frameon=False, handletextpad=.3)
    fig.tight_layout(rect=(0, 0, 1, 0.955))
    fig.savefig(OUT / "water_now_old_vs_new_days.png", dpi=150)
    plt.close(fig)


PANELS = [(("Hoya", "12-17"), "Hoya, Dec 17: old rule never fires"),
          (("Board 5 pot", "12-11"), "Board 5 pot, Dec 11: new rule 1.3 days sooner"),
          (("Begonia", "10-18"), "Begonia, Oct 18: new rule 1.4 days later"),
          (("Begonia", "11-05"), "Begonia, Nov 5: about the same"),
          (("Dugtrio 7 cm", "12-13"), "Dugtrio 7 cm, Dec 13: neither fires, still moist"),
          (("Alocasia", "10-30"), "Alocasia, Oct 30: neither fires, overwatered")]


def speed_plot(cycles):
    import matplotlib.pyplot as plt
    from matplotlib.lines import Line2D
    by = {key(c): c for c in cycles}
    fig, axes = plt.subplots(2, 3, figsize=(15, 8.6), sharex=True, sharey=True)
    for ax, (k, title) in zip(axes.flat, PANELS):
        c = by[k]
        for name, col, mark in (("old", OLD, "s"), ("new", NEW, "o")):
            r = c["r_" + name]
            ax.plot([i / 24 for i in range(len(r))], [None if v is None else 100 * v for v in r], color=col, lw=2)
            f = c[name]
            if f is not None:
                v = next(100 * r[i] for i in range(f, -1, -1) if r[i] is not None)
                ax.plot(f / 24, v, mark, ms=12, color=col, mec=INK, mew=1.4, zorder=5)
                other = c["new" if name == "old" else "old"]
                side = 0 if other is None else -1 if f < other else 1
                ax.text(f / 24 + 0.12 * side, -11, f"{name} {f / 24:.1f}", ha=("right", "center", "left")[side + 1],
                        va="center", fontsize=10.5)
        ax.axhline(20, color=OLD, ls=(0, (4, 3)), lw=1.3)
        ax.axhline(25, color=NEW, ls=(0, (4, 3)), lw=1.3)
        ax.set_title(title, loc="left", fontsize=12, fontweight="bold")
        ax.set_ylim(-19, 108)
        ax.set_xlim(0, 12.5)
        ax.set_xticks(range(0, 13, 2))
        ax.set_yticks(range(0, 101, 20))
        ax.grid(color=GRID, lw=.8)
        ax.set_axisbelow(True)
        ax.tick_params(length=0, labelcolor=MUTED)
        ax.spines[["top", "right", "left"]].set_visible(False)
    fig.supxlabel("Days since watering or insertion", fontsize=11, color=MUTED)
    fig.supylabel("Drying speed, % of each rule's reference speed", fontsize=11, color=MUTED)
    fig.suptitle("Why they differ: what each rule compares today's drying speed with", x=0.012, y=0.985, ha="left",
                 fontsize=17, fontweight="bold")
    fig.legend(handles=[Line2D([], [], color=OLD, lw=2, marker="s", ms=9, mec=INK, label="Old: % of the speed at day 3.5; marker = WATER NOW"),
                        Line2D([], [], color=NEW, lw=2, marker="o", ms=9, mec=INK, label="New: % of the fastest speed so far; marker = WATER NOW"),
                        Line2D([], [], color=MUTED, lw=1.3, ls=(0, (4, 3)), label="Alert line: old 20 %, new 25 %")],
               loc="upper left", bbox_to_anchor=(0.004, 0.952), ncol=3, frameon=False)
    fig.tight_layout(rect=(0.005, 0.005, 1, 0.95))
    fig.savefig(OUT / "water_now_old_vs_new_speed.png", dpi=150)
    plt.close(fig)
    for k, _ in PANELS:
        r = [v for v in by[k]["r_old"] if v is not None]
        print(k, "old ratio min/max", f"{min(r):.2f} {max(r):.2f}" if r else "none")


if __name__ == "__main__":
    main()
