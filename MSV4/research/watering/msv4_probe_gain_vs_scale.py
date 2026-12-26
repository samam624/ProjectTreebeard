"""Why the probe's drydown rate and the pot's water loss part company, and when they do not (2026-12-09)

    python MSV4/research/watering/msv4_probe_gain_vs_scale.py [--plot]

--plot writes data/sensor_logs/latest/probe_gain_vs_scale.png.

Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Probe gain per gram through a drydown".
The slope rule's probe ratio is (probe rate now / probe rate at the reference). Write the probe rate as
    probe rate (pF/day) = scale loss (g/day) x gain (pF of soil capacitance per gram the pot lost)
so   probe ratio = scale ratio x gain ratio.
This prints the gain through each cycle in the same 48 h-apart 24 h-median windows as
msv4_slope_vs_scale.py, and the probe vs scale ratio with the reference at 84 h (the live rule) and
after the gain has settled. A window is marked '~' when the scale has no weighing inside it
(t-60 h..t-12 h): its grams are interpolated across a gap and its gain is not a measurement."""
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median, pstdev
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as m


def win(hours, a, b, key, f=lambda x: x):
    v = [f(h[key]) for h in hours if a <= h["t"] < b and h[key] is not None and (h["open"] or 0) < 0.5]
    return median(v) if len(v) >= 8 else None


def rate(hours, t, key, f=lambda x: x):
    a = win(hours, t - timedelta(hours=24), t, key, f)
    b = win(hours, t - timedelta(hours=72), t - timedelta(hours=48), key, f)
    return None if a is None or b is None else (b - a) / 2


def scale_rate(W, wat, t):
    a = m.weight_at(W, t - timedelta(hours=60), wat)
    b = m.weight_at(W, t - timedelta(hours=12), wat)
    return None if a is None or b is None else (a - b) / 2


def weighed(W, t):
    return any(t - timedelta(hours=60) <= w["time"] <= t - timedelta(hours=12) for w in W)


def main():
    for s in (11, 10):
        hours = m.load_hours(s, end=m.SOIL_END[s].astimezone(m.timezone.utc))
        W, wat = m.pot_truth(s)
        print(f"\n=== sensor {s}: day | pot g/day | soil C pF/day | gain pF/g | stored /g | tip C")
        for w0, w1 in zip(wat, wat[1:] + [m.SOIL_END[s]]):
            rows = []
            d = 3.0
            while w0 + timedelta(days=d) <= w1:
                t = w0 + timedelta(days=d)
                sr, cr, yr = scale_rate(W, wat, t), rate(hours, t, "cs"), rate(hours, t, "y")
                if sr and cr is not None and sr > 3:
                    rows.append((d, sr, cr, cr / sr, yr / sr if yr is not None else float("nan"),
                                 win(hours, t - timedelta(hours=24), t, "tip") or 0.0, weighed(W, t)))
                d += 0.5
            if not rows:
                continue
            print(f" cycle {w0:%m-%d} ({(w1 - w0).total_seconds() / 86400:.1f} d)")
            for d, sr, cr, g, y, tip, ok in rows:
                print(f"  {'' if ok else '~'}{d:4.1f} {sr:7.1f} {cr:7.2f} {g:8.4f} {y:7.1f} {tip:5.1f}")
            real = [r for r in rows if r[6]]
            late = [r[3] for r in real if r[0] >= 5.0]
            if len(late) >= 3:
                print(f"  gain from day 5 (weighed windows): {median(late):.4f} pF/g, "
                      f"spread {pstdev(late) / median(late) * 100:.0f} %; at day 3.5: "
                      + (f"{next(r[3] for r in rows if r[0] == 3.5):.4f}" if any(r[0] == 3.5 for r in rows) else "n/a"))
            last = real[-1] if real else None
            for ref_d in (3.5, 5.5):
                ref = next((r for r in rows if r[0] == ref_d), None)
                if ref and last and last[0] > ref_d and ref[6]:
                    print(f"  ref day {ref_d} -> day {last[0]}: probe ratio {last[2] / ref[2]:.2f}, "
                          f"scale ratio {last[1] / ref[1]:.2f}")


