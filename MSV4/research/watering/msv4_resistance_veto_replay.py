"""Replay the proposed 50% resistance-rate veto against both WATER NOW rules."""
import argparse
from collections import Counter
from datetime import timedelta
from math import log
from pathlib import Path
from statistics import linear_regression, median
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_rate_level_stall_test as stalls
import msv4_slope_rule_84h as slope
import msv4_slope_vs_scale as scale
import msv4_watering_model as model


def thermal_check(hours, ctx, cycles):
    # Independent descriptive check. Centre each channel separately, as in the
    # original study. Never centre across a watering or a missing soil hour.
    samples = []
    for start, end in cycles:
        series = []
        for i in range(start, end):
            h = hours[i]
            r, c, t = h["rsoil"], h["cs"], h["tip"]
            row = None
            if ctx[i] == "soil" and r and r > 0 and c and c > 0 and t is not None:
                row = (t, log(r), log(c), log(r / c), log(r * c))
            series.append(row)
        for j in range(12, len(series) - 11):
            window = series[j - 12:j + 12]
            if None not in window:
                samples.append([x - median(col) for x, col in zip(series[j], zip(*window))])
    temp, *signals = zip(*samples)
    print("Thermal slopes, %/C (ln R, ln C, ln R/C, ln RC):",
          *(round(100 * linear_regression(temp, channel).slope, 3) for channel in signals),
          f"({len(temp)} complete windows)")


def alerts(hours, start, previous_wettest):
    m = model.run(hours)
    live = slope.slope_hourly(m, use_left=False)
    built = slope.slope_hourly(m)
    # Keep the underlying slope available after an alert would normally latch.
    params = {**slope.SLOPE, "LEVEL": -float("inf"), "BACKSTOP_H": len(hours) + 1}
    c_ratio = slope.slope_hourly(m, params, use_left=False)["ratio"]
    negative_log_r = [-log(h["rsoil"]) if h["rsoil"] and h["rsoil"] > 0 else None for h in hours]
    r_ratio = slope.slope_hourly({**m, "cs": negative_log_r}, params, use_left=False)["ratio"]
    level, wet = stalls.levels(hours, m, start, len(hours))
    wettest = max(previous_wettest, wet)
    first = dict.fromkeys(("live", "built", "resistance", "relative_gain"))
    held = 0
    reference = start + params["REF_AT_H"]
    for i in range(start, len(hours)):
        if live["cycle"][i] != start:
            break
        for key, run in (("live", live), ("built", built)):
            if first[key] is None and run["state"][i] in ("water now", "overdue"):
                first[key] = i
        held = held + 1 if c_ratio[i] is not None and c_ratio[i] <= slope.SLOPE["LEVEL"] else 0
        # Freeze the R reference at 84 h. Missing/nonpositive reference or
        # missing current R falls back to the original slope-only decision.
        allowed = i < reference or r_ratio[reference] is None or r_ratio[i] is None or r_ratio[i] <= 0.50
        if first["resistance"] is None and (
            (held >= slope.SLOPE["HOLD_H"] and allowed) or i - start >= slope.SLOPE["BACKSTOP_H"]
        ):
            first["resistance"] = i
        # Pot-specific change in C per unit change in ln R, relative to that
        # same gain at 84 h. Avoid division when drying almost stops.
        gain_low = (i >= reference and r_ratio[reference] is not None
                    and r_ratio[i] is not None and r_ratio[i] > 0
                    and c_ratio[i] is not None and 0 <= c_ratio[i] <= 0.5 * r_ratio[i])
        if first["relative_gain"] is None and (
            (held >= slope.SLOPE["HOLD_H"] and gain_low) or i - start >= slope.SLOPE["BACKSTOP_H"]
        ):
            first["relative_gain"] = i
    return first, r_ratio, level, wettest, built["left"]


def scale_ratio(weights, waterings, start, at):
    if not waterings:
        return None
    event = min(waterings, key=lambda t: abs(t - start))
    if abs(event - start) > timedelta(hours=6):
        return None
    ref = None
    for h in range(84, 109):
        ref = scale.scale_rate(weights, waterings, event + timedelta(hours=h))
        if ref is not None:
            break
    current = scale.scale_rate(weights, waterings, at)
    return current / ref if ref and current is not None else None


def replay(sensor, cloud):
    if cloud:
        rows = model.cloud_hour_rows(sensor, end=model.SOIL_END[sensor])
        hours = model.hours_from_cloud_rows(rows)
    else:
        hours = model.load_hours(sensor, end=model.SOIL_END[sensor])
    m = model.run(hours)
    bounds = sorted({s.start for s in m["segments"]} | {w.i for s in m["segments"] for w in s.waterings})
    starts = {w.i for s in m["segments"] for w in s.waterings}
    cycles = [(a, b) for a, b in zip(bounds, bounds[1:] + [len(hours)]) if a in starts]
    print(f"Sensor {sensor} ({'cloud hourly' if cloud else 'raw cache'})")
    thermal_check(hours, m["ctx"], cycles)
    counts, wettest = Counter(), 0
    weights, waterings = model.pot_truth(sensor)
    for start, end in cycles:
        first, r_ratio, _, new_wettest, _ = alerts(hours[:end], start, wettest)
        live = first["live"]
        scale_value = scale_ratio(weights, waterings, hours[start]["t"], hours[live]["t"]) if live else None
        print(model.local(hours[start]["t"]).date(), end - start, "h; live / built / resistance / relative gain:",
              *(None if t is None else t - start for t in first.values()),
              "R and scale ratios at live:", None if live is None or r_ratio[live] is None else round(r_ratio[live], 3),
              None if scale_value is None else round(scale_value, 3))
        for delay, speed in stalls.STALLS:
            if start + delay >= end:
                continue
            record = stalls.stalled(hours, start, end, delay, speed)
            hits, _, levels, peak, left = alerts(record, start, wettest)
            counts["spells"] += 1
            for name, hit in hits.items():
                if hit is not None:
                    counts[name, "alerts"] += 1
                    if levels[hit] is None:
                        counts[name, "unknown"] += 1
                    else:
                        share = levels[hit] / peak
                        counts[name, "wet"] += share > stalls.TOO_WET
                        counts[name, "wet_rounded"] += round(share, 2) > stalls.TOO_WET
                        if name == "built":
                            print(f"  built stall hit: start +{delay}h, speed {speed}, alert +{hit - start}h,"
                                  f" C share {share:.4f}, water-left index {left[hit]}")
        wettest = new_wettest
    print(counts["spells"], "stalls; first alerts / above 40% of wettest C / rounded above 40% / unscored:")
    for name in first:
        print(name, *(counts[name, key] for key in ("alerts", "wet", "wet_rounded", "unknown")))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cloud", action="store_true", help="derive soil C from hourly input medians")
    args = parser.parse_args()
    for sensor_id in (11, 10):
        replay(sensor_id, args.cloud)
