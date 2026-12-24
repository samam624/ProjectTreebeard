"""Offline WATER NOW experiment. Apply an existing depth classification to the watering clock."""
from collections import Counter
from copy import copy
from datetime import datetime, timedelta
from math import exp, log
from pathlib import Path
from statistics import median
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msv4_slope_rule_84h as rule
import msv4_watering_model as wm


def undo_depth_resets(model, settle=False):
    # A depth label can be used only after its confirmation sample arrives.
    # A watering also requires post samples. On a streaming host, hold the
    # pending decision until both are available. Raw channels still drive
    # physical context and the existing water-left gate.
    events = rule.water_left_hourly(model)["events"]
    depths = {k for k, kind, dy in events if kind == "depth" and dy < 0}
    cs = model["cs"]
    corrected = cs.copy()
    segments, removed = [], []
    for idx, orig in enumerate(model["segments"]):
        seg = copy(orig)
        seg.waterings = []
        segments.append(seg)
        corrections = set()
        for w in orig.waterings:
            matches = [k for k in (w.i, w.i - 1, w.i + 1) if k in depths and k > seg.start
                       and all(cs[j] is not None for j in (k - 1, k, k + 1))]
            if matches:
                corrections.add(matches[0])
                removed.append(w.i)
            else:
                seg.waterings.append(w)
        end = model["segments"][idx + 1].start if idx + 1 < len(model["segments"]) else len(cs)
        gain, offset = 1., 0.
        pending = None
        waterings = {w.i for w in seg.waterings}
        for i in range(seg.start, end):
            if i in corrections:
                before, after = (model["hours"][j]["cs"] for j in (i - 1, i + 1))
                if settle:
                    # Use the existing six-hour step refractory interval. Predict
                    # ordinary C drift from the preceding hours while contact settles.
                    start = max(seg.start + 1, i - rule.WATER_LEFT["REFRACTORY_H"])
                    diffs = [cs[j] - cs[j - 1] for j in range(start, i)
                             if cs[j] is not None and cs[j - 1] is not None]
                    pending = (i, before, corrected[i - 1], gain, median(diffs)) if diffs else None
                gain *= after / before
                offset = corrected[i - 1] - cs[i + 1] / gain
                corrected[i] = corrected[i - 1]
            elif cs[i] is not None:
                corrected[i] = cs[i] / gain + offset
            if pending:
                k, before, anchor, prev_gain, drift = pending
                elapsed = i - k + 1
                expected = before + elapsed * drift
                if i in waterings or cs[i] is None or expected <= 0 or model["ctx"][i] != "soil":
                    pending = None
                else:
                    corrected[i] = anchor + elapsed * drift / prev_gain
                    if elapsed == rule.WATER_LEFT["REFRACTORY_H"]:
                        gain = prev_gain * model["hours"][i]["cs"] / expected
                        offset = corrected[i] - cs[i] / gain
                        pending = None
    return {**model, "cs": corrected, "segments": segments}, removed


def push(hours, at, rc_factor, mixed):
    # Reverse the magnitude of the recorded half-pull. The product mismatch
    # and half-hour onset are independent stresses, not measured pushes.
    result = hours[:at]
    for i in range(at, len(hours)):
        h = hours[i].copy()
        fraction = 0.5 if mixed and i == at else 1.
        for key, factor in (("cs", 1.7), ("cm", 1.35), ("rsoil", rc_factor / 1.7)):
            if h[key] is not None:
                h[key] *= exp(fraction * log(factor))
        if h["y"] is not None:
            h["y"] += fraction * 1900
        result.append(h)
    return result


def first_alert(states, a, b):
    return next((i for i in range(a, b) if states[i] in ("water now", "overdue")), None)


