"""Full replay of the proposed WATER NOW rule: ln(R/C) drying speed over its running peak (2026-12-17)

    python MSV4/research/watering/msv4_peak_ref_replay.py [--line 45]

Design (MSV4_SLOPE_ESTIMATORS_24H_LOCK_2026-12-17.md, "running-peak reference"), causal, hour by hour:
  signal     the water-left curve's ln(R/C) with depth / contact steps spliced out (msv4_slope_rule.water_left_hourly)
  speed      least squares on time AND tip temperature together, over the trailing 36 h (growing from 6 h after
             the watering); ln units per day, positive = drying
  reference  the fastest speed seen from 24 h to 84 h after the watering; ratio = speed / reference, from 24 h
  trigger    ratio <= LINE for 12 consecutive hours, and the water-left hold; 14-day backstop
  hold       three variants: none; live (fixed span 4.25, <= 25 %); learned span (msv4_per_watering_span, <= 25 %,
             fixed span until a span has been learned). The plots use the fixed span: the learned span is anchored at
             the user's watering points, and on the overwatered Alocasia it let WATER NOW fire in wet soil (12-17).
Compared with the live rule (msv4_slope_rule.slope_hourly, soil C, 84 h reference, 20 % line), the maintainer's real
waterings and the scale (whole-day weighing intervals, >= 20 h; scale ratio = interval rate / the fastest interval
starting by 84 h, the same peak logic).

Writes data/sensor_logs/latest/peak_ref_replay_cycles.png and peak_ref_replay_season.png.
Sensors 11 (Begonia) and 10 (Alocasia), up to SOIL_END (2026-11-20).
"""
from __future__ import annotations

import sys
from datetime import timedelta
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_per_watering_span as span  # noqa: E402
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

import msv4_slope_estimator_test as est  # noqa: E402  (slope(): least squares on time + tip)

LINE = next((float(sys.argv[k + 1]) / 100 for k, a in enumerate(sys.argv) if a == "--line"), 0.45)
SWEEP = [0.30, 0.35, 0.40, 0.45, 0.50, 0.55, 0.60]
SETTLE_H, WIN_H, REF_FROM_H, REF_TO_H, HOLD_H = 6, 36, 24, 84, 12
BACKSTOP_H = rule.SLOPE["BACKSTOP_H"]
HOLD_LEFT = rule.SLOPE["HOLD_LEFT"]
NAMES = {11: "Begonia", 10: "Alocasia"}
OUT = wm.ROOT / "data" / "sensor_logs" / "latest"
INK, INK2, GRID = "#191919", "#666666", "#e7e7e7"
NEW, LIVE, SCALE = "#257de0", "#9c9c9c", "#191919"
PST = wm.timezone(timedelta(hours=-8))


def spliced_lnrc(wlh, starts, n):
    """ln(R/C) (temperature-corrected at 0.033, which the fit's own temperature term absorbs) with depth / contact steps
    removed: hours k and k+1 of every classified step are dropped, later hours shifted back by the step."""
    y, ev = wlh["y"], {k: (kind, dy) for k, kind, dy in wlh["events"]}
    out, shift = [None] * n, 0.0
    drop = set()
    for i in range(n):
        if i in starts:
            shift = 0.0
        if i in ev:
            drop |= {i, i + 1}
            if ev[i][0] != "wetter":
                shift += ev[i][1]
        if y[i] is not None and i not in drop:
            out[i] = y[i] - shift
    return out