# ----------------------------------------------------------------------------- figure
INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
SERIES = ["#257de0", "#f47230", "#00b894", "#f2a600"]   # categorical slots 1-4, fixed order
OUT = m.ROOT / "data" / "sensor_logs" / "latest" / "probe_gain_vs_scale.png"
CYCLES = {11: ("10-27", "11-05"), 10: ("10-10", "10-19", "10-30")}
LONG_GAP_D = 1.5     # weight interpolated across a longer gap between weighings: drawn dashed


def cs24(hours, t):
    return win(hours, t - timedelta(hours=12), t + timedelta(hours=12), "cs")


def cycle_curve(hours, W, wat, w0, w1):
    """Hourly (day, grams, 24 h soil C, long_gap) between the first and last weighing of the cycle."""
    inside = [w for w in W if w0 + timedelta(hours=12) <= w["time"] < w1]
    out = []
    if len(inside) < 2:
        return out
    t = inside[0]["time"]
    while t <= min(inside[-1]["time"], w1 - timedelta(hours=13)):   # 24 h median must not reach the next pour
        g, c = m.weight_at(W, t, wat), cs24(hours, t)
        if g is not None and c is not None:
            before = max(w["time"] for w in inside if w["time"] <= t)
            after = min(w["time"] for w in inside if w["time"] >= t)
            out.append(((t - w0).total_seconds() / 86400, g, c,
                        (after - before).total_seconds() / 86400 > LONG_GAP_D))
        t += timedelta(hours=1)
    return out


def gain_series(hours, W, wat, w0, w1):
    out, d = [], 3.0
    while w0 + timedelta(days=d) <= w1:
        t = w0 + timedelta(days=d)
        sr, cr = scale_rate(W, wat, t), rate(hours, t, "cs")
        if sr and cr is not None and sr > 3 and weighed(W, t):
            out.append((d, cr / sr))
        d += 0.25
    return out


def draw_curve(ax, pts, color, label):
    # solid where weighings bracket closely, dashed across a long unweighed gap
    seg, first = [], True
    for p in pts + [None]:
        if seg and (p is None or p[3] != seg[-1][3]):
            ax.plot([q[1] for q in seg], [q[2] for q in seg], color=color, lw=2,
                    ls="--" if seg[-1][3] else "-", label=label if first else None)
            first = False
            seg = [seg[-1]] if p is not None else []
        if p is not None:
            seg.append(p)


def style(ax, title):
    ax.set_title(title, loc="left", fontsize=11, color=INK, pad=8)
    ax.grid(True, color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=9)
    ax.xaxis.label.set_color(INK2)
    ax.yaxis.label.set_color(INK2)


