"""Walk-forward comparison of temperature corrections on the MSV4 soil records.

Run after refreshing the receiver's raw caches. Each calendar day has its own
linear drying trend. Coefficients are frozen before the evaluation day starts.
"""
import argparse
import csv
import sys
from collections import defaultdict
from datetime import date, datetime, timedelta
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.dates as mdates
import numpy as np
from dateutil import tz

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as wm
from msv4_slope_rule_84h import WATER_LEFT, water_left_hourly


PACIFIC = tz.gettz("America/Los_Angeles")
DEFAULT = WATER_LEFT["TEMP_K"]
POINTS = 100 / WATER_LEFT["SPAN"]
OUT = wm.ROOT / "data/sensor_logs/studies/temperature"
# Documented soil runs, local times. Each tuple resets learning. Board 5's
# December pot transition time is unknown. End the first run at the half-pull
# and start the next at the maintainer's confirmation of the Begonia.
RUNS = {
    10: [("Alocasia", "10-08 22", "11-20 11", 13.72), ("Dugtrio", "12-13 18", None, 15.20)],
    11: [("Begonia", "10-15 18", "11-20 11", 13.74), ("Dugtrio", "12-13 19", None, 15.13)],
    12: [("Dugtrio", "12-13 19", None, 15.22)],
    14: [("Pothos", "12-04 22", "12-07 17", 23.97),
         ("Begonia before knock", "12-12 15", "12-13 12", 23.97),
         ("Begonia after knock", "12-13 13", None, 23.97)],
}


def local_time(stamp):
    return datetime.strptime("2026-" + stamp, "%Y-%m-%d %H").replace(tzinfo=PACIFIC)


def detrend(values, times):
    design = np.column_stack((np.ones(len(times)), times))
    return values - design @ np.linalg.lstsq(design, values, rcond=None)[0]


def score(raw, tip, clock, peak, k, history):
    errors = detrend(raw + k * (tip - 20), clock) * POINTS
    def rms(values):
        return np.sqrt(np.mean(values ** 2))
    # Independent daily comparison on a common wet floor. An additive floor
    # cancels from the change and largest upward excursion. Use actual trailing
    # hours, including yesterday's raw readings, exactly once k is known.
    line = np.array([-POINTS * np.median(y + k * (t - 20)) for y, t in history])
    line -= line[0]
    return (rms(errors), rms(errors[:peak+1]), rms(errors[peak+1:]),
            max(line - np.minimum.accumulate(line)), line)