def analyse(s):
    hours, learned, fixed, _, _, _, _ = span.analyse(s)
    m = wm.run(hours)
    n = len(hours)
    wlh = rule.water_left_hourly(m)
    _, waterings = rule.keep_clock_through_depth(m, wlh["events"])
    starts = {seg.start for seg in m["segments"]}
    z = spliced_lnrc(wlh, starts, n)
    pts = [(i, None if z[i] is None else -z[i], hours[i].get("tip")) for i in range(n)]   # slope() wants "falls"
    live = rule.slope_hourly(m)
    bounds = sorted(set(waterings) | starts)
    W, wat = wm.pot_truth(s)
    cycles = []
    for k, i0 in enumerate(bounds):
        if i0 not in waterings:
            continue
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        speed, peak, ratio = {}, None, {}
        for h in range(REF_FROM_H, i1 - i0):
            r, _ = est.slope("ols_T", pts[i0 + max(SETTLE_H, h - WIN_H): i0 + h + 1])
            if r is None:
                continue
            speed[h] = r
            if h <= REF_TO_H and r > 0:
                peak = r if peak is None else max(peak, r)
            if peak:
                ratio[h] = r / peak
        live_alert = next((i - i0 for i in range(i0, i1) if live["state"][i] == "water now"), None)
        live_ratio = {i - i0: live["ratio"][i] for i in range(i0, i1) if live["ratio"][i] is not None}
        # scale, whole-day intervals, matched to the probe's watering
        t0 = hours[i0]["t"]
        w0 = min(wat, key=lambda w: abs((w - t0).total_seconds()))
        sc = []
        if abs((w0 - t0).total_seconds()) <= 3 * 3600:
            nxt = next((w for w in wat if w > w0), wm.SOIL_END[s])
            ws = sorted(((w["time"] - t0).total_seconds() / 3600, w["grams"]) for w in W
                        if w0 + timedelta(hours=SETTLE_H) <= w["time"] < nxt)
            ivs, a = [], 0
            while a < len(ws):
                b = next((j for j in range(a + 1, len(ws)) if ws[j][0] - ws[a][0] >= 20), None)
                if b is None:
                    break
                ivs.append((ws[a][0], ws[b][0], (ws[a][1] - ws[b][1]) / (ws[b][0] - ws[a][0]) * 24))
                a = b
            ref = None
            for a_h, b_h, g in ivs:
                if a_h <= REF_TO_H and g > 0:
                    ref = g if ref is None else max(ref, g)
                if ref:
                    sc.append((a_h, b_h, g / ref))
        cycles.append({"s": s, "i0": i0, "i1": i1, "t0": t0, "n": i1 - i0, "speed": speed, "ratio": ratio,
                       "pulled": k + 1 >= len(bounds),     # the record ends (probe pulled 11-20), not a watering
                       "live_alert": live_alert, "live_ratio": live_ratio, "scale": sc,
                       "left_fixed": [live["left"][i] for i in range(i0, i1)],
                       "left_learned": [learned[i] if learned[i] is not None else fixed[i] for i in range(i0, i1)]})
    return {"s": s, "hours": hours, "cycles": cycles, "learned": learned, "fixed": fixed, "live": live,
            "waterings": [hours[c["i0"]]["t"] for c in cycles]}


def alert(c, line, hold):
    run = 0
    for h in range(REF_FROM_H, c["n"]):
        v = c["ratio"].get(h)
        run = run + 1 if (v is not None and v <= line) else 0
        left = None if hold == "none" else (c["left_fixed"] if hold == "live" else c["left_learned"])[h]
        if run >= HOLD_H and (left is None or left <= HOLD_LEFT):
            return h
        if h >= BACKSTOP_H:
            return h
    return None


def scale_at(c, h):
    return next((r for a, b, r in c["scale"] if a <= h <= b), None)


def report(data):
    print("Per cycle: hours from watering. 'watered' = the next real watering. Scale ratio at the alert in ().")
    for hold in ("none", "live", "learned"):
        print(f"\n=== hold: {hold}")
        print("  line  " + "  ".join(f"{NAMES[c['s']][:3]} {c['t0'].astimezone(PST):%m-%d}" for d in data for c in d["cycles"]))
        print("  watered " + "  ".join((f"pull {c['n']}" if c["pulled"] else f"{c['n']}").rjust(9)
                                       for d in data for c in d["cycles"]))
        cells = []
        for d in data:
            for c in d["cycles"]:
                a = c["live_alert"]
                sr = None if a is None else scale_at(c, a)
                cells.append(f"{'-':>9}" if a is None else f"{a:>4}{'' if sr is None else f'({100 * sr:.0f})':>5}")
        print("  live    " + "  ".join(cells))
        for line in SWEEP:
            cells, fired, early = [], 0, 0
            for d in data:
                for c in d["cycles"]:
                    a = alert(c, line, hold)
                    if a is None:
                        cells.append(f"{'-':>9}")
                        continue
                    fired += 1
                    sr = scale_at(c, a)
                    cells.append(f"{a:>4}{'' if sr is None else f'({100 * sr:.0f})':>5}")
            print(f"  {100 * line:4.0f} %  " + "  ".join(cells) + f"   fired {fired}/9")
    print("\n=== Ratio in the last 12 h before each real watering (new rule; live rule on C)")
    for d in data:
        for c in d["cycles"]:
            late = [v for h, v in c["ratio"].items() if h >= c["n"] - 12]
            lv = [v for h, v in c["live_ratio"].items() if h >= c["n"] - 12]
            pk = max((h for h in c["speed"] if h <= REF_TO_H and c["speed"][h] > 0), key=lambda h: c["speed"][h],
                     default=None)
            med = lambda v: sorted(v)[len(v) // 2] if v else None
            fmt = lambda v: "-" if v is None else f"{100 * v:.0f} %"
            print(f"  {NAMES[d['s']]:8} {c['t0'].astimezone(PST):%m-%d}  new {fmt(med(late)):>6}  (peak at {pk} h)   "
                  f"live {fmt(med(lv)):>6}")


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)


