"""A provisional drying speed from ~12 h after a watering, display only, beside the WATER NOW rule's own (2026-12-17)

    python cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor 14 --raw --cache
    python MSV4/research/watering/msv4_provisional_rate_plot.py --sensor 14 [--line 20]

Writes data/sensor_logs/latest/sensor<N>_provisional_rate.png. The whole record, from the first reading.

Both speeds are in pF of soil capacitance lost per day, on the rule's own input (the watering model's spliced soil C,
depth steps carried through, the live default air Cd when the probe has none: msv4_drying_rate_plot.current_hours):
  provisional  least squares on time and tip temperature together (msv4_slope_estimator_test.slope "ols_T") over
               the trailing 36 h, growing from 6 h after the watering; drawn from 12 h. NOT used by WATER NOW.
  rule         the live rule's rate (msv4_slope_rule.slope_hourly: 24 h medians 48 h apart, / 2), drawn from 84 h
               when its reference exists, with the card's line (LEVEL x the reference) on the same axis.
No ratio is drawn before 84 h: a ratio needs the reference, and any earlier stand-in jumps when the real one arrives
(MSV4_REF_WINDOW_SWEEP_2026-12-17.md, "A preliminary 42 h line").
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_drying_rate_plot as drp  # noqa: E402
import msv4_slope_estimator_test as est  # noqa: E402
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#191919", "#666666", "#e7e7e7"
PROV, RULE, LINEC = "#257de0", "#191919", "#f47230"
SETTLE_H, WIN_H, SHOW_FROM_H = 6, 36, 12


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sensor", type=int, default=14)
    ap.add_argument("--line", type=float, default=20.0, help="the card's water-now line, percent")
    ap.add_argument("--name", default=None)
    a = ap.parse_args()
    level = rule.level_of(a.line)

    hours = drp.current_hours(a.sensor)
    m = wm.run(hours)
    n = len(hours)
    wlh = rule.water_left_hourly(m)
    cs, waterings = rule.keep_clock_through_depth(m, wlh["events"])
    ctx = m["ctx"]
    live = rule.slope_hourly(m, level=level)
    starts = {seg.start for seg in m["segments"]}
    bounds = sorted(set(waterings) | starts)
    pts = [(i, cs[i] if ctx[i] == "soil" else None, hours[i].get("tip")) for i in range(n)]

    def win(end):
        v = [cs[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= rule.SLOPE["MIN_PER_WINDOW"] else None

    t = [h["t"] for h in hours]
    prov, rl, lines, rows = [], [], [], []
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        pv, rv, r0 = [], [], None
        for i in range(i0 + SHOW_FROM_H, i1):
            age = i - i0
            r, _ = est.slope("ols_T", pts[i0 + max(SETTLE_H, age - WIN_H): i + 1])
            pv.append((t[i], r))
            if live["ratio"][i] is not None:
                a_, b_ = win(i), win(i - 48)
                rate = None if a_ is None or b_ is None else (b_ - a_) / 2
                if r0 is None and live["ratio"][i] == 1.0:
                    r0 = rate
                rv.append((t[i], rate))
            if age in (24, 48, 72, 84, 96, 120, 144) or i == i1 - 1:
                rows.append((i0, age, r, live["ratio"][i], live["state"][i]))
        prov.append(pv)
        rl.append(rv)
        if r0:
            first = next(x for x, _ in rv)
            lines.append((first, t[i1 - 1], level * r0))

    print(f"sensor {a.sensor}: cycles start " + ", ".join(f"{wm.local(t[i]):%m-%d %H:%M}"
                                                           + ("" if i in waterings else " (insertion)") for i in bounds))
    print("cycle start, hours since, provisional pF/day, rule ratio, state")
    for i0, age, r, ratio, state in rows:
        print(f"  {wm.local(t[i0]):%m-%d %H}  {age:4d} h  {'-' if r is None else f'{r:5.2f}':>6}  "
              f"{'-' if ratio is None else f'{100 * ratio:4.0f} %':>6}  {state}")

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(14, 8.5), sharex=True, gridspec_kw={"height_ratios": [2, 3]})
    fig.subplots_adjust(left=0.07, right=0.98, top=0.86, bottom=0.07, hspace=0.18)
    ax1.plot(t, [c if x == "soil" else None for c, x in zip(cs, ctx)], color=INK, lw=1.4)
    ax1.set_ylabel("soil capacitance, pF", color=INK2, fontsize=9)
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        for ax in (ax1, ax2):
            ax.axvline(t[i0], color=INK2, lw=0.9, ls=":")
            ax.axvspan(t[i0], t[min(i0 + rule.SLOPE["REF_AT_H"], i1 - 1)], color="#f1f5fb", zorder=0)
        ax1.text(t[i0], ax1.get_ylim()[1] if False else 0.98, " watering" if i0 in waterings else " in soil",
                 transform=ax1.get_xaxis_transform(), fontsize=8, color=INK2, va="top")
    for k, e in enumerate(wlh["events"]):
        if e[1] in ("depth", "contact"):
            ax1.annotate(f"{e[1]} step (spliced)", (t[e[0]], 0.08), xycoords=("data", "axes fraction"), fontsize=8,
                         color=INK2, ha="center")
    for pv in prov:
        ax2.plot([x for x, _ in pv], [y for _, y in pv], color=PROV, lw=2, zorder=3)
    for rv in rl:
        ax2.plot([x for x, _ in rv], [y for _, y in rv], color=RULE, lw=1.8, zorder=4)
    for x0, x1, y in lines:
        ax2.plot([x0, x1], [y, y], color=LINEC, lw=1.4, ls=(0, (5, 3)), zorder=2)
        ax2.text(x1, y, f"  {a.line:.0f} % line", fontsize=8, color=INK, va="center", ha="left")
    ax2.axhline(0, color=INK2, lw=0.8)
    ax2.set_ylabel("drying speed, pF lost per day", color=INK2, fontsize=9)
    if prov and prov[-1]:
        x, y = max((p for p in prov[-1][6:] if p[1] is not None), key=lambda p: p[1])
        ax2.annotate("provisional speed (36 h fit with tip temperature),\nfrom 12 h after the watering, display only",
                     (x, y), xytext=(12, 0), textcoords="offset points", fontsize=8.5, color=PROV, ha="left",
                     va="center")
    if rl and rl[-1]:
        x, y = rl[-1][-1]
        ax2.annotate("WATER NOW rule's own speed, from 84 h", (x, y), xytext=(-10, -22), textcoords="offset points",
                     fontsize=8.5, color=INK, ha="right")
    for ax in (ax1, ax2):
        drp_style(ax)
        ax.xaxis.set_major_formatter(mdates.DateFormatter("%b %d", tz=wm.local(t[0]).tzinfo))
    lo = next((i for i in range(n) if ctx[i] == "soil"), 0)
    ax2.set_xlim(t[max(0, lo - 24)], t[-1] + (t[-1] - t[0]) * 0.08)
    name = a.name or f"Sensor {a.sensor}"
    fig.suptitle(f"{name}: drying speed from 12 hours after a watering, beside the WATER NOW rule's own",
                 x=0.01, y=0.985, ha="left", fontsize=15, color=INK)
    fig.text(0.01, 0.94, "Both speeds on the rule's input: spliced soil capacitance (depth and contact steps removed). "
             "Shaded: the first 84 h of a cycle, when the rule has no reference yet and only the provisional speed "
             "exists.\nThe rule fires WATER NOW when its own speed (black) stays under the orange line for 12 h and "
             "water left is <= 25 %. The blue speed is never used for that.", fontsize=9, color=INK2, va="top")
    out = drp.OUT / f"sensor{a.sensor}_provisional_rate.png"
    fig.savefig(out, dpi=110)
    print("wrote", out)


def drp_style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)


if __name__ == "__main__":
    main()
