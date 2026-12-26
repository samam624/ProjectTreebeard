#!/usr/bin/env python3
"""What the WATER NOW blink (262194) costs against the production image it replaces (262192/262193).

The baseline is MEASURED on board 4 (2026-12-16, msv4_power_budget.MEASURED_*): sleep and charge per
wake, and the LED current the blinks are costed at. Listening for the receiver's answer is still
MODELLED (LISTEN below). The pre-measurement model of the baseline is printed for comparison. What comes
from past data is how often each event would have happened. The stored history of each sensor is stepped through at the
production cadence of one reporting wake per 10 minutes, and WaterStatus.h's own rules are applied:
  gate     that wake's stored battery reading, strictly above 3800 mV
  answer   the receiver can only answer a wake it heard, so a wake missing from the history is silent
  blink    the live slope rule replayed on the same history (WATER NOW or overdue)

Run:  python MSV4/research/power/msv4_water_blink_power.py     (refresh the caches first)
"""

from __future__ import annotations

import sys
from bisect import bisect_left
from collections import defaultdict
from dataclasses import replace
from datetime import timedelta
from pathlib import Path
from statistics import fmean

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))      # msv4_battery_trend
import msv4_power_budget as pb
import msv4_slope_rule_84h as rule
import msv4_watering_model as wm
from msv4_battery_trend import load
from msv4_plot_paths import default_plot_dir

CACHE = Path(__file__).resolve().parents[3] / "data/sensor_logs/cache/MSV2088A3104A7AC"
SENSORS = (10, 11, 14)          # 12 has under a day of history
# Sensor 14's board was on the bench, partly on the 30-minute saver cadence, until it went in its pot.
START = {14: "2026-12-04"}
NOW = replace(pb.BASE, wakes=1, wake_period_s=600.0, led_ms=60.0)
SLEEP_UA = fmean(pb.SLEEP_UA)
WAKES_PER_DAY = 144
MAX_GAP_H = 3

# WaterStatus.h and the sketch
GATE_MV, HOLD, MISSES, EVERY = 3800, 6, 3, 6
LISTEN_MAX_S, BLINK_MS, OLD_BLINK_MS = 1.5, 300.0, 60.0

# ASSUMED. Listen current: receiver 4.6 mA (SPEC, DC/DC) plus the HFXO and the CPU waking for each
# packet it hears; the high case keeps the CPU awake throughout. Time to an answer: the receiver
# repeats its beacon about every 0.1-0.15 s; the high case misses the first two or so.
LISTEN = {"typical": (5.5, 0.15), "high": (8.3, 0.40)}


def mah(mc: float) -> float:
    return mc / 3600.0


def reporting_wakes(rows: list[dict]):
    """(time, heard, battery mV) every 10 minutes through the history. A gap over MAX_GAP_H is left out:
    the probe was off or out of service, and nothing says what it would have done."""
    fresh = [r for r in rows if r["measured"]]
    times = [r["time"] for r in fresh]
    t, mv, out = times[0], fresh[0]["mv"], []
    while t <= times[-1]:
        i = bisect_left(times, t)
        if 0 < i and times[i] - times[i - 1] > timedelta(hours=MAX_GAP_H):
            t = times[i]
        j = min((k for k in (i - 1, i) if 0 <= k < len(times)), key=lambda k: abs(times[k] - t))
        # one-minute test builds: only the wake that falls here counts, not its neighbours
        near = times[max(0, j - 1): j + 2]
        dense = len(near) > 1 and min((b - a).total_seconds() for a, b in zip(near, near[1:])) < 120
        heard = abs((times[j] - t).total_seconds()) <= (30 if dense else 290)
        if heard:
            mv = fresh[j]["mv"]
            t = times[j]
        out.append((t, heard, mv))
        t += timedelta(minutes=10)
    return out


def water_hours(sensor: int) -> set:
    hours = wm.load_hours(sensor, end=wm.SOIL_END.get(sensor))
    states = rule.slope_hourly(wm.run(hours))["state"]
    return {h["t"] for h, s in zip(hours, states) if s in ("water now", "overdue")}