def replay(sensor, name, hours, known_waterings, plot_day, min_swing):
    model = wm.run(hours)
    rule = water_left_hourly(model)
    dirty = np.zeros(len(hours), dtype=bool)
    events = {e["i"] for e in model["events"]} | {i for i, _, _ in rule["events"]}
    known_events = list(known_waterings)
    if sensor == 11 and name == "Dugtrio":
        known_events.append(local_time("12-13 20"))  # Soil pressed against board 2.
    for i, h in enumerate(hours):
        if any(h["t"] <= w < h["t"] + timedelta(hours=1) for w in known_events):
            events.add(i)
    for i in events:
        dirty[i:i+6] = True
    y, tip = np.full(len(hours), np.nan), np.full(len(hours), np.nan)
    by_day = defaultdict(list)
    for i, h in enumerate(hours):
        if rule["y"][i] is not None and model["state"][i] != "paused (return)":
            tip[i] = h["tip"]
            y[i] = rule["y"][i] - DEFAULT * (tip[i] - 20)
        by_day[h["t"].astimezone(PACIFIC).date()].append(i)
    results, example = [], None
    cross, strength, count = 0., 0., 0
    active = DEFAULT
    for day, slots in by_day.items():
        # Reject incomplete calendar days, DST transition, and days containing
        # a disturbance, including small steps detected by the balance model.
        if len(slots) != 24 or any(i in events for i in slots):
            continue
        idx = np.array([i for i in slots if not dirty[i] and np.isfinite(y[i])])
        if len(idx) < 20 or max(np.diff(idx)) > 2:
            continue
        clock, T, raw = idx - slots[0], tip[idx], y[idx]
        peak = int(np.argmax(T))
        if peak < 3 or peak > len(T)-4:
            continue
        if T[peak] - max(min(T[:peak]), min(T[peak+1:])) < min_swing:
            continue
        tr, yr = detrend(T, clock), detrend(raw, clock)
        information = tr @ tr
        if information < 1e-9:
            continue
        history = []
        for i in idx:
            prev = np.arange(max(0, i-5), i+1)
            prev = prev[np.isfinite(y[prev]) & ~dirty[prev]]
            history.append((y[prev], tip[prev]))
        candidate = -cross / strength if count else DEFAULT
        base, trial, live = [score(raw, T, clock, peak, k, history)
                             for k in (DEFAULT, candidate, active)]
        record = dict(sensor=sensor, run=name, date=str(day), prior_days=count, hours=len(idx),
                      warm_c=T[peak]-min(T[:peak]), cool_c=T[peak]-min(T[peak+1:]),
                      k_same_day=-(tr @ yr) / information, k_trial=candidate, k_active=active)
        for label, s in zip(("fixed", "trial", "active"), (base, trial, live)):
            for metric, value in zip(("rms", "prepeak_rms", "postpeak_rms", "bump"), s[:4]):
                record[label+"_"+metric] = value
        results.append(record)
        if day == plot_day:
            example = (clock, T, base[4], trial[4], live[4], candidate, active, count)
        # Only a completed, unseen day can promote yesterday's candidate.
        # Compare pre- and post-peak residuals separately. Allow fallback if
        # the fixed coefficient beats the active one on both parts of the day.
        if base[1] < live[1] and base[2] < live[2]:
            active, live = DEFAULT, base
        if count and trial[1] < live[1] and trial[2] < live[2]:
            active = candidate
        cross += tr @ yr
        strength += information
        count += 1
    return results, example


def plot(examples, day, path):
    fig, axes = plt.subplots(4, 2, figsize=(10, 9), sharex=True, layout="constrained",
                             gridspec_kw={"width_ratios": [2.6, 1]})
    for (left, right), sensor in zip(axes, RUNS):
        left.set_title(f"Probe {sensor-9}  ·  sensor {sensor}", loc="left", fontsize=11)
        data = examples.get(sensor)
        if data is None:
            left.text(.5, .5, "No qualifying cycle", transform=left.transAxes, ha="center")
            continue
        clock, T, base, trial, live, k, active, count = data
        left.axhline(0, color="#bbb", lw=.7)
        left.plot(clock, base, color="#c05c22", lw=2, label=f"Current  {DEFAULT:.3f}")
        left.plot(clock, trial, color="#166790", lw=2, label=f"Prior-day fit  {k:.3f}")
        if active not in (DEFAULT, k):
            left.plot(clock, live, color="#587d38", ls="--", label=f"Validated  {active:.3f}")
        left.legend(frameon=False, loc="lower left", fontsize=8)
        right.plot(clock, T, color="#654b82", lw=1.8)
        right.set_ylabel("Tip °C")
        left.set_ylabel("Change (pp)")
    for ax in axes.flat:
        ax.spines[["right","top"]].set_visible(False)
        ax.grid(axis="y", alpha=.18)
        ax.set_xticks([0, 6, 12, 18, 23])
    for ax in axes[-1]:
        ax.set_xlabel("Hour of day (Pacific)")
    fig.suptitle(f"Water left during warming and cooling  |  {day:%b %d, %Y}\n"
                 "Change since the first usable hour, with the same trailing six-hour median", fontsize=14)
    fig.savefig(path, dpi=155)
    plt.close(fig)


