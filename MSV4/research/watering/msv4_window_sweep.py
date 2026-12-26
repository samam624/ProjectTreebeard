"""Offline MSV4 window sweep on the two archived soil seasons.

Run with the same cached histories and Python environment as msv4_per_watering_span.py.
Keep the default 20% line, 12 h hold, 25% gate and settling periods. Scale percentages
use that script's weighed anchors. Only use completed hourly buckets at each weighing.
"""
from datetime import timedelta
from statistics import mean, median

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_per_watering_span as span
import msv4_slope_rule_84h as rule
import msv4_watering_model as wm


def variants(m):
    yield "current", rule.slope_hourly(m)
    for minimum in (6, 3):
        yield f"floor{minimum}", rule.slope_hourly(m, water_params=dict(rule.WATER_LEFT, FLOOR_MIN=minimum))
    for show in (3, 1):
        yield f"RC{show}", rule.slope_hourly(m, water_params=dict(rule.WATER_LEFT, SHOW_H=show))
    for width, lag in [(24, 24), (12, 24), (6, 24), (8, 16), (6, 12)]:
        params = dict(rule.SLOPE, WINDOW_H=width, LAG_H=lag, REF_AT_H=12+width+lag,
                      MIN_PER_WINDOW=(width+2)//3)
        yield f"C{width}/{lag}", rule.slope_hourly(m, params)


def report(sensor):
    hours, _, _, _, scale, _, _ = span.analyse(sensor)
    runs = dict(variants(wm.run(hours)))
    base = runs["current"]
    starts = [i for i, k in enumerate(base["cycle"]) if i == k]
    cycles = list(zip(starts, starts[1:] + [len(hours)]))
    print(span.NAMES[sensor], "cycle starts UTC", *(hours[i]["t"].strftime("%m-%d") for i in starts))
    # Compare raw water-left estimates on identical weighed samples, before card clipping.
    pairs = []
    for t, pct, *_ in scale:
        i = next((j for j, h in enumerate(hours) if h["t"]+timedelta(hours=1) <= t
                  < h["t"]+timedelta(hours=2)), None)
        if i is not None and all(r["left"][i] is not None for r in runs.values()):
            pairs.append((i, pct))

    def changes(key):
        return [i for a, b in cycles for i in range(a+13, b)
                if all(None not in r[key][i-1:i+1] for r in runs.values())]

    left, ratio = changes("left"), changes("ratio")
    print("weighings", len(pairs), "paired hourly changes (left, ratio)", len(left), len(ratio))
    print("variant   first RC index, rate h (median/max)  scale MAE  mean abs hourly change (left, ratio)  ratio MAE  alert h")
    for name, r in runs.items():
        first, alerts = [], []
        for a, b in cycles:
            first.append(next(i-a for i in range(a, b) if r["ratio"][i] is not None))
            alerts.append(next((str(i-a) for i in range(a, b) if r["state"][i] == "water now"), "-"))
        err = mean(abs(r["left"][i]-p) for i, p in pairs) if pairs else float("nan")
        dl = mean(abs(r["left"][i]-r["left"][i-1]) for i in left)
        dr = mean(abs(r["ratio"][i]-r["ratio"][i-1])*100 for i in ratio)
        delta = mean(abs(r["ratio"][i]-base["ratio"][i])*100 for i in ratio)
        initial = next(i for i, v in enumerate(r["left"]) if v is not None)
        print(f"{name:9} {initial:5} {median(first):4g}/{max(first):3} {err:20.2f} {dl:13.3f} {dr:10.2f} {delta:10.2f}    ", *alerts)


if __name__ == "__main__":
    for s in (10, 11):
        report(s)
