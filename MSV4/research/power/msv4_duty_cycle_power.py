#!/usr/bin/env python3
"""MSV4 daily draw against duty cycle, with and without the WATER NOW blink.

MEASURED where it can be (board 4, 2026-12-16; msv4_power_budget.MEASURED_*): sleep 2.0 uA, 7.20 mC
for each wake (sweep, fit, connectable window and its two LED blinks), LED 1.2 mA. STILL MODELLED:
listening for the receiver's answer (msv4_water_blink_power.LISTEN) and the blink timings (taken from
the firmware). "With the blink" is the costliest normal state: WATER NOW standing, the receiver
answering, battery above 3800 mV. The pre-measurement model is printed and drawn for comparison.

Run:  python MSV4/research/power/msv4_duty_cycle_power.py
"""

from __future__ import annotations

import sys
from dataclasses import replace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_power_budget as pb
from msv4_plot_paths import default_plot_dir
from msv4_water_blink_power import CACHE, NOW, SLEEP_UA, cost, mah

MINUTES = (1, 2, 5, 10, 15, 20, 30, 60)      # one fresh wake, sweep and window each time
LISTEN_EVERY = (1, 2, 3, 6)                  # 6 is as far as HOLD_WAKES carries an answer
CELL_MAH, ABOVE_GATE_MAH = 120.0, 66.0       # gate at about 45 % charge, generic LiPo curve


def draw(minutes: float) -> dict[str, float]:
    """MEASURED mAh/day of today's firmware at one fresh wake every `minutes`."""
    sleep = mah(pb.MEASURED_SLEEP_UA * 86.4)            # uA x 86400 s = mC/1000
    wake = mah(pb.MEASURED_WAKE_MC * 1440 / minutes)
    return {"sleep": sleep, "wake": wake, "total": sleep + wake}


def modelled(minutes: float, sleep_ua: float = SLEEP_UA) -> float:
    """The pre-measurement model's mAh/day for the same firmware (sleep 12.5 uA by default)."""
    b = pb.budget(replace(NOW, wake_period_s=minutes * 60.0), sleep_ua)
    return mah(b["total"] * 1440 / minutes)


def added(minutes: float, every: int = 1, case: str = "typical") -> tuple[float, float]:
    """(listening, blinking) mAh/day added by the blink on each wake. Listening is modelled."""
    n = 1440 / minutes
    return cost(n / every, 0, n, case)


def runtime(now: float, extra: float) -> float:
    """Days from full to empty with no sun; the blink is off below the gate."""
    return ABOVE_GATE_MAH / (now + extra) + (CELL_MAH - ABOVE_GATE_MAH) / now


# 262198: blink between wakes too. Three 50 ms blinks every 15 s while WATER NOW stands, stopping
# 30 s before each wake, and dark 22:00-08:00.
BETWEEN_EVERY_S, BETWEEN_MS, PAUSE_S, DAY_SHARE = 15.0, 150.0, 30.0, 14 / 24


def between(minutes: float) -> tuple[float, float]:
    """(added 08:00-22:00, added if it also blinked at night) mAh/day."""
    groups = 86400 / BETWEEN_EVERY_S * (1 - PAUSE_S / (minutes * 60))
    day = mah(groups * BETWEEN_MS / 1000.0 * pb.LED_MA)
    return day * DAY_SHARE, day * (1 - DAY_SHARE)