def plot_cycles(data, hold="live"):
    cyc = [c for d in data for c in d["cycles"]]
    fig, axes = plt.subplots(3, 3, figsize=(15, 11.5), sharey=True)
    fig.subplots_adjust(left=0.06, right=0.98, top=0.84, bottom=0.06, hspace=0.55, wspace=0.08)
    for ax, c in zip(axes.flat, cyc):
        style(ax)
        hs = sorted(c["ratio"])
        ax.plot([h / 24 for h in hs], [100 * min(c["ratio"][h], 1.3) for h in hs], color=NEW, lw=2, zorder=3)
        lh = sorted(c["live_ratio"])
        ax.plot([h / 24 for h in lh], [100 * min(c["live_ratio"][h], 1.3) for h in lh], color=LIVE, lw=1.6, zorder=2)
        for a, b, r in c["scale"]:
            ax.plot([a / 24, b / 24], [100 * r] * 2, color=SCALE, lw=2.2, solid_capstyle="round", zorder=4)
        ax.axhline(100 * LINE, color=NEW, lw=1, ls=(0, (5, 3)), zorder=1)
        ax.axhline(20, color=LIVE, lw=1, ls=(0, (5, 3)), zorder=1)
        ax.axvline(c["n"] / 24, color=INK2, lw=1, zorder=1)
        ax.axvspan(0, REF_FROM_H / 24, color="#f3f3f3", zorder=0)
        a_new = alert(c, LINE, hold)
        if a_new is not None:
            ax.plot(a_new / 24, 100 * c["ratio"].get(a_new, LINE), "v", ms=11, color=NEW, mec="white", mew=2, zorder=6)
        if c["live_alert"] is not None:
            ax.plot(c["live_alert"] / 24, 100 * min(c["live_ratio"].get(c["live_alert"], 0.2), 1.3), "v", ms=11,
                    color=LIVE, mec="white", mew=2, zorder=5)
        ax.text(c["n"] / 24, 128, "probe pulled" if c["pulled"] else "watered", fontsize=8, color=INK2, ha="right", va="top", rotation=90)
        ax.set_xlim(0, max(c["n"] / 24 + 0.3, 6))
        ax.set_ylim(-5, 132)
        ax.set_yticks(range(0, 121, 20))
        ax.set_yticklabels([f"{v} %" for v in range(0, 121, 20)])
        lead = lambda a: "no alert" if a is None else f"day {a / 24:.1f}"
        ax.set_title(f"{NAMES[c['s']]}, watered {c['t0'].astimezone(PST):%b %d}\n"
                     f"WATER NOW: proposed {lead(a_new)}, live {lead(c['live_alert'])}", loc="left", fontsize=9.5,
                     color=INK)
        if ax in axes[:, 0]:
            ax.set_ylabel("drying speed, % of reference", color=INK2, fontsize=9)
        if ax in axes[-1]:
            ax.set_xlabel("days since watering", color=INK2, fontsize=9)
    fig.suptitle("Proposed WATER NOW rule vs the live rule, every watered cycle of the two weighed pots", x=0.01,
                 y=0.985, ha="left", fontsize=15, color=INK)
    fig.text(0.01, 0.945,
             f"Blue: proposed. ln(R/C) speed (36 h fit with tip temperature) over the fastest speed seen from day 1 "
             f"to day 3.5. Starts at day 1. Line {100 * LINE:.0f} % (dashed blue), 12 h hold,\n"
             "water left <= 25 % on the fixed span. Grey: live. Soil C, 84 h reference, line 20 % (dashed grey).\n"
             "Triangles: WATER NOW. Black bars: the scale, each whole-day weighing interval's grams/day\n"
             "over the fastest interval starting by day 3.5 (the same peak logic). Shaded: the first day, before any ratio "
             "exists. Values above 130 % drawn at 130 %.", fontsize=9, color=INK2, va="top")
    p = OUT / "peak_ref_replay_cycles.png"
    fig.savefig(p, dpi=110)
    return p


