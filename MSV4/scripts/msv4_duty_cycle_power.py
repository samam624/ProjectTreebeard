#!/usr/bin/env python3
"""MSV4 daily draw against duty cycle, with and without the WATER NOW blink.

MODELLED, NOT MEASURED. Same figures and assumptions as msv4_water_blink_power.py. "With blink" is
the costliest normal state: WATER NOW standing, the receiver answering, battery above 3800 mV.

Run:  python MSV4/scripts/msv4_duty_cycle_power.py
"""

from __future__ import annotations

from dataclasses import replace

import msv4_power_budget as pb
from msv4_plot_paths import default_plot_dir
from msv4_water_blink_power import CACHE, NOW, SLEEP_UA, cost, mah

MINUTES = (1, 2, 5, 10, 15, 20, 30, 60)      # one fresh wake, sweep and window each time
LISTEN_EVERY = (1, 2, 3, 6)                  # 6 is as far as HOLD_WAKES carries an answer
CELL_MAH, ABOVE_GATE_MAH = 120.0, 66.0       # gate at about 45 % charge, generic LiPo curve


def draw(minutes: float, sleep_ua: float = SLEEP_UA) -> dict[str, float]:
    """mAh/day of today's firmware at one fresh wake every `minutes`."""
    n = 1440 / minutes
    b = pb.budget(replace(NOW, wake_period_s=minutes * 60.0), sleep_ua)
    return {"sleep": mah(b["sleep"] * n), "measure": mah((b["sweep"] + b["fit"]) * n),
            "radio": mah((b["advertising"] + b["led"]) * n), "total": mah(b["total"] * n)}


def added(minutes: float, every: int = 1, case: str = "typical") -> tuple[float, float]:
    n = 1440 / minutes
    return cost(n / every, 0, n, case)


def runtime(now: float, extra: float) -> float:
    """Days from full to empty with no sun; the blink is off below the gate."""
    return ABOVE_GATE_MAH / (now + extra) + (CELL_MAH - ABOVE_GATE_MAH) / now


# In 262198 (not flashed yet): blink between wakes too. Three 50 ms blinks every 15 s while WATER
# NOW stands, stopping 30 s before each wake, and silent 22:00-08:00.
BETWEEN_EVERY_S, BETWEEN_MS, PAUSE_S, DAY_SHARE = 15.0, 150.0, 30.0, 14 / 24


def between(minutes: float) -> tuple[float, float]:
    """(added 08:00-22:00, added if it also blinked at night) mAh/day, replacing the old LED blinks."""
    groups = 86400 / BETWEEN_EVERY_S * (1 - PAUSE_S / (minutes * 60))
    day = mah(groups * BETWEEN_MS / 1000.0 * pb.LED_MA)
    return day * DAY_SHARE, day * (1 - DAY_SHARE)