def plot():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    data = {}
    for s in (11, 10):
        hours = m.load_hours(s, end=m.SOIL_END[s].astimezone(m.timezone.utc))
        W, wat = m.pot_truth(s)
        for w0, w1 in zip(wat, wat[1:] + [m.SOIL_END[s]]):
            key = f"{w0:%m-%d}"
            if key in CYCLES[s]:
                data[(s, key)] = (hours, W, wat, w0, w1)

    fig, axes = plt.subplots(2, 2, figsize=(13, 9.5))
    fig.patch.set_facecolor("white")
    (a, b), (c, d) = axes

    # (a)(b): soil C against pot weight. Constant gain = a straight line; "stops" = goes flat.
    for ax, s, name in ((a, 11, "Begonia (sensor 11), small pot"), (b, 10, "Alocasia (sensor 10), large pot")):
        for i, key in enumerate(CYCLES[s]):
            hours, W, wat, w0, w1 = data[(s, key)]
            pts = cycle_curve(hours, W, wat, w0, w1)
            draw_curve(ax, pts, SERIES[i], f"cycle from {key}")
            for p in pts:
                if abs(p[0] - 5.0) < 0.021:
                    ax.plot(p[1], p[2], "o", ms=8, color=SERIES[i], mec="white", mew=2, zorder=5)
        ax.invert_xaxis()
        ax.set_xlabel("pot weight on the scale (g)   ->  drier")
        ax.set_ylabel("probe soil capacitance, 24 h median (pF)")
        style(ax, f"{name}: probe reading vs real water in the pot")
        ax.legend(frameon=False, fontsize=9, labelcolor=INK, loc="lower left" if s == 11 else "upper right")
    a.annotate("day 3-5: fast phase\n(~0.12-0.15 pF per gram)", xy=(1265, 17), xytext=(1235, 22),
               fontsize=9, color=INK, arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8))
    a.annotate("after day 5: straight line,\n0.045 pF per gram, does not go flat", xy=(1120, 7.9),
               xytext=(1215, 6.4), fontsize=9, color=INK,
               arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8))
    a.text(0.02, 0.96, "dot = day 5.  dashed = weight interpolated over >1.5 d with no weighing",
           transform=a.transAxes, fontsize=8, color=INK2, va="top")

    # (c): gain through the cycle
    for i, key in enumerate(CYCLES[11]):
        g = gain_series(*data[(11, key)])
        c.plot([x for x, _ in g], [y for _, y in g], color=SERIES[i], lw=2, label=f"Begonia {key}")
    for j, key in enumerate(CYCLES[10]):
        g = gain_series(*data[(10, key)])
        c.plot([x for x, _ in g], [y for _, y in g], color=SERIES[2 + j] if j < 2 else "#ee7fac",
               lw=2, label=f"Alocasia {key}")
    c.axvline(3.5, color=INK2, lw=0.8, ls=":")
    c.text(3.55, c.get_ylim()[1] * 0.97, "live rule's reference (84 h)", fontsize=8, color=INK2, va="top")
    c.set_xlabel("days since watering")
    c.set_ylabel("gain: pF of soil C per gram the pot lost")
    style(c, "Probe gain through the cycle (weighed windows only)")
    c.legend(frameon=False, fontsize=9, labelcolor=INK)

    # (d): Begonia 10-27 rate ratios, two references
    hours, W, wat, w0, w1 = data[(11, "10-27")]
    rows, dd = [], 3.0
    while w0 + timedelta(days=dd) <= w1:
        t = w0 + timedelta(days=dd)
        rows.append((dd, rate(hours, t, "cs"), scale_rate(W, wat, t)))
        dd += 0.25
    ref = {r[0]: r for r in rows}
    for r0, col, ls, lab in ((4.0, SERIES[1], "-", "probe, reference day 4 (in the fast phase)"),
                             (5.5, SERIES[0], "-", "probe, reference day 5.5 (after the knee)")):
        base = ref[r0][1]
        pts = [(x, cr / base) for x, cr, _ in rows if x >= r0 and cr is not None]
        d.plot([x for x, _ in pts], [y for _, y in pts], color=col, lw=2, ls=ls, label=lab)
    base = ref[5.5][2]
    pts = [(x, sr / base) for x, _, sr in rows if x >= 5.5 and sr]
    d.plot([x for x, _ in pts], [y for _, y in pts], color=INK, lw=2, ls="--",
           label="scale (plant's real water use), reference day 5.5")
    base = ref[4.0][2]
    pts = [(x, sr / base) for x, _, sr in rows if x >= 4.0 and sr]
    d.plot([x for x, _ in pts], [y for _, y in pts], color=INK2, lw=1.2, ls=":",
           label="scale, reference day 4")
    d.axhline(0.2, color=INK2, lw=0.8)
    d.text(4.05, 0.13, "live threshold 0.2", fontsize=8, color=INK2)
    d.set_xlabel("days since watering (Begonia, 10-27 cycle)")
    d.set_ylabel("drying rate / rate at the reference")
    d.set_ylim(0, 1.25)
    style(d, "Same reference -> probe slowdown = plant slowdown")
    d.legend(frameon=False, fontsize=8.5, labelcolor=INK, loc="upper right")

    fig.suptitle("Why the probe's drying rate and the scale disagree: the gain knee at day 3-5",
                 x=0.01, ha="left", fontsize=13, color=INK)
    fig.tight_layout(rect=(0, 0, 1, 0.96))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    plot() if "--plot" in sys.argv else main()