def reversed_pull_profile():
    # Use the documented 23.7825 pF air reference for this sensor's cloud
    # replay. Retain the observed channel mismatch and six-hour settling tail.
    hours = wm.hours_from_cloud_rows(wm.cloud_hour_rows(14), 23.7825)
    by_time = {h["t"]: h for h in hours}
    stamp = datetime.fromisoformat("2026-12-07T16:00:00-08:00")
    before = by_time[stamp]
    profile = []
    for elapsed in range(1, 7):
        after = by_time[stamp + timedelta(hours=elapsed)]
        factors = {key: before[key] / after[key] for key in ("cs", "cm", "rsoil")}
        profile.append((factors, before["y"] - after["y"]))
    return profile


def inject_profile(hours, at, profile):
    result = hours[:at]
    for i in range(at, len(hours)):
        h = hours[i].copy()
        factors, offset = profile[min(i - at, len(profile) - 1)]
        for key, factor in factors.items():
            if h[key] is not None:
                h[key] *= factor
        if h["y"] is not None:
            h["y"] += offset
        result.append(h)
    return result


def compare(sensor, profile, settle):
    rows = wm.cloud_hour_rows(sensor, end=wm.SOIL_END[sensor])
    hours = wm.hours_from_cloud_rows(rows)
    base = wm.run(hours)
    fixed, removed = undo_depth_resets(base, settle)
    ref = rule.slope_hourly(base)["state"]
    starts = [w.i for seg in base["segments"] for w in seg.waterings]
    print(f"Sensor {sensor}: {len(starts)} original waterings, {len(removed)} suppressed,"
          f" {sum(a != b for a, b in zip(ref, rule.slope_hourly(fixed)['state']))} changed card hours")
    tallies = {}
    delays = {}
    for start, end in zip(starts, starts[1:] + [len(hours)]):
        target = first_alert(ref, start, end)
        for age in (43, 100, 140):
            at = start + age
            if at + 5 >= end:
                continue
            for factor in (1., 0.97, 1.03, 0.92, 1.08, "reversed pull"):
                for mixed in ((False,) if factor == "reversed pull" else (False, True)):
                    tally = tallies.setdefault(factor, Counter())
                    delta = delays.setdefault(factor, [])
                    source = hours[:end + 24]
                    record = (inject_profile(source, at, profile) if factor == "reversed pull"
                              else push(source, at, factor, mixed))
                    m = wm.run(record)
                    repaired, removed = undo_depth_resets(m, settle)
                    waterings = [w.i for seg in m["segments"] for w in seg.waterings]
                    kept = [w.i for seg in repaired["segments"] for w in seg.waterings]
                    reset = any(abs(i - at) <= 2 for i in waterings)
                    tally["cases"] += 1
                    tally["reset"] += reset
                    tally["repaired"] += reset and any(abs(i - at) <= 2 for i in removed)
                    if end < len(hours):
                        tally["next"] += 1
                        tally["next_seen"] += any(abs(i - end) <= 2 for i in kept)
                    old = first_alert(rule.slope_hourly(m)["state"], start, end)
                    new = first_alert(rule.slope_hourly(repaired)["state"], start, end)
                    if target is not None:
                        tally["due"] += 1
                        tally["old_alert"] += old is not None
                        tally["new_alert"] += new is not None
                        if new is not None:
                            delta.append(new - target)
                            if factor in (1., "reversed pull"):
                                # Verify this alert using only the data the card would
                                # have when it fired, and check the immediately prior hour.
                                for stop in (new, new + 1):
                                    prefix, _ = undo_depth_resets(wm.run(record[:stop]), settle)
                                    status = rule.slope_hourly(prefix)["state"][-1]
                                    if (status in ("water now", "overdue")) != (stop == new + 1):
                                        raise AssertionError((sensor, age, mixed, stop, status))
                                tally["prefix_verified"] += 1
                    else:
                        tally["added"] += new is not None
    for factor, tally in tallies.items():
        delta = delays[factor]
        print(f"RC x{factor}: {dict(tally)}; alert timing min/median/max (h):",
              (min(delta), median(delta), max(delta)) if delta else None)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--settle", action="store_true", help="allow six hours for disturbed contact to settle")
    args = parser.parse_args()
    profile = reversed_pull_profile()
    for sensor in (11, 10):
        compare(sensor, profile, args.settle)
