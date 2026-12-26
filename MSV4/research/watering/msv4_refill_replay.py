"""Test a within-cycle stored-moisture check against recorded and time-stretched drydowns.

Run with Python 3.11 from the raw-history cache used by msv4_watering_model.
The simulated spell holds the pot earlier on its recorded trajectory for 72 hours.
Score a premature alert against the corresponding point on that original trajectory.
This measures sensitivity to a stall, not plant health.
"""
from collections import Counter
from datetime import timedelta
from pathlib import Path
from statistics import median
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as slope
import msv4_watering_model as model


def first_alerts(hours, start):
    run = model.run(hours)
    watering = next((w for s in run["segments"] for w in s.waterings if w.i == start), None)
    if watering is None:
        raise ValueError(f"Could not reproduce watering at hour {start}")
    # Keep ratios after the baseline would fire, so a held alert can be released.
    params = {**slope.SLOPE, "LEVEL": -float("inf"), "BACKSTOP_H": len(hours) + 1}
    ratio = slope.slope_hourly(run, params)["ratio"]
    alerts = {}
    holds = Counter()
    for i in range(start + params["REF_AT_H"], len(hours)):
        recent = [run["ys"][j] for j in range(i - 23, i + 1)
                  if run["ctx"][j] == "soil" and run["ys"][j] is not None]
        remaining = None
        if (watering.confirmed and watering.settled is not None and watering.pre is not None
                and watering.settled - watering.pre >= model.STEP_FLOOR and len(recent) >= 8):
            remaining = (median(recent) - watering.pre) / (watering.settled - watering.pre)
        for limit in (None, 0.5, 0.25):
            slow = ratio[i] is not None and ratio[i] <= slope.SLOPE["LEVEL"]
            plausible = limit is None or (remaining is not None and remaining <= limit
                                           and run["ctx"][i] == "soil" and run["ys"][i] is not None
                                           and run["state"][i] != "paused (return)")
            holds[limit] = holds[limit] + 1 if slow and plausible else 0
            if holds[limit] == params["HOLD_H"] and limit not in alerts:
                alerts[limit] = i
    return alerts


def slow_spell(hours, start, end, at, speed):
    source = list(range(start + at))
    pos = start + at
    for _ in range(72):
        if int(pos) >= end:
            break
        source.append(int(pos))
        pos += speed
    source.extend(range(int(pos), end))
    record = [{**hours[j], "t": hours[0]["t"] + timedelta(hours=i)} for i, j in enumerate(source)]
    return record, source


def main():
    for sensor in (10, 11):
        rows = model.cloud_hour_rows(sensor, end=model.SOIL_END[sensor])
        hours = model.hours_from_cloud_rows(rows, model.auto_air_cd(rows) or 23.7825)
        run = model.run(hours)
        segments = run["segments"]
        weights, waterings = model.pot_truth(sensor)
        # Independent cross-check on the source trajectory. The scale reference
        # is a historical mass, not an agronomic target. Leave unlabelled hours unknown.
        target = model.TARGETS[sensor][0]
        scale = model.truth_by_hour(dict(model=run, weighings=weights, waterings=waterings, target=target))
        counts = Counter()
        print(f"Sensor {sensor}: hours after watering (rate only / 50% / 25% remaining)")
        for k, segment in enumerate(segments):
            starts = [w.i for w in segment.waterings]
            stop = segments[k + 1].start if k + 1 < len(segments) else len(hours)
            for w, end in zip(starts, starts[1:] + [stop]):
                real = first_alerts(hours[:end], w)
                print(hours[w]["t"].date(), [real[t] - w if t in real else None for t in (None, 0.5, 0.25)])
                for at in (60, 84, 108):
                    if w + at >= end:
                        continue
                    for speed in (0.1, 0.3):
                        record, source = slow_spell(hours, w, end, at, speed)
                        hit = first_alerts(record, w)
                        counts["spells"] += 1
                        for limit in (None, 0.5, 0.25):
                            if limit in hit:
                                counts[limit, scale[source[hit[limit]]] or "unknown"] += 1
                            if limit in hit and source[hit[limit]] < real.get(None, end):
                                counts[limit, "premature"] += 1
                            if None in real and limit not in hit:
                                counts[limit, "missed"] += 1
        print(f'{counts["spells"]} simulated spells; premature / lost original alerts / '
              f'first alert above, below or unknown vs historical {target:g} g:')
        for t in (None, 0.5, 0.25):
            print(t, *(counts[t, col] for col in ("premature", "missed", "ok", "water", "unknown")))


if __name__ == "__main__":
    main()