def replay(wakes, water):
    """Per local day: wakes, gate-open wakes, answered and silent listens, blinking wakes."""
    days = defaultdict(lambda: defaultdict(int))
    hold = misses = skip = 0
    for t, heard, mv in wakes:
        d = days[t.date()]
        d["wakes"] += 1
        open_ = mv > GATE_MV
        d["open"] += open_
        d["missed"] += not heard
        listen = open_
        if listen and skip:
            skip, listen = skip - 1, False
        if not listen:
            hold = max(0, hold - 1)
        elif heard:
            d["answered"] += 1
            misses = skip = 0
            hour = t.astimezone(wm.timezone.utc).replace(minute=0, second=0, microsecond=0)
            hold = HOLD if hour in water else 0
        else:
            d["silent"] += 1
            misses += 1
            skip = EVERY - 1 if misses >= MISSES else 0
            hold = max(0, hold - 1)
        d["blinks"] += open_ and hold > 0
    return days


def cost(answered, silent, blinks, case="typical"):
    """(listening, blinking) mAh added. Blinking is net of the two measurement blinks it replaces."""
    ma, s = LISTEN[case]
    return (mah(ma * (answered * s + silent * LISTEN_MAX_S)),
            mah(blinks * (BLINK_MS - OLD_BLINK_MS) / 1000.0 * pb.LED_MA))


def measured_day() -> dict[str, float]:
    """MEASURED mAh/day of the production image, one fresh wake per 10 minutes."""
    sleep = mah(pb.MEASURED_SLEEP_UA * 86.4)            # uA x 86400 s = mC/1000
    wake = mah(pb.MEASURED_WAKE_MC * WAKES_PER_DAY)
    return {"wake": wake, "sleep": sleep, "total": sleep + wake}