def main():
    print(f"MEASURED on board 4: sleep {pb.MEASURED_SLEEP_UA} uA, {pb.MEASURED_WAKE_MC:.2f} mC per wake, "
          f"LED {pb.LED_MA} mA. Listening still modelled.\n")
    print(f"{'min':>4}{'sleep':>8}{'wake':>8}{'today':>8}{'model':>8}{'+listen':>9}{'+blinks':>9}{'with':>8}"
          f"{'15 s':>8}{'days today':>12}{'each wake':>11}{'15 s':>6}{'model':>7}")
    table = []
    for m in MINUTES:
        d, (l, b) = draw(m), added(m)
        day, _ = between(m)
        t = d["total"]
        table.append((m, d, l, b))
        print(f"{m:>4}{d['sleep']:>8.3f}{d['wake']:>8.3f}{t:>8.3f}{modelled(m):>8.3f}{l:>9.3f}{b:>9.3f}"
              f"{t + l + b:>8.3f}{t + l + day:>8.3f}{CELL_MAH / t:>12.0f}{runtime(t, l + b):>11.0f}"
              f"{runtime(t, l + day):>6.0f}{CELL_MAH / modelled(m):>7.0f}")
    t = draw(10)["total"]
    print("\nAt 10 minutes, listening on every Nth wake (blinks on every wake either way)")
    for n in LISTEN_EVERY:
        a, h = sum(added(10, n)), sum(added(10, n, "high"))
        print(f"  every {n}: +{a:.3f} ({a / t:.1%}), slow answers +{h:.3f} ({h / t:.0%}), news up to {10 * n} min old")

    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    ink, mute, grid = "#191919", "#666666", "#e6e6e6"
    # Neutral = today's firmware (nothing added). Hues = what the blink adds, in the reference
    # palette's fixed order (validated: blue, orange, aqua pass every hard gate; contrast WARN is
    # relieved by the value labels and the legend).
    c = {"sleep": "#d0d0d0", "wake": "#9a9a9a", "listen": "#257de0", "blink": "#f47230", "between": "#00b894"}
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10, "text.color": ink,
                         "axes.labelcolor": mute, "xtick.color": ink, "ytick.color": mute})
    fig = plt.figure(figsize=(12, 10.4), facecolor="white")
    gs = fig.add_gridspec(2, 2, hspace=0.42, wspace=0.22, left=0.07, right=0.97, top=0.82, bottom=0.07,
                          height_ratios=[1.25, 1], width_ratios=[1.5, 1])
    ax = fig.add_subplot(gs[0, :])
    w = 0.27
    tallest = 0.0
    for i, (m, d, l, b) in enumerate(table):
        day, night = between(m)
        for x, extra in ((i - w - 0.02, ()), (i, (("listen", l), ("blink", b))),
                         (i + w + 0.02, (("listen", l), ("between", day)))):
            y = 0.0
            for k, v in (("sleep", d["sleep"]), ("wake", d["wake"]), *extra):
                ax.bar(x, v, w, bottom=y, color=c[k], edgecolor="white", linewidth=0.8)
                y += v
            top = y
            if x > i:
                ax.bar(x, night, w, bottom=y, facecolor="white", edgecolor=c["between"], hatch="////", linewidth=0.8)
                top += night
            tallest = max(tallest, top)
            ax.text(x, top + 0.04, f"{y:.2f}", ha="center", fontsize=8.5, fontweight="bold" if m == 10 else None)
    ax.set_ylim(0, tallest * 1.12)
    i10 = MINUTES.index(10)
    x10 = i10 + w + 0.02
    ax.annotate(f"the 15 s pattern at 10 min:\n{table[i10][1]['total'] + table[i10][2] + between(10)[0]:.2f} mAh/day",
                (x10 + w / 2 + 0.01, table[i10][1]["total"] + 0.12), xytext=(x10 + 0.75, tallest * 0.5), ha="center",
                fontsize=10, fontweight="bold", arrowprops={"arrowstyle": "->", "color": ink, "linewidth": 1.2})
    ax.set_xticks(range(len(table)), [f"{m} min" + ("\n(production)" if m == 10 else "\n(board 4 now)" if m == 1 else "")
                                      for m in MINUTES])
    ax.set_ylabel("mAh per day")
    ax.set_title("Daily draw by time between wakes:  no blink  |  three blinks on each wake  |  blinks every 15 s (262198)",
                 loc="left", fontsize=11, fontweight="bold")
    names = {"sleep": f"sleep (measured {pb.MEASURED_SLEEP_UA:.1f} uA)",
             "wake": f"wake: sweep, fit, send (measured {pb.MEASURED_WAKE_MC:.2f} mC each)",
             "listen": "listening for WATER NOW (modelled)", "blink": "three blinks on each wake",
             "between": "blinks every 15 s, 8 am-10 pm"}
    keys = [plt.Rectangle((0, 0), 1, 1, color=c[k]) for k in names]
    keys.append(plt.Rectangle((0, 0), 1, 1, facecolor="white", edgecolor=c["between"], hatch="////"))
    ax.legend(keys, [*names.values(), "extra if it also blinked at night (not in the number)"], loc="upper right",
              frameon=False, ncol=1)

    a = fig.add_subplot(gs[1, 0])
    xs = range(len(table))
    now = [CELL_MAH / d["total"] for _, d, _, _ in table]
    wit = [runtime(d["total"], l + b) for _, d, l, b in table]
    far = [runtime(d["total"], l + between(m)[0]) for m, d, l, _ in table]
    old = [CELL_MAH / modelled(m) for m in MINUTES]
    a.plot(xs, old, color="#9a9a9a", lw=1.5, ls="--", label="no blink, model before measuring")
    a.plot(xs, now, color=ink, lw=2, marker="o", ms=6, label="no blink (measured)")
    a.plot(xs, wit, color=c["blink"], lw=2, marker="o", ms=6, label="three blinks on each wake")
    a.plot(xs, far, color=c["between"], lw=2, marker="o", ms=6, label="blinks every 15 s, quiet at night")
    for x in xs:
        a.annotate(f"{now[x]:.0f}", (x, now[x]), xytext=(0, 8), textcoords="offset points", ha="center", fontsize=9)
        if MINUTES[x] >= 10:  # below 10 min the lines overlap and the labels would sit on the axis
            a.annotate(f"{far[x]:.0f}", (x, far[x]), xytext=(0, -15), textcoords="offset points", ha="center",
                       fontsize=9)
    a.set_xticks(xs, [f"{m} min" for m in MINUTES])
    a.set_ylim(0, max(now) * 1.15)
    a.set_ylabel("days, full to empty")
    a.set_title("120 mAh with no sun at all, WATER NOW the whole time", loc="left", fontsize=11, fontweight="bold")
    a.legend(loc="upper left", frameon=False)

    e = fig.add_subplot(gs[1, 1])
    top_e = 0.0
    for i, n in enumerate(LISTEN_EVERY):
        l, b = added(10, n)
        e.bar(i, l, 0.55, color=c["listen"], edgecolor="white", linewidth=1)
        e.bar(i, b, 0.55, bottom=l, color=c["blink"], edgecolor="white", linewidth=1)
        e.text(i, l + b + 0.001, f"+{l + b:.3f}\n+{(l + b) / t:.0%}", ha="center", va="bottom", fontsize=9)
        top_e = max(top_e, l + b)
    e.set_xticks(range(len(LISTEN_EVERY)), ["every wake\n(as built)"] + [f"every {n}" + ("nd" if n == 2 else "rd" if n == 3 else "th") for n in LISTEN_EVERY[1:]])
    e.set_ylim(0, top_e * 1.35)
    e.set_ylabel("extra mAh per day")
    e.set_title("10 min wakes, listening less often", loc="left", fontsize=11, fontweight="bold")
    for q in (ax, a, e):
        q.spines[["top", "right", "left"]].set_visible(False)
        q.spines["bottom"].set_color("#bbbbbb")
        q.tick_params(length=0)
        q.set_axisbelow(True)
        q.grid(axis="y", color=grid, linewidth=0.8)
    fig.text(0.03, 0.955, "MSV4 power by duty cycle, with and without the WATER NOW blink: measured on board 4",
             fontsize=15, fontweight="bold")
    fig.text(0.03, 0.94, "Measured 2026-12-16 with a Keysight EDU34450A in series with board 4's cells: sleep "
             f"{pb.MEASURED_SLEEP_UA:.1f} uA (after its {pb.MEASURED_SLEEP_ZERO_UA} uA open-lead zero), "
             f"{pb.MEASURED_WAKE_MC:.2f} mC per wake\n(122 uA average at one wake a "
             f"minute), LED {pb.LED_MA} mA. Listening for the receiver is still modelled. \"With the blink\" means WATER NOW "
             "standing the whole time,\nthe receiver answering in 0.15 s, and the battery above 3800 mV (below that the "
             "feature is off).", color=mute, va="top")
    path = default_plot_dir(CACHE / "sensor10_raw.csv") / "duty_cycle_power.png"
    fig.savefig(path, dpi=140)
    print(f"\n{path}")


if __name__ == "__main__":
    main()