def plot_historical_pots(pots, path):
    """Show every evaluated day and the hourly trace for the largest fixed bump."""
    fig, axes = plt.subplots(2, 2, figsize=(12, 6.7), layout="constrained",
                             gridspec_kw={"width_ratios": [1.4, 1]})
    for (season, detail), (name, sensor, scored, example) in zip(axes, pots):
        days = [date.fromisoformat(r["date"]) for r in scored]
        worst = max(scored, key=lambda r: r["fixed_bump"])
        selected = date.fromisoformat(worst["date"])
        before = [r["fixed_bump"] for r in scored]
        after = [r["active_bump"] for r in scored]
        season.vlines(days, after, before, color="#a8aab0", lw=1.3)
        season.scatter(days, before, facecolors="white", edgecolors="#b45a26", s=49, zorder=3)
        season.scatter(days, after, color="#116587", s=14, zorder=4)
        season.set_title(f"{name}  ·  Probe {sensor-9}  ·  {len(days)} scored days", loc="left")
        season.set_ylabel("Largest rise (percentage points)")
        season.xaxis.set_major_locator(mdates.WeekdayLocator(byweekday=mdates.MO, interval=1))
        season.xaxis.set_major_formatter(mdates.DateFormatter("%b %d"))
        season.set_ylim(-.07, 1.08)
        clock, _, baseline, _, active, _, k, _ = example
        detail.plot(clock, baseline, color="#b45a26", lw=2.2, label=f"Fixed  {DEFAULT:.3f}")
        detail.plot(clock, active, color="#116587", lw=2.2, label=f"Validated  {k:.3f}")
        detail.set_title(f"{selected:%b %d}  ·  largest original bump", loc="left")
        detail.set_ylabel("Water-left change (points)")
        detail.set_xticks([0, 6, 12, 18, 23])
        detail.legend(frameon=False, fontsize=9)
    axes[1, 0].set_xlabel("Scored warm–cool days, 2026")
    axes[1, 1].set_xlabel("Hour of day (Pacific)")
    for ax in axes.flat:
        ax.spines[["right", "top"]].set_visible(False)
        ax.grid(axis="y", alpha=.2)
    fig.suptitle("Water-left rebounds in the original two pots\n"
                 "Orange shows the fixed correction. Blue uses the coefficient validated on earlier days.",
                 fontsize=14)
    fig.savefig(path, dpi=155)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--through", type=date.fromisoformat, default=date(2026, 12, 15))
    parser.add_argument("--min-swing", type=float, default=1.0)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--historical-pots", action="store_true",
                        help="Also chart all scored days for the original Alocasia and Begonia runs.")
    args = parser.parse_args()
    stop = datetime.combine(args.through + timedelta(days=1), datetime.min.time(), PACIFIC)
    records, examples = [], {}
    pots = []
    for sensor, runs in RUNS.items():
        rows = wm.cloud_hour_rows(sensor, end=stop)
        for name, start, end, air in runs:
            a = local_time(start)
            b = min(stop, local_time(end)) if end else stop
            run = [r for r in rows if a.timestamp() <= r["hour"]*3600 < b.timestamp()]
            if not run:
                continue
            waterings = wm.pot_truth(sensor)[1] if name in ("Alocasia", "Begonia") else []
            hours = wm.hours_from_cloud_rows(run, air)
            scored, example = replay(sensor, name, hours, waterings,
                                     args.through, args.min_swing)
            records.extend(scored)
            if example:
                examples[sensor] = example
            if args.historical_pots and name in ("Alocasia", "Begonia"):
                held_out = [r for r in scored if r["prior_days"]]
                if held_out:
                    worst = max(held_out, key=lambda r: r["fixed_bump"])
                    _, trace = replay(sensor, name, hours, waterings, date.fromisoformat(worst["date"]),
                                      args.min_swing)
                    pots.append((name, sensor, held_out, trace))
    if not records:
        parser.exit(1, "No qualifying warm-cool days in this interval.\n")
    args.out.mkdir(parents=True, exist_ok=True)
    with (args.out / "water_left_thermal_days.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=records[0])
        writer.writeheader()
        writer.writerows(records)
    plot(examples, args.through, args.out / "water_left_thermal_replay.png")
    if pots:
        plot_historical_pots(pots, args.out / "water_left_thermal_historical_pots.png")


if __name__ == "__main__":
    main()