def plot(results, base, path: Path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.dates as mdates
    import matplotlib.pyplot as plt

    ink, mute, grid = "#191919", "#666666", "#e6e6e6"
    c_listen, c_blink = "#257de0", "#f47230"
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10, "text.color": ink,
                         "axes.labelcolor": mute, "xtick.color": mute, "ytick.color": mute})
    fig = plt.figure(figsize=(12, 9.4), facecolor="white")
    gs = fig.add_gridspec(1 + len(results), 1, height_ratios=[1.45] + [1] * len(results), hspace=0.62,
                          left=0.165, right=0.965, top=0.86, bottom=0.06)

    ax = fig.add_subplot(gs[0])
    parts = ((f"wake {pb.MEASURED_WAKE_MC:.2f} mC x {WAKES_PER_DAY}", base["wake"], "#9a9a9a"),
             (f"sleep {pb.MEASURED_SLEEP_UA:.1f} uA", base["sleep"], "#d0d0d0"))
    cases = (("Now (262192/3)", (0, 0)), ("With blink, not thirsty", cost(144, 0, 0)),
             ("With blink, WATER NOW", cost(144, 0, 144)))
    for y, (name, add) in enumerate(cases):
        x = 0.0
        for label, v, colour in parts:
            ax.barh(y, v, left=x, height=0.58, color=colour, edgecolor="white", linewidth=2)
            if y == 0:
                ax.text(x + v / 2, y, f"{label}\n{v:.3f}", ha="center", va="center", fontsize=9)
            x += v
        for v, colour in zip(add, (c_listen, c_blink)):
            if v:
                ax.barh(y, v, left=x, height=0.58, color=colour, edgecolor="white", linewidth=1)
                x += v
        extra = f"   (+{sum(add):.3f}, +{sum(add) / (x - sum(add)):.0%})" if sum(add) else ""
        ax.text(x + 0.006, y, f"{x:.3f}{extra}", va="center", fontweight="bold")
    ax.set_yticks(range(3), [c[0] for c in cases], color=ink)
    ax.invert_yaxis()
    ax.set_xlim(0, 1.45 * (base["total"] + sum(cases[-1][1])))
    ax.set_xlabel("mAh per day, every wake answered")
    ax.set_title("One day's draw (grey measured on board 4, colours modelled)", loc="left", fontsize=11,
                 fontweight="bold")

    top = 1.18 * max(sum(v["cost"]) for r in results.values() for v in r["days"].values())
    lo = min(min(r["days"]) for r in results.values())
    hi = max(max(r["days"]) for r in results.values())
    for k, (sensor, r) in enumerate(results.items()):
        a = fig.add_subplot(gs[k + 1])
        days = sorted(r["days"])
        listen = [r["days"][d]["cost"][0] for d in days]
        blink = [r["days"][d]["cost"][1] for d in days]
        a.bar(days, listen, width=0.8, color=c_listen, label="listening for the receiver")
        a.bar(days, blink, bottom=listen, width=0.8, color=c_blink, label="the three blinks")
        a.set_ylim(0, top)
        a.set_xlim(lo - timedelta(days=1), hi + timedelta(days=1))
        a.xaxis.set_major_locator(mdates.WeekdayLocator(byweekday=mdates.MO))
        a.xaxis.set_major_formatter(mdates.DateFormatter("%b %d"))
        a.set_ylabel("extra mAh/day")
        a.set_title(f"Sensor {sensor}: average +{r['mean']:.3f} mAh/day; battery above 3800 mV on "
                    f"{r['open']:.0%} of wakes", loc="left", fontsize=11, fontweight="bold")
        for d0, d1 in zip(days, days[1:]):
            if (d1 - d0).days > 4:
                a.text(d0 + (d1 - d0) / 2, top * 0.5, "no history", ha="center", va="center", color=mute, fontsize=9)
        for d in days:
            v = r["days"][d]
            if sum(v["cost"]) > 0.08:
                a.annotate(f"{v['missed']} of {v['wakes']} wakes\nunheard that day", (d, sum(v["cost"]) * 0.92),
                           xytext=(-12, 0), textcoords="offset points", ha="right", va="center", color=mute, fontsize=9)
        for s0, s1, text in r["notes"]:
            a.text(s0 + (s1 - s0) / 2, top * 0.5, text, ha="center", va="center", color=mute, fontsize=9)
    handles, labels = a.get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper right", bbox_to_anchor=(0.975, 0.905), ncol=2, frameon=False)
    for a in fig.axes:
        a.spines[["top", "right", "left"]].set_visible(False)
        a.spines["bottom"].set_color("#bbbbbb")
        a.tick_params(length=0)
        a.set_axisbelow(True)
        a.grid(axis="x" if a is ax else "y", color=grid, linewidth=0.8)
    fig.text(0.03, 0.965, "MSV4 power cost of the WATER NOW blink", fontsize=15, fontweight="bold")
    fig.text(0.03, 0.955, "Baseline measured 2026-12-16 with a Keysight EDU34450A in series with board 4's cells: "
             f"sleep {pb.MEASURED_SLEEP_UA:.1f} uA, {pb.MEASURED_WAKE_MC:.2f} mC per wake, LED {pb.LED_MA} mA.\n"
             "Added cost = modelled listening current x how often each event would have happened in the stored history.\n"
             f"Typical case: the receiver answers within {LISTEN['typical'][1]:.2f} s. If answers take "
             f"{LISTEN['high'][1]:.1f} s with the CPU awake, the added cost is "
             f"+{sum(cost(144, 0, 0, 'high')):.2f} mAh/day.", color=mute, va="top")
    fig.savefig(path, dpi=140)