def plot_season(data, hold="live"):
    fig, axes = plt.subplots(4, 1, figsize=(15, 12), gridspec_kw={"height_ratios": [3, 2, 3, 2]})
    fig.subplots_adjust(left=0.06, right=0.98, top=0.9, bottom=0.05, hspace=0.45)
    for k, d in enumerate(data):
        ax, ax2 = axes[2 * k], axes[2 * k + 1]
        hours = d["hours"]
        t = [h["t"] for h in hours]
        for c in d["cycles"]:
            hs = sorted(c["ratio"])
            ax.plot([t[c["i0"] + h] for h in hs], [100 * min(c["ratio"][h], 1.3) for h in hs], color=NEW, lw=1.8,
                    zorder=3)
            lh = sorted(c["live_ratio"])
            ax.plot([t[c["i0"] + h] for h in lh], [100 * min(c["live_ratio"][h], 1.3) for h in lh], color=LIVE,
                    lw=1.4, zorder=2)
            for a_h, b_h, r in c["scale"]:
                ax.plot([c["t0"] + timedelta(hours=a_h), c["t0"] + timedelta(hours=b_h)], [100 * r] * 2, color=SCALE,
                        lw=2.2, zorder=4)
            a = alert(c, LINE, hold)
            if a is not None:
                ax.plot(t[c["i0"] + a], 100 * c["ratio"].get(a, LINE), "v", ms=10, color=NEW, mec="white", mew=2,
                        zorder=6)
            if c["live_alert"] is not None:
                ax.plot(t[c["i0"] + c["live_alert"]], 100 * min(c["live_ratio"].get(c["live_alert"], 0.2), 1.3), "v",
                        ms=10, color=LIVE, mec="white", mew=2, zorder=5)
            for x in (ax, ax2):
                x.axvline(c["t0"], color=INK2, lw=0.8, ls=":", zorder=1)
        ax.axhline(100 * LINE, color=NEW, lw=1, ls=(0, (5, 3)))
        ax.axhline(20, color=LIVE, lw=1, ls=(0, (5, 3)))
        ax.set_ylim(-5, 132)
        ax.set_ylabel("drying speed, %", color=INK2, fontsize=9)
        ax.set_title(f"{NAMES[d['s']]} (sensor {d['s']}): drying speed. Blue proposed, grey live, black the scale; "
                     "dotted = probe-detected waterings", loc="left", fontsize=10, color=INK)
        ax2.plot(t, d["fixed"], color=LIVE, lw=1.4, label="fixed span 4.25 (live)")
        ax2.plot(t, d["learned"], color=NEW, lw=1.8, label="span learned at each watering")
        ax2.axhline(HOLD_LEFT, color=INK, lw=1, ls=(0, (5, 3)))
        ax2.text(t[0], HOLD_LEFT + 4, "hold: alert only at or below 25 %", fontsize=8, color=INK)
        ax2.set_ylim(-40, 130)
        ax2.set_ylabel("water left, %", color=INK2, fontsize=9)
        ax2.set_title(f"{NAMES[d['s']]}: water left, the hold's input", loc="left", fontsize=10, color=INK)
        ax2.legend(fontsize=8, frameon=False, loc="lower left")
        for x in (ax, ax2):
            style(x)
            x.xaxis.set_major_formatter(mdates.DateFormatter("%b %d", tz=PST))
            x.set_xlim(t[0], t[-1])
    fig.suptitle("Proposed WATER NOW rule over the whole soil season, from insertion", x=0.01, y=0.985, ha="left",
                 fontsize=15, color=INK)
    fig.text(0.01, 0.945, f"Line {100 * LINE:.0f} % for the proposed rule, 20 % for the live one. Triangles: WATER NOW "
             "(proposed with the fixed-span hold). Values above 130 % drawn at 130 %.", fontsize=9, color=INK2,
             va="top")
    p = OUT / "peak_ref_replay_season.png"
    fig.savefig(p, dpi=110)
    return p


def main():
    data = [analyse(11), analyse(10)]
    report(data)
    print("\nwrote", plot_cycles(data))
    print("wrote", plot_season(data))


if __name__ == "__main__":
    main()