def main():
    print("One fresh wake every N minutes, mAh/day")
    print(f"{'min':>4}{'sleep':>8}{'measure':>9}{'radio':>7}{'now':>8}{'(10-15 uA)':>14}{'+listen':>9}{'+blinks':>9}"
          f"{'with':>8}{'extra':>7}{'slow answers':>14}{'days now':>10}{'with':>6}{'slow':>6}")
    table = []
    for m in MINUTES:
        d, (l, b) = draw(m), added(m)
        slow = sum(added(m, case="high"))
        lo, hi = (draw(m, s)["total"] for s in pb.SLEEP_UA)
        t = d["total"]
        table.append((m, d, l, b))
        print(f"{m:>4}{d['sleep']:>8.3f}{d['measure']:>9.3f}{d['radio']:>7.3f}{t:>8.3f}{f'{lo:.2f}-{hi:.2f}':>14}"
              f"{l:>9.3f}{b:>9.3f}{t + l + b:>8.3f}{(l + b) / t:>7.0%}{t + slow:>14.3f}"
              f"{CELL_MAH / t:>10.0f}{runtime(t, l + b):>6.0f}{runtime(t, slow):>6.0f}")
    old = mah(pb.budget(replace(pb.BASE, led_ms=60.0), SLEEP_UA)["total"] * 144)
    print(f"For scale, the old production pattern (radio every minute, sweep every 10): {old:.3f}")
    t = draw(10)["total"]
    print("\nAt 10 minutes, listening on every Nth wake (blinks on every wake either way)")
    for n in LISTEN_EVERY:
        a, h = sum(added(10, n)), sum(added(10, n, "high"))
        print(f"  every {n}: +{a:.3f} ({a / t:.1%}), slow answers +{h:.3f} ({h / t:.0%}), "
              f"news up to {10 * n} min old")

    print("\nBlinking every 15 s as well (3 x 50 ms), WATER NOW standing")
    for m in MINUTES:
        now, (l, _), (d, n) = draw(m)["total"], added(m), between(m)
        print(f"  {m:>2} min: {now + l + d:.3f} with quiet nights ({runtime(now, l + d):.0f} days no sun), "
              f"{now + l + d + n:.3f} blinking all night too ({runtime(now, l + d + n):.0f} days)")

    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    ink, mute, grid = "#191919", "#666666", "#e6e6e6"
    c = {"sleep": "#b4b4b4", "measure": "#8a8a8a", "radio": "#d4d4d4", "listen": "#257de0", "blink": "#f47230",
         "between": "#00b894"}
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10, "text.color": ink,
                         "axes.labelcolor": mute, "xtick.color": ink, "ytick.color": mute})
    fig = plt.figure(figsize=(12, 10), facecolor="white")
    gs = fig.add_gridspec(2, 2, hspace=0.42, wspace=0.22, left=0.07, right=0.97, top=0.82, bottom=0.07,
                          height_ratios=[1.25, 1], width_ratios=[1.5, 1])
    ax = fig.add_subplot(gs[0, :])
    w = 0.27
    for i, (m, d, l, b) in enumerate(table):
        day, night = between(m)
        for x, extra in ((i - w - 0.02, ()), (i, (("listen", l), ("blink", b))),
                         (i + w + 0.02, (("listen", l), ("between", day)))):
            y = 0.0
            for k, v in (("sleep", d["sleep"]), ("measure", d["measure"]), ("radio", d["radio"]), *extra):
                ax.bar(x, v, w, bottom=y, color=c[k], edgecolor="white", linewidth=0.8)
                y += v
            top = y
            if x > i:
                ax.bar(x, night, w, bottom=y, facecolor="white", edgecolor=c["between"], hatch="////", linewidth=0.8)
                top += night
            ax.text(x, top + 0.03, f"{y:.2f}", ha="center", fontsize=8.5, fontweight="bold" if m == 10 else None)
            if m == 10 and x > i:
                ax.annotate("the 15 s pattern\nat today's 10 min", (x, top + 0.14), xytext=(x + 0.1, 1.55),
                            ha="center", fontsize=10, fontweight="bold",
                            arrowprops={"arrowstyle": "->", "color": ink, "linewidth": 1.2})
    ax.set_xticks(range(len(table)), [f"{m} min" + ("\n(now)" if m == 10 else "") for m in MINUTES])
    ax.set_ylabel("mAh per day")
    ax.set_ylim(0, 3.05)
    ax.set_title("Daily draw by time between wakes: today's firmware | blink on each wake (as built) | blink every 15 s (proposed)",
                 loc="left", fontsize=11, fontweight="bold")
    names = {"sleep": "sleep", "measure": "sweep + fit", "radio": "radio sending", "listen": "listening (new)",
             "blink": "three blinks on each wake (new)", "between": "blinks every 15 s, 8 am-10 pm (proposed)"}
    keys = [plt.Rectangle((0, 0), 1, 1, color=c[k]) for k in names]
    keys.append(plt.Rectangle((0, 0), 1, 1, facecolor="white", edgecolor=c["between"], hatch="////"))
    ax.legend(keys, [*names.values(), "extra if it also blinks at night (not in the number)"], loc="upper right",
              frameon=False, ncol=1)

    a = fig.add_subplot(gs[1, 0])
    xs = range(len(table))
    now = [CELL_MAH / d["total"] for _, d, _, _ in table]
    wit = [runtime(d["total"], l + b) for _, d, l, b in table]
    a.plot(xs, now, color="#666666", lw=2, marker="o", ms=7, label="today's firmware")
    a.plot(xs, wit, color="#6a4ce2", lw=2, marker="o", ms=7, label="blink on each wake")
    far = [runtime(d["total"], l + between(m)[0]) for m, d, l, _ in table]
    a.plot(xs, far, color=c["between"], lw=2, marker="o", ms=7, label="blink every 15 s, quiet at night")
    for x in xs:
        a.annotate(f"{now[x]:.0f}", (x, now[x]), xytext=(0, 9), textcoords="offset points", ha="center", fontsize=9)
        a.annotate(f"{far[x]:.0f}", (x, far[x]), xytext=(0, -17), textcoords="offset points", ha="center", fontsize=9)
    a.set_xticks(xs, [f"{m} min" for m in MINUTES])
    a.set_ylim(0, 440)
    a.set_ylabel("days, full to empty")
    a.set_title("120 mAh with no sun at all, WATER NOW the whole time", loc="left", fontsize=11, fontweight="bold")
    a.legend(loc="lower right", frameon=False)

    e = fig.add_subplot(gs[1, 1])
    for i, n in enumerate(LISTEN_EVERY):
        l, b = added(10, n)
        e.bar(i, l, 0.55, color=c["listen"], edgecolor="white", linewidth=1)
        e.bar(i, b, 0.55, bottom=l, color=c["blink"], edgecolor="white", linewidth=1)
        e.text(i, l + b + 0.001, f"+{l + b:.3f}\n+{(l + b) / t:.0%}", ha="center", va="bottom", fontsize=9)
    e.set_xticks(range(len(LISTEN_EVERY)), ["every wake\n(as built)"] + [f"every {n}" + ("nd" if n == 2 else "rd" if n == 3 else "th") for n in LISTEN_EVERY[1:]])
    e.set_ylim(0, 0.056)
    e.set_ylabel("extra mAh per day")
    e.set_title("10 min wakes, listening less often", loc="left", fontsize=11, fontweight="bold")
    for q in (ax, a, e):
        q.spines[["top", "right", "left"]].set_visible(False)
        q.spines["bottom"].set_color("#bbbbbb")
        q.tick_params(length=0)
        q.set_axisbelow(True)
        q.grid(axis="y", color=grid, linewidth=0.8)
    fig.text(0.03, 0.955, "MSV4 power by duty cycle, with and without the WATER NOW blink", fontsize=15, fontweight="bold")
    fig.text(0.03, 0.94, "Modelled; no MSV4 supply current has been measured. Sleep taken as 12.5 uA. \"With the blink\" means "
             "WATER NOW standing the whole\ntime, the receiver answering in 0.15 s, and the battery above 3800 mV "
             "(below that the feature is off).", color=mute, va="top")
    path = default_plot_dir(CACHE / "sensor10_raw.csv") / "duty_cycle_power.png"
    fig.savefig(path, dpi=140)
    print(f"\n{path}")


if __name__ == "__main__":
    main()