def main():
    base = measured_day()
    day = base["total"]
    lo, hi = (mah(pb.budget(NOW, s)["total"] * WAKES_PER_DAY) for s in pb.SLEEP_UA)
    print(f"Now (one fresh wake per 10 min), MEASURED: {day:.3f} mAh/day (wake {base['wake']:.3f}, "
          f"sleep {base['sleep']:.3f}); pre-measurement model {lo:.3f}-{hi:.3f}")
    scenarios = (("answered, not thirsty", 144, 0, 0), ("answered, WATER NOW all day", 144, 0, 144),
                 ("no receiver at all", 0, 26, 0))
    print(f"\n{'added mAh/day':30}{'typical':>9}{'':>6}{'high':>8}")
    for name, *n in scenarios:
        a, b = (sum(cost(*n, case)) for case in ("typical", "high"))
        print(f"{name:30}{a:>9.3f}{a / day:>6.0%}{b:>8.3f}{b / day:>6.0%}")
    ceiling = mah(144 * LISTEN_MAX_S * LISTEN["high"][0]) + cost(0, 0, 144)[1]
    print(f"{'ceiling: 1.5 s every wake':30}{'':>15}{ceiling:>8.3f}{ceiling / day:>6.0%}")

    results = {}
    for sensor in SENSORS:
        rows = load(CACHE / f"sensor{sensor}_raw.csv")
        wakes = reporting_wakes([r for r in rows if r["time"].date().isoformat() >= START.get(sensor, "")])
        days = replay(wakes, water_hours(sensor))
        n = {k: sum(d[k] for d in days.values()) for k in ("wakes", "open", "missed", "answered", "silent", "blinks")}
        scale = WAKES_PER_DAY / n["wakes"]
        mean = {c: sum(cost(n["answered"], n["silent"], n["blinks"], c)) * scale for c in LISTEN}
        # a part day (first, last, or next to a gap) is drawn at its daily rate; under 2 h is dropped
        out = {d: {**v, "cost": tuple(c * WAKES_PER_DAY / v["wakes"]
                                      for c in cost(v["answered"], v["silent"], v["blinks"]))}
               for d, v in days.items() if v["wakes"] >= 12}
        notes, run = [], []
        for d in sorted(out) + [None]:
            off = d and out[d]["open"] < 0.02 * out[d]["wakes"]
            if run and not (off and (d - run[-1]).days == 1):
                if len(run) >= 4:
                    text = "battery under 3800 mV: feature off, no cost" if len(run) > 14 else "under\n3800 mV"
                    notes.append((run[0], run[-1], text))
                run = []
            if off:
                run.append(d)
        results[sensor] = {"days": out, "mean": mean["typical"], "open": n["open"] / n["wakes"], "notes": notes}
        worst = max(out, key=lambda d: sum(out[d]["cost"]))
        print(f"\nSensor {sensor}, {min(days)} to {max(days)}: {n['wakes']} reporting wakes, "
              f"{n['open'] / n['wakes']:.0%} above the gate, {n['missed'] / n['wakes']:.1%} not heard, "
              f"{n['blinks'] / n['wakes']:.1%} blinking")
        print(f"  listens: {n['answered']} answered, {n['silent']} silent")
        print(f"  added on average {mean['typical']:.3f} mAh/day ({mean['typical'] / day:.0%}), high case "
              f"{mean['high']:.3f} ({mean['high'] / day:.0%}); costliest day {worst} {sum(out[worst]['cost']):.3f}")

    print("\nNo sun at all, 120 mAh, gate at about 45 % charge (generic LiPo curve, so 66 mAh is above it):")
    for name, add in (("typical, not thirsty", cost(144, 0, 0)), ("typical, WATER NOW all along", cost(144, 0, 144)),
                      ("high, WATER NOW all along", cost(144, 0, 144, "high"))):
        a = sum(add)
        print(f"  {name:30} full to 3800 mV: {66 / day:.0f} -> {66 / (day + a):.0f} days; "
              f"full to empty {120 / day:.0f} -> {66 / (day + a) + 54 / day:.0f} days")
    path = default_plot_dir(CACHE / "sensor10_raw.csv") / "water_blink_power.png"
    plot(results, base, path)
    print(f"\n{path}")


if __name__ == "__main__":
    main()
