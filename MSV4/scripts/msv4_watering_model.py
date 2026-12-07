"""Offline test of a multi-signal "when to water" model on the MSV4 soil records.

The model, hour by hour, using only what was known at that hour (causal):

1. Context gates. Each hour is IN SOIL, AIR (open verdict, or Cm < 8 pF with Rsoil above 30 kohm,
   which is what the blade reads in air), HOT (tip more than 6 C above its 3-day in-soil median,
   or above 32 C: sun, a hot bath, a charging trip), or a GAP (no readings). RSSI more than 12 dB
   off its 3-day median is flagged MOVED (informational only). Decisions are held through AIR, HOT
   and GAP hours; the timer keeps running.
2. Events. A step in the stored moisture number is a change of more than max(10 x hourly noise,
   500 units) between the 4 hours before and the 3 hours from the step. Each step is classified:
     insertion  the hours before it were AIR or GAP (going into soil or a cup is not a watering)
     heat       the step hours are HOT
     watering   the number rose AND derived soil capacitance rose with it
     shift      anything else (a knock, a reseat): spliced out, so the record stays continuous
   A return to soil after an absence is spliced onto the level before it (less the drying a
   rate would have done meanwhile) when the probe had been in that soil 24 h or more and was out
   48 h or less; otherwise it starts a new segment that must be taught again.
3. Teaching. The first two waterings of a segment teach: the level the user watered at (P), the
   level 12-24 h after (S, settled), the step S - P, the interval to the next watering, and the
   drying rate 24 h before the watering relative to the rate just after settling.
4. Four estimators of how much of the usable drop remains (f = 1 just watered, 0 at the taught
   level). "Water now" when f <= 0.075 (the region's 0.925 point), "overdue" at f <= -0.12:
     E1 fixed line      f = (L - line) / (Sref - line), line = mean taught P   (as region.ts)
     E2 cycle-relative  line moves with this cycle's settled level: S_c - mean taught step
     E3 timer           1 - elapsed / (taught interval x this step / taught step)
     E4 drying rate     the 24-h drying rate relative to its value just after settling
   The original four estimators are retained as replay controls. The revised verdict uses the
   fixed line and timer. When settled capacitance is still in the dry half of the taught range,
   it estimates the shorter interval from the refill and the deficit carried into that watering.

Scored against the scale: the true "water now" moment of a cycle is when the weighed pot crosses
the mean weight the user watered at in the teaching waterings. Everything is offline; nothing
here runs on the receiver or in the cloud.

    python MSV4/scripts/msv4_watering_model.py --self-test
    python MSV4/scripts/msv4_watering_model.py [--out DIR]
"""
from __future__ import annotations

import argparse
import copy
import csv
import json
import math
import statistics
import sys
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msv4_experimental_moisture as reading  # noqa: E402
import msv4_moisture_competition as comp  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
FLEET = ROOT / "MSV3" / "fleet.json"
OUT_DIR = ROOT / "data" / "sensor_logs" / "studies" / "watering-model"

AIR_CM_PF = 8.0
AIR_RSOIL_OHM = 30000.0
HOT_ABOVE_C = 6.0
HOT_ABS_C = 32.0
MOVED_DB = 12.0
CONTEXT_HOURS = 72
STEP_PRE_H = 4
STEP_POST_H = 3
STEP_SIGMA = 10.0
STEP_FLOOR = 500.0
NOISE_FLOOR = 25.0
SETTLE_H = (12, 24)
SPLICE_MIN_AGE_H = 24
SPLICE_MAX_GAP_H = 48
RETURN_SETTLE_H = 3
TEACH = 2
F_OPEN = 0.075
F_OVERDUE = -0.12
PARTIAL_FILL = 0.5   # settled in the lower half of this pot's taught capacitance range
ESTIMATORS = ("E1 fixed line", "E2 cycle-relative", "E3 timer", "E4 drying rate")
REVISED = "Refill-aware"


def med(values, minimum=1):
    values = [v for v in values if v is not None]
    return statistics.median(values) if len(values) >= minimum else None


# ----------------------------------------------------------------------------- data

def load_hours(sensor: int, path: Path | None = None, *, end: datetime | None = None) -> list[dict]:
    """Hourly medians of every channel, one dict per clock hour from first to last reading."""
    path = path or reading.history_csv(sensor)
    buckets: dict[datetime, list[tuple[dict, dict | None]]] = {}
    with path.open(encoding="utf-8") as handle:
        for record in csv.DictReader(handle):
            stamp = record["timestamp_iso"].replace(" ", "T")
            if stamp.endswith("+00"):
                stamp += ":00"
            when = datetime.fromisoformat(stamp).astimezone(timezone.utc)
            if end is not None and when >= end:
                continue
            hour = when.replace(minute=0, second=0, microsecond=0)
            buckets.setdefault(hour, []).append((record, reading.parse(record)))
    hours = []
    start, end = min(buckets), max(buckets)
    t = start
    while t <= end:
        items = buckets.get(t, [])
        rows = [r for _, r in items if r]
        rec = [x for x, _ in items]
        soil = [comp._soil(r) for r in rows]
        hours.append({
            "t": t,
            "n": len(rec),
            "open": (sum(1 for r in rows if r["open"]) + sum(1 for x, r in items if r is None and x.get("moisture") == "0"))
                    / len(rec) if rec else None,
            "y": med([r["stored"] for r in rows if not r["open"]]),
            "cs": med([s[0] for s in soil if s]),
            "cm": med([r["cm"] for r in rows]),
            "rsoil": med([r["rsoil"] for r in rows if r["rsoil"]]),
            "tip": med([int(x["board_temp_quarter_c"]) / 4 for x in rec if x.get("board_temp_quarter_c")]),
            "mv": med([int(x["raw_battery_mv"]) for x in rec if x.get("raw_battery_mv")]),
            "rssi": med([int(x["rssi"]) for x in rec if x.get("rssi")]),
        })
        t += timedelta(hours=1)
    return hours


def pot_truth(sensor: int) -> tuple[list[dict], list[datetime]]:
    """(weighings without standing saucer water, watering times) for the sensor's pot."""
    if sensor == 10:
        weighings, waterings = comp.load_pot(10)
        merged = comp.merge_repeats(weighings, waterings)
        return [w for w in merged if w["saucer"] is False and not w.get("excluded")], waterings
    fleet = json.loads(FLEET.read_text(encoding="utf-8"))
    board = next(b for b in fleet["msv4_boards"]["boards"] if b.get("sensor_id") == sensor)
    state = board["physical_state"]
    waterings = [datetime.fromisoformat("2026-10-27T12:29:00-07:00")] + [
        datetime.fromisoformat(e["at"]) for e in state["watering_events"]["events"] if "at" in e]
    weighings = [{"time": datetime.fromisoformat(w["at"]), "grams": float(w["grams"])}
                 for w in state["mass"]["weighings"] if not w.get("post_watering")]
    return weighings, sorted(waterings)


# ----------------------------------------------------------------------------- model

@dataclass
class Watering:
    i: int
    t: datetime
    pre: float
    step_raw: float
    settled: float | None = None
    rate_settle: float | None = None
    rate_before_next: float | None = None
    next_i: int | None = None
    teaches: bool = False
    pre_cs: float | None = None
    settled_cs: float | None = None
    dry_cs_rate: float | None = None


@dataclass
class Segment:
    start: int
    waterings: list = field(default_factory=list)
    taught: dict | None = None
    uncertain: bool = False


def run(hours: list[dict], end_utc: datetime | None = None) -> dict:
    n = len(hours)
    ctx = ["gap"] * n
    moved = [False] * n
    for i, h in enumerate(hours):
        if end_utc and h["t"] >= end_utc:
            ctx[i] = "gap"
            continue
        if not h["n"]:
            continue
        air = (h["open"] or 0) >= 0.5 or h["y"] is None or (
            h["cm"] is not None and h["cm"] < AIR_CM_PF and (h["rsoil"] is None or h["rsoil"] > AIR_RSOIL_OHM))
        ctx[i] = "air" if air else "soil"
    for i, h in enumerate(hours):
        if ctx[i] != "soil" or h["tip"] is None:
            continue
        past = [hours[j]["tip"] for j in range(max(0, i - CONTEXT_HOURS), i) if ctx[j] == "soil" and hours[j]["tip"] is not None]
        base = med(past)
        if h["tip"] > HOT_ABS_C or (base is not None and len(past) >= 12 and h["tip"] - base > HOT_ABOVE_C):
            ctx[i] = "hot"
    for i, h in enumerate(hours):
        past = [hours[j]["rssi"] for j in range(max(0, i - CONTEXT_HOURS), i) if hours[j]["rssi"] is not None]
        if h["rssi"] is not None and len(past) >= 12 and abs(h["rssi"] - med(past)) > MOVED_DB:
            moved[i] = True

    offset = 0.0
    cs_offset = 0.0
    cs = [None] * n
    ys = [None] * n                       # spliced number
    events = []
    segments: list[Segment] = []
    seg: Segment | None = None
    last_soil = None                      # index of the last in-soil hour
    skip_until = -1
    pending_return = None                 # (i_return, level_before, rate_before, i_last)

    def soil_window(a, b):
        return [ys[j] for j in range(max(0, a), min(n, b)) if ctx[j] == "soil" and ys[j] is not None]

    def noise(i):
        vals = [hours[j]["y"] for j in range(max(0, i - CONTEXT_HOURS), i) if ctx[j] == "soil" and hours[j]["y"] is not None]
        diffs = [b - a for a, b in zip(vals, vals[1:])]
        if len(diffs) < 6:
            return 100.0
        m = statistics.median(diffs)
        return max(NOISE_FLOOR, 1.4826 * statistics.median(abs(d - m) for d in diffs))

    def rate24(i):
        a = med(soil_window(i - 2, i + 1))
        b = med(soil_window(i - 26, i - 23))
        if a is None or b is None or seg is None:
            return None
        if any(w.i > i - 26 for w in seg.waterings if w.i <= i):
            return None
        return (a - b) / 24.0

    def return_change(last, now, since, series):
        """Use a previous drydown at the same clock hours with the closest tip-temperature change."""
        def change(values, lag):
            a = values[last-lag-2:last-lag+1]
            b = values[now-lag-1:now-lag+1]
            if None not in a and None not in b:
                return med(b) - med(a)
            return None

        tip_change = change(tips, 0)
        candidates = []
        for lag in range(24, CONTEXT_HOURS + 1, 24):
            if last - lag - 2 < since or now - lag >= last:
                continue
            if any(c != "soil" for c in ctx[last-lag-2:now-lag+1]):
                continue
            delta = change(series, lag)
            if delta is not None:
                temp = change(tips, lag)
                distance = abs(temp - tip_change) if temp is not None and tip_change is not None else math.inf
                candidates.append((distance, lag, delta))
        return min(candidates)[2] if candidates else None

    tips = [h["tip"] for h in hours]

    est = {k: [None] * n for k in ESTIMATORS}
    fused = [None] * n
    fused2 = [None] * n
    revised = [None] * n
    spread = [None] * n
    state = ["-"] * n
    level = [None] * n

    for i, h in enumerate(hours):
        c = ctx[i]
        if c == "soil":
            if last_soil is not None and i - last_soil > 1 and seg is not None:
                gap = i - last_soil - 1
                pending_return = (i, med(soil_window(last_soil - 2, last_soil + 1)), rate24(last_soil), last_soil, gap)
            if seg is None:
                seg = Segment(start=i)
                segments.append(seg)
                events.append({"i": i, "kind": "insertion", "note": "first soil"})
                skip_until = i + 24
            if pending_return and i >= pending_return[0] + RETURN_SETTLE_H:
                ir, before, r_before, il, gap = pending_return
                age = il - seg.start
                after = med([hours[j]["y"] for j in range(i - 1, i + 1) if ctx[j] == "soil" and hours[j]["y"] is not None])
                if age >= SPLICE_MIN_AGE_H and gap <= SPLICE_MAX_GAP_H and before is not None and after is not None:
                    # Match the hours of day and the temperature change during this absence.
                    since = seg.waterings[-1].i + SETTLE_H[0] if seg.waterings else seg.start
                    change = return_change(il, i, since, ys)
                    expect = before + (change if change is not None else (r_before or 0.0) * (i - il))
                    delta = (after - offset) - expect
                    offset += delta
                    before_cs = med(cs[max(seg.start, il-2):il+1])
                    after_cs = med([hours[j]["cs"] for j in (i-1, i)])
                    if before_cs is not None and after_cs is not None:
                        cs_offset = after_cs - before_cs - (return_change(il, i, since, cs) or 0.0)
                    for j in range(ir, i):
                        if hours[j]["y"] is not None and ctx[j] == "soil":
                            ys[j] = hours[j]["y"] - offset
                    events.append({"i": ir, "kind": "return (spliced)", "delta": delta, "gap_h": gap})
                else:
                    seg = Segment(start=ir)
                    segments.append(seg)
                    offset = 0.0
                    cs_offset = 0.0
                    for j in range(ir, i):
                        if hours[j]["y"] is not None and ctx[j] == "soil":
                            ys[j] = hours[j]["y"]
                    events.append({"i": ir, "kind": "insertion", "note": f"new segment (in soil {age} h before, out {gap} h)"})
                    skip_until = ir + 24
                pending_return = None
                # A window straddling the return cannot distinguish handling from a watering.
                skip_until = max(skip_until, i + STEP_PRE_H)
                for j in range(ir, i):
                    cs[j] = hours[j]["cs"] - cs_offset if hours[j]["cs"] is not None else None
            last_soil = i
            ys[i] = h["y"] - offset if h["y"] is not None else None
            cs[i] = h["cs"] - cs_offset if h["cs"] is not None else None

        # step detection, confirmed STEP_POST_H - 1 hours after the step hour
        k = i - (STEP_POST_H - 1)
        if seg is not None and k > seg.start + STEP_PRE_H and k > skip_until and pending_return is None:
            post_idx = [j for j in range(k, i + 1) if ctx[j] == "soil" and hours[j]["y"] is not None]
            pre_idx = [j for j in range(k - STEP_PRE_H, k) if ctx[j] == "soil" and hours[j]["y"] is not None]
            if len(post_idx) == STEP_POST_H and len(pre_idx) >= 3:
                pre = med([hours[j]["y"] for j in pre_idx])
                post = med([hours[j]["y"] for j in post_idx])
                # take out the drying trend: the window centres are 3.5 h apart
                trend = [hours[j]["y"] - hours[j - 1]["y"] for j in range(k - 13, k)
                         if j > 0 and ctx[j] == "soil" and ctx[j - 1] == "soil"
                         and hours[j]["y"] is not None and hours[j - 1]["y"] is not None]
                dy = post - pre - (statistics.median(trend) * 3.5 if len(trend) >= 6 else 0.0)
                if abs(dy) > max(STEP_SIGMA * noise(k), STEP_FLOOR):
                    pre_cs = med([hours[j]["cs"] for j in pre_idx])
                    post_cs = med([hours[j]["cs"] for j in post_idx])
                    dcs = None if pre_cs is None or post_cs is None else post_cs - pre_cs
                    # place the step on the hour of the biggest jump in its direction
                    jumps = [(j, hours[j]["y"] - hours[j - 1]["y"]) for j in range(k - 1, i + 1)
                             if hours[j]["y"] is not None and hours[j - 1]["y"] is not None]
                    if jumps:
                        k = max(jumps, key=lambda jd: jd[1] if dy > 0 else -jd[1])[0]
                    hot = any(ctx[j] == "hot" for j in range(k, i + 1))
                    cap_floor = max(0.5, 0.1 * ((seg.taught or {}).get("cs_step") or 0))
                    pre_cm = [hours[j]["cm"] for j in pre_idx if hours[j]["cm"] is not None]
                    post_cm = med([hours[j]["cm"] for j in post_idx])
                    # Require the contact capacitance to rise beyond its recent variation.
                    cm_rise = bool(pre_cm and post_cm is not None and post_cm > max(pre_cm))
                    if hot:
                        kind = "heat"
                    elif dy > 0 and dcs is not None and dcs > cap_floor and cm_rise:
                        kind = "watering"
                    elif dy > 0 and (dcs is None or dcs > 0.5 or cm_rise):
                        kind = "unconfirmed rise"
                    else:
                        kind = "shift"
                    ev = {"i": k, "kind": kind, "dy": dy, "dcs": dcs}
                    events.append(ev)
                    skip_until = k + 6
                    if kind == "shift":
                        offset += dy
                        cs_offset += dcs or 0.0
                        for j in range(k, i + 1):
                            if hours[j]["y"] is not None:
                                ys[j] = hours[j]["y"] - offset
                            if hours[j]["cs"] is not None:
                                cs[j] = hours[j]["cs"] - cs_offset
                    elif kind == "unconfirmed rise":
                        seg.uncertain = True
                        if seg.taught is None:
                            # The teaching interval can no longer span two confirmed waterings.
                            seg.waterings.clear()
                    elif kind == "watering":
                        seg.uncertain = False
                        pre_s = med(soil_window(k - 6, k))
                        if seg.waterings:
                            seg.waterings[-1].next_i = k
                            seg.waterings[-1].rate_before_next = rate24(k - 1)
                        pre_cs = med(cs[max(seg.start, k-6):k], minimum=3)
                        dry_rate = None
                        if seg.waterings and k - 54 >= seg.waterings[-1].i + SETTLE_H[1]:
                            # Two same-clock windows reduce day/night bias at the dry end of the cycle.
                            earlier = med(cs[k-54:k-48], minimum=3)
                            if earlier is not None and pre_cs is not None:
                                dry_rate = (earlier - pre_cs) / 48
                        seg.waterings.append(Watering(i=k, t=hours[k]["t"], pre=pre_s, step_raw=dy,
                                                      pre_cs=pre_cs, dry_cs_rate=dry_rate))

        # settle bookkeeping
        if seg is not None:
            for w in seg.waterings:
                if i == w.i + SETTLE_H[1] and w.next_i is None and pending_return is None:
                    w.settled = med(soil_window(w.i + SETTLE_H[0], i + 1), minimum=7)
                    w.settled_cs = med(cs[w.i + SETTLE_H[0]:i+1], minimum=7)
                if i == w.i + SETTLE_H[1] + 24 and w.next_i is None:
                    w.rate_settle = rate24(i)
            # teaching: fixed once TEACH waterings have settled (and the first interval is known)
            ws = seg.waterings[-TEACH:]
            if (seg.taught is None and len(ws) == TEACH
                    and all(w.settled is not None and w.settled > w.pre for w in ws)):
                for w in ws:
                    w.teaches = True
                line = statistics.mean(w.pre for w in ws)
                sref = statistics.mean(w.settled for w in ws)
                step = statistics.mean(w.settled - w.pre for w in ws)
                interval = (ws[-1].i - ws[0].i) / (TEACH - 1)
                rhos = [w.rate_before_next / w.rate_settle for w in ws
                        if w.rate_before_next is not None and w.rate_settle and w.rate_settle < 0]
                seg.taught = {"at": i, "line": line, "sref": sref, "step": step, "interval_h": interval,
                              "rho": statistics.mean(rhos) if rhos else None}
                if all(w.pre_cs is not None and w.settled_cs is not None for w in ws):
                    seg.taught.update(cs_line=statistics.mean(w.pre_cs for w in ws),
                                     cs_step=statistics.mean(w.settled_cs-w.pre_cs for w in ws),
                                     cs_rate=med([w.dry_cs_rate for w in ws if (w.dry_cs_rate or 0) > 0]))

        # estimators
        lv = med(soil_window(i - 2, i + 1)) if c == "soil" else None
        level[i] = lv
        if c != "soil" or pending_return:
            state[i] = f"paused ({c if c != 'soil' else 'return'})"
            continue
        if seg is not None and seg.uncertain:
            state[i] = "check pot (unconfirmed rise)"
            continue
        if seg is None or seg.taught is None:
            state[i] = "-"
            continue
        T = seg.taught
        cur = seg.waterings[-1]
        since = i - cur.i
        if since < SETTLE_H[0]:
            state[i] = "settling"
            continue
        e = {}
        e["E3 timer"] = 1.0 - since / (T["interval_h"] * max(0.2, (cur.settled - cur.pre) / T["step"])) \
            if cur.settled is not None else 1.0 - since / T["interval_h"]
        if c == "soil" and lv is not None:
            e["E1 fixed line"] = (lv - T["line"]) / (T["sref"] - T["line"])
            if cur.settled is not None:
                e["E2 cycle-relative"] = (lv - (cur.settled - T["step"])) / T["step"]
            r = rate24(i)
            if T["rho"] is not None and not math.isclose(T["rho"], 1.0) and cur.rate_settle and r is not None and cur.rate_settle < 0:
                rho = r / cur.rate_settle
                e["E4 drying rate"] = (rho - T["rho"]) / (1.0 - T["rho"])
        for name, v in e.items():
            est[name][i] = v
        vals = list(e.values())
        pair = [e[k] for k in ("E1 fixed line", "E3 timer") if k in e]
        fused2[i] = statistics.mean(pair)
        revised[i] = refill_estimate(T, cur, since, fused2[i])
        f = statistics.median(vals)
        fused[i] = f
        spread[i] = max(vals) - min(vals)
        state[i] = verdict(revised[i])

    return {"hours": hours, "ctx": ctx, "moved": moved, "ys": ys, "level": level, "events": events,
            "segments": segments, "est": est, "fused": fused, "fused2": fused2, "revised": revised,
            "spread": spread, "state": state}


def verdict(value):
    if value <= F_OVERDUE:
        return "overdue"
    return "water now" if value <= F_OPEN else "ok"


def refill_estimate(taught, watering, elapsed, full_estimate):
    span = taught.get("cs_step")
    rate = taught.get("cs_rate")
    if not span or span <= 0 or not rate or watering.pre_cs is None or watering.settled_cs is None:
        return full_estimate
    dry = taught["cs_line"]
    if watering.settled_cs >= dry + PARTIAL_FILL * span or watering.settled_cs <= watering.pre_cs:
        return full_estimate
    # Convert the refill to a fraction of a taught cycle. Carry the signed pre-watering
    # balance forward using the dry-end slope observed before teaching finished.
    refill = (watering.settled_cs - watering.pre_cs) / span
    balance_hours = (watering.pre_cs - dry) / rate
    interval = taught["interval_h"]
    return refill + max(-1.0, min(1.0, balance_hours / interval)) - elapsed / interval


# ----------------------------------------------------------------------------- scoring

def weight_at(weighings, t, waterings):
    pts = sorted(weighings, key=lambda w: w["time"])
    for a, b in zip(pts, pts[1:]):
        if a["time"] <= t <= b["time"]:
            if t in (a["time"], b["time"]):
                return a["grams"] if t == a["time"] else b["grams"]
            if any(a["time"] < water <= b["time"] for water in waterings):
                return None
            span = (b["time"] - a["time"]).total_seconds()
            return a["grams"] + (b["grams"] - a["grams"]) * ((t - a["time"]).total_seconds() / span if span else 0)
    return None


def truth_crossing(weighings, start, stop, target):
    """Interpolate only between post-watering and subsequent same-cycle measurements."""
    inside = [w for w in weighings if start <= w["time"] < stop]
    pts = sorted(inside, key=lambda w: w["time"])
    for a, b in zip(pts, pts[1:]):
        if a["grams"] > target >= b["grams"]:
            frac = (a["grams"] - target) / (a["grams"] - b["grams"])
            t = a["time"] + (b["time"] - a["time"]) * frac
            return t, (a["time"], b["time"])
    return None, None


def score_cycles(model, states_by_method, weighings, waterings, target, end):
    hours = model["hours"]
    times = [h["t"] + timedelta(hours=1) for h in hours]
    rows = []
    taught_from = next((times[s.taught["at"]] for s in model["segments"] if s.taught), end)
    for c, (t0, t1) in enumerate(zip(waterings, waterings[1:] + [end])):
        if t1 <= taught_from:
            continue
        start = t0 + timedelta(hours=SETTLE_H[0])
        truth, bracket = truth_crossing(weighings, t0, t1, target)
        row = {"cycle": c + 1, "watered": t0, "next": t1, "truth": truth, "bracket": bracket}
        for name, states in states_by_method.items():
            trig = None
            for t, s in zip(times, states):
                if start <= t < t1 and s in ("water now", "overdue"):
                    trig = t
                    break
            row[name] = trig
            row[name + " g"] = weight_at(weighings, trig, waterings) if trig else None
        rows.append(row)
    return rows


def estimator_states(model, values):
    out = []
    for i, v in enumerate(values):
        s = model["state"][i]
        if s in ("-", "settling") or s.startswith(("paused", "check pot")):
            out.append(s)
        elif v is None:
            out.append("-")
        else:
            out.append(verdict(v))
    return out


def region_states(model, region_json: Path):
    data = json.loads(region_json.read_text())
    by_hour = {r["hour"]: r for r in data}
    out, lines = [], []
    for h in model["hours"]:
        key = int(h["t"].timestamp() // 3600)
        r = by_hour.get(key)
        out.append(r["said"] if r else "-")
        lines.append((r["top"], r["bottom"]) if r and r["ready"] else (None, None))
    return out, lines


# ----------------------------------------------------------------------------- stress test

def inject(hours, at: datetime, kind: str, length_h: int = 0, delta_y: float = 0.0, delta_cs: float = 0.0):
    """Copy of the record with one disturbance written into it (hour indices from a UTC time)."""
    out = copy.deepcopy(hours)
    i0 = next(i for i, h in enumerate(out) if h["t"] >= at)
    if kind in ("pull", "sun"):
        for j in range(i0, i0 + length_h):
            out[j].update({"open": 0.0, "y": 0.0 if kind == "pull" else out[j]["y"], "cm": 2.6, "rsoil": 85000.0, "cs": None})
            if kind == "sun":
                out[j]["tip"] = (out[j]["tip"] or 22) + 16
                out[j]["mv"] = (out[j]["mv"] or 3800) + 6 * (j - i0)
        for j in range(i0 + length_h, len(out)):
            if out[j]["y"]:
                out[j]["y"] += delta_y
            if out[j]["cs"] is not None:
                out[j]["cs"] += delta_cs
    elif kind == "shift":
        for j in range(i0, len(out)):
            if out[j]["y"]:
                out[j]["y"] += delta_y
            if out[j]["cs"] is not None:
                out[j]["cs"] += delta_cs
    return out


def hours_to_buckets(hours, path: Path):
    """Write a 5-minute bucket CSV (one bucket per hour) for region_replay/region_dump."""
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["bucket_utc", "moisture", "n", "scale", "temp_c"])
        for h in hours:
            if h["n"] and h["y"] is not None:
                w.writerow([h["t"].strftime("%Y-%m-%d %H:%M:%S+00"), round(h["y"]), 1, 4, h["tip"]])


# ----------------------------------------------------------------------------- self-test

def self_test():
    t0 = datetime(2026, 1, 1, tzinfo=timezone.utc)
    hours = []
    y, cs = 0.0, 0.0
    water_at = (60, 60 + 200, 60 + 400)
    for i in range(700):
        if i < 24:
            hours.append({"t": t0 + timedelta(hours=i), "n": 60, "open": 1.0, "y": None, "cs": None, "cm": 0.0,
                          "rsoil": None, "tip": 22.0, "mv": 3800, "rssi": -65})
            continue
        if i == 24:
            y, cs = 15000.0, 10.0
        if i in water_at:
            y += 5000.0
            cs += 10.0
        y -= 25.0
        cs -= 0.05
        yy = y + (900.0 if i >= 300 else 0.0)          # a reseat at 300 that the model must splice out
        hours.append({"t": t0 + timedelta(hours=i), "n": 60, "open": 0.0, "y": yy + 30 * math.sin(i / 3.8),
                      "cs": cs + (0.4 if i >= 300 else 0.0), "cm": 50.0 + cs, "rsoil": 2000.0,
                      "tip": 22.0, "mv": 3800, "rssi": -65})
    m = run(hours)
    kinds = [(e["i"], e["kind"]) for e in m["events"]]
    waters = [i for i, k in kinds if k == "watering"]
    shifts = [i for i, k in kinds if k == "shift"]
    assert len(waters) == 3 and all(abs(a - b) <= 1 for a, b in zip(waters, water_at)), kinds
    assert shifts and abs(shifts[0] - 300) <= 1, kinds
    assert abs((m["ys"][310] - m["ys"][296]) + 25 * 14) < 200, (m["ys"][296], m["ys"][310])

    ambiguous = inject(hours, hours[340]["t"], "shift", delta_y=1700, delta_cs=3)
    missing = copy.deepcopy(ambiguous)
    for h in missing[337:347]:
        h["cs"] = None
    for record in (ambiguous, missing):
        trial = run(record)
        assert [e["i"] for e in trial["events"] if e["kind"] == "watering"] == waters
        assert trial["state"][345].startswith("check pot") and trial["state"][490] == "ok"
        assert trial["segments"][-1].taught == m["segments"][-1].taught

    pulled = inject(hours, hours[400]["t"], "pull", 5, delta_y=600, delta_cs=1)
    trial = run(pulled)
    assert all(s.startswith("paused") for s in trial["state"][400:408])
    for stop in (261, 285, 301, 405, 408, 463):
        prefix = run(pulled[:stop])
        assert prefix["state"] == trial["state"][:stop] and prefix["revised"] == trial["revised"][:stop]

    T = dict(cs_step=10, cs_line=15, cs_rate=0.05, interval_h=200)
    partial = Watering(0, t0, 1000, 800, pre_cs=13, settled_cs=17)
    assert math.isclose(refill_estimate(T, partial, 24, 0.9), 0.08)
    for pre, settled in ((13, 22), (None, 17), (13, None)):
        partial.pre_cs, partial.settled_cs = pre, settled
        assert refill_estimate(T, partial, 24, 0.9) == 0.9
    assert estimator_states({"state": ["water now", "paused (gap)"]}, [None, -1]) == ["-", "paused (gap)"]

    masses = [{"time": t0 + timedelta(hours=i), "grams": g} for i, g in ((0, 90), (1, 110), (5, 90))]
    start = masses[1]["time"]
    crossing, bracket = truth_crossing(masses, start, t0 + timedelta(hours=6), 100)
    assert crossing == t0 + timedelta(hours=3) and bracket == (start, masses[2]["time"])
    assert weight_at(masses, t0 + timedelta(minutes=30), [start]) is None
    print("Self-test passed for waterings, ambiguous rises, gaps, causal replay, refill estimates and scoring.")


# ----------------------------------------------------------------------------- main

SOIL_END = {10: datetime.fromisoformat("2026-11-20T11:14:00-08:00"),
            11: datetime.fromisoformat("2026-11-20T11:14:00-08:00")}
# Production resets: sensor 10 at its insertion, sensor 11 backdated to its soil insertion.
REGION_FROM = {10: "2026-10-09T04:47:00Z", 11: "2026-10-16T00:30:00Z"}
COLORS = {"region.ts (production)": "#f47230", "FUSED": "#257de0", "E1 fixed line": "#00b894",
          "E2 cycle-relative": "#f2a600", "E3 timer": "#ee7fac", "E4 drying rate": "#008a17", "FUSED E1+E3": "#6a4ce2"}
MARKERS = {"region.ts (production)": "s", "FUSED": "o", "E1 fixed line": "^", "E2 cycle-relative": "v",
           "E3 timer": "D", "E4 drying rate": "P", "FUSED E1+E3": "X"}
STATUS = {"water now": "#fbb315", "overdue": "#dc3c3d", "paused": "#9c9c9c", "check pot": "#62abac"}
COLORS[REVISED] = "#484198"
MARKERS[REVISED] = "*"
INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e6e6e6"


def local(t):
    return t.astimezone()


def region_json(sensor, hours, scratch: Path, tag=""):
    """Run the production region (region.ts via node) over this record, hour by hour."""
    import subprocess
    csv_path = scratch / f"buckets_s{sensor}{tag}.csv"
    hours_to_buckets(hours, csv_path)
    out = scratch / f"region_s{sensor}{tag}.json"
    dump = scratch / "region_dump.mjs"
    dump.write_text(REGION_DUMP, encoding="utf-8")
    subprocess.run(["node", str(dump), str(ROOT), str(csv_path), str(out), REGION_FROM[sensor]], check=True,
                   capture_output=True)
    return out


REGION_DUMP = """
import { readFileSync, writeFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
const root = process.argv[2];
const { deriveRegion } = await import(pathToFileURL(root + "/cloud/supabase/functions/receiver-snapshot/region.ts").href);
const { hourlyMedians } = await import(pathToFileURL(root + "/cloud/scripts/region_replay.mjs").href);
const [csv, out, fromIso] = process.argv.slice(3);
const hours = hourlyMedians(readFileSync(csv, "utf8"), { from: Date.parse(fromIso) });
const rows = [];
for (let j = 0; j < hours.length; j++) {
  const r = deriveRegion({ sensorId: 0, scale: 4, hours: hours.slice(0, j + 1) }, (hours[j][0] + 1) * 3600_000);
  const y = hours[j][1];
  rows.push({ hour: hours[j][0], y, ready: r.ready, top: r.top ?? null, bottom: r.bottom ?? null,
    said: !r.ready ? "-" : y < r.bottom ? "overdue" : y <= r.top ? "water now" : "not yet" });
}
writeFileSync(out, JSON.stringify(rows));
"""


def evaluate(sensor, hours, scratch, tag=""):
    end = SOIL_END[sensor]
    model = run(hours, end.astimezone(timezone.utc))
    weighings, waterings = pot_truth(sensor)
    if sensor == 10:
        target = statistics.mean([4674.0, 4605.0])      # weights at the two teaching waterings
        target_note = "mean weight at the 2 teaching waterings (10-10 4674 g, 10-19 4605 g)"
    else:
        target = statistics.mean([1068.0, 1050.0])
        target_note = "mean weight at the 11-05 and 11-14 waterings (HINDSIGHT: the teaching waterings were not weighed)"
    reg_states, reg_lines = region_states(model, region_json(sensor, hours, scratch, tag))
    methods = {"region.ts (production)": reg_states, "FUSED": estimator_states(model, model["fused"]),
               REVISED: model["state"]}
    methods["FUSED E1+E3"] = estimator_states(model, model["fused2"])
    for name in ESTIMATORS:
        methods[name] = estimator_states(model, model["est"][name])
    rows = score_cycles(model, methods, weighings, waterings, target, end)
    return {"model": model, "methods": methods, "reg_lines": reg_lines, "weighings": weighings,
            "waterings": waterings, "target": target, "target_note": target_note, "cycles": rows}


def report(sensor, ev, title=""):
    print(f"\n=== sensor {sensor} {title}")
    m = ev["model"]
    hours = m["hours"]
    for e in m["events"]:
        extra = f"splice {e['delta']:+.0f} after {e['gap_h']} h out" if "delta" in e else e.get("note", "")
        print(f"  {local(hours[e['i']]['t']):%m-%d %H:%M}  {e['kind']:<18} dy {e.get('dy', 0):+8.0f}  dcs {e.get('dcs') or 0:+6.2f}  {extra}")
    for s in m["segments"]:
        if s.taught:
            T = s.taught
            print(f"  taught at {local(hours[T['at']]['t']):%m-%d %H:%M}: line {T['line']:.0f}, settled {T['sref']:.0f}, "
                  f"step {T['step']:.0f}, interval {T['interval_h']} h, rate ratio {T['rho'] if T['rho'] is None else round(T['rho'], 2)}")
    print(f"  truth target {ev['target']:.0f} g = {ev['target_note']}")
    print("  cycle  watered      truth (scale)  " + "  ".join(f"{k[:14]:>14}" for k in ev["methods"]))
    for r in ev["cycles"]:
        cells = []
        for k in ev["methods"]:
            t = r[k]
            if t is None:
                cells.append(f"{'never':>14}")
            elif r["truth"] is None:
                cells.append(f"{local(t):%m-%d %H}h".rjust(14))
            else:
                cells.append(f"{(t - r['truth']).total_seconds() / 3600:+7.0f} h {r[k + ' g'] or 0:4.0f}g".rjust(14)
                             if r[k + " g"] else f"{(t - r['truth']).total_seconds() / 3600:+7.0f} h".rjust(14))
        truth = f"{local(r['truth']):%m-%d %H:%M}" if r["truth"] else "unobserved"
        print(f"  {r['cycle']:>5}  {local(r['watered']):%m-%d %H:%M}  {truth:>13}  " + "  ".join(cells))


def cycle_errors(ev):
    """Per method: list of (cycle, hours late (+) / early (-)) with never-fired as censored at the next watering."""
    out = {k: [] for k in ev["methods"]}
    for r in ev["cycles"]:
        if r["truth"] is None:
            continue
        for k in ev["methods"]:
            if r[k] is not None:
                out[k].append((r["cycle"], (r[k] - r["truth"]).total_seconds() / 3600, False))
            else:
                out[k].append((r["cycle"], (r["next"] - r["truth"]).total_seconds() / 3600, True))
    return out


# ----------------------------------------------------------------------------- plots

def _style(ax):
    ax.grid(axis="y", color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color("#bdbdbd")
    ax.tick_params(colors=INK2, labelsize=8)


def _strip(ax, times, states, row, label):
    import matplotlib.dates as mdates
    for t, s in zip(times, states):
        key = s.split(" (")[0]
        if key in STATUS:
            ax.barh(row, 1 / 24, left=mdates.date2num(t), height=0.7, color=STATUS[key], linewidth=0)
    ax.text(-0.005, row, label, transform=ax.get_yaxis_transform(), ha="right", va="center", fontsize=8, color=INK)


def plot_timeline(sensor, ev, path, title, injected=None):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.dates as mdates
    import matplotlib.pyplot as plt
    from matplotlib.patches import Patch
    m = ev["model"]
    hours = m["hours"]
    times = [local(h["t"]) for h in hours]
    start = local(hours[m["segments"][0].start]["t"]) - timedelta(hours=12)
    end = local(SOIL_END[sensor].astimezone(timezone.utc))
    keep = [i for i, t in enumerate(times) if start <= t <= end]
    T = [times[i] for i in keep]
    fig, axes = plt.subplots(4, 1, figsize=(14, 12.5), sharex=True,
                             gridspec_kw={"height_ratios": [1.1, 1.5, 1.5, 1.25]})
    # (a) scale
    ax = axes[0]
    _style(ax)
    W = [w for w in ev["weighings"] if start <= local(w["time"]) <= end]
    ax.plot([local(w["time"]) for w in W], [w["grams"] for w in W], color=INK, lw=1.6, marker="o", ms=3.5)
    ax.axhline(ev["target"], color=INK2, lw=1, ls=(0, (4, 3)))
    ax.text(T[-1], ev["target"], f"  water-now weight {ev['target']:.0f} g", va="bottom", ha="right", fontsize=8, color=INK2)
    for r in ev["cycles"]:
        if r["truth"]:
            ax.plot(local(r["truth"]), ev["target"], marker="D", ms=8, color=INK, mec="white", mew=1.5, zorder=5)
    ax.set_ylabel("pot weight, g\n(scale)", fontsize=9, color=INK)
    ax.set_title("(a) Ground truth: the scale. Diamond = the moment the pot really reached the water-now weight",
                 loc="left", fontsize=10, color=INK)
    # (b) raw number + spliced + region line
    ax = axes[1]
    _style(ax)
    ax.plot(T, [hours[i]["y"] if m["ctx"][i] == "soil" else None for i in keep], color="#9c9c9c", lw=1, label="stored number (raw)")
    if injected is not None or any(e["kind"] in ("shift", "return (spliced)") for e in m["events"]):
        ax.plot(T, [m["ys"][i] for i in keep], color=COLORS["FUSED"], lw=1.4, label="model: spliced record")
    tops = [ev["reg_lines"][i][0] for i in keep]
    ax.plot(T, tops, color=COLORS["region.ts (production)"], lw=2, label="region.ts water-now line")
    seg = m["segments"][-1]
    if seg.taught:
        ax.plot([times[seg.taught["at"]], T[-1]], [seg.taught["line"]] * 2, color=COLORS["E1 fixed line"], lw=2,
                ls=(0, (6, 2)), label="E1 fixed line (taught level)")
        for w in seg.waterings:
            if w.settled is not None and w.i >= seg.taught["at"] - SETTLE_H[1] - 2:
                nxt = w.next_i if w.next_i is not None else keep[-1]
                ax.plot([times[w.i + SETTLE_H[0]], times[min(nxt, keep[-1])]], [w.settled - seg.taught["step"]] * 2,
                        color=COLORS["E2 cycle-relative"], lw=2, ls=(0, (2, 2)))
        ax.plot([], [], color=COLORS["E2 cycle-relative"], lw=2, ls=(0, (2, 2)), label="E2 line, this cycle")
    for e in m["events"]:
        t = times[e["i"]]
        if start <= t <= end:
            ax.axvline(t, color="#4a90d9" if e["kind"] == "watering" else "#c0392b", lw=0.8, ls=":", alpha=0.8)
            ax.text(t, 1.0, " " + e["kind"], transform=ax.get_xaxis_transform(), rotation=90, va="top",
                    fontsize=7, color=INK2)
    if injected:
        for t, label in injected:
            ax.axvspan(local(t), local(t) + timedelta(hours=1), color="#c0392b", alpha=0.15)
    ax.set_ylabel("moisture number\n(units)", fontsize=9, color=INK)
    ax.legend(loc="lower left", fontsize=8, frameon=False, ncol=2)
    ax.set_title("(b) What the probe reports, the lines each method waters at, and the events the model found",
                 loc="left", fontsize=10, color=INK)
    # (c) estimators
    ax = axes[2]
    _style(ax)
    lo = [min([m["est"][k][i] for k in ESTIMATORS if m["est"][k][i] is not None], default=None) for i in keep]
    hi = [max([m["est"][k][i] for k in ESTIMATORS if m["est"][k][i] is not None], default=None) for i in keep]
    ax.fill_between(T, [v if v is not None else float("nan") for v in lo], [v if v is not None else float("nan") for v in hi],
                    color=COLORS["FUSED"], alpha=0.10, lw=0, label="range of original estimators")
    for k in ESTIMATORS:
        vals = [m["est"][k][i] for i in keep]
        ax.plot(T, [v if v is not None else float("nan") for v in vals], color=COLORS[k], lw=1.1, label=k)
    ax.plot(T, [m["fused"][i] if m["fused"][i] is not None else float("nan") for i in keep], color=COLORS["FUSED"], lw=2.2, label="FUSED (median)")
    ax.plot(T, [m["fused2"][i] if m["fused2"][i] is not None else float("nan") for i in keep], color=COLORS["FUSED E1+E3"], lw=2.2,
            ls=(0, (5, 2)), label="FUSED E1+E3 (mean)")
    ax.plot(T, [m["revised"][i] for i in keep], color=COLORS[REVISED], lw=2, label=REVISED)
    ax.axhspan(F_OVERDUE, F_OPEN, color=STATUS["water now"], alpha=0.18, lw=0)
    ax.axhline(0, color=INK2, lw=0.8)
    ax.set_ylim(-0.6, 1.5)
    ax.set_ylabel("share of the usable\ndrop remaining", fontsize=9, color=INK)
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.04), fontsize=8, frameon=False, ncol=4)
    ax.set_title("(c) Refill-aware verdict and earlier estimators (yellow band = water now, below it = overdue)",
                 loc="left", fontsize=10, color=INK)
    # (d) strips
    ax = axes[3]
    ax.set_yticks([])
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.tick_params(colors=INK2, labelsize=8)
    truth_state = []
    for t in T:
        w = weight_at(ev["weighings"], t.astimezone(timezone.utc), ev["waterings"])
        truth_state.append("water now" if w is not None and w <= ev["target"] else "-")
    rows = [("scale (truth)", truth_state)] + [(k, [ev["methods"][k][i] for i in keep]) for k in ev["methods"]]
    for r, (label, st) in enumerate(rows):
        decision_times = [local(hours[j]["t"] + timedelta(hours=1)) for j in keep] if r else T
        _strip(ax, decision_times, st, len(rows) - r, label)
    ctx_states = ["paused" if m["ctx"][i] in ("air", "hot") else "-" for i in keep]
    _strip(ax, T, ctx_states, 0, "context: out of soil / hot")
    ax.set_ylim(-0.6, len(rows) + 0.6)
    ax.legend(handles=[Patch(color=STATUS["water now"], label="water now"), Patch(color=STATUS["overdue"], label="overdue"),
                       Patch(color=STATUS["paused"], label="paused / out of soil")],
              loc="upper center", bbox_to_anchor=(0.5, -0.12), ncol=3, fontsize=8, frameon=False)
    ax.set_title("(d) What each method would have shown, hour by hour", loc="left", fontsize=10, color=INK)
    ax.xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=T[0].tzinfo))
    ax.set_xlim(T[0], T[-1])
    fig.suptitle(title, x=0.01, ha="left", fontsize=13, color=INK, fontweight="bold")
    fig.tight_layout(rect=(0.08, 0, 1, 0.98))
    fig.savefig(path, dpi=120)
    plt.close(fig)


def plot_errors(results, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    panels = [(k, v) for k, v in results.items()]
    fig, axes = plt.subplots(1, len(panels), figsize=(6.2 * len(panels), 6), squeeze=False, sharey=True)
    for ax, (label, ev) in zip(axes[0], panels):
        _style(ax)
        errs = cycle_errors(ev)
        names = list(ev["methods"])
        cycles = sorted({c for v in errs.values() for c, _, _ in v})
        for j, name in enumerate(names):
            xs, ys, cens = [], [], []
            for c, e, cen in errs[name]:
                xs.append(cycles.index(c) + (j - (len(names) - 1) / 2) * 0.11)
                ys.append(e / 24)
                cens.append(cen)
            ax.scatter([x for x, c in zip(xs, cens) if not c], [y for y, c in zip(ys, cens) if not c],
                       s=130 if name == REVISED else 60, marker=MARKERS[name], color=COLORS[name],
                       edgecolor="white", linewidth=0.8, zorder=3, label=name)
            ax.scatter([x for x, c in zip(xs, cens) if c], [y for y, c in zip(ys, cens) if c], s=60,
                       marker=MARKERS[name], facecolor="white", edgecolor=COLORS[name], linewidth=1.6, zorder=3)
            for x, y, c in zip(xs, ys, cens):
                if c:
                    ax.annotate("", xy=(x, y + 0.6), xytext=(x, y), arrowprops=dict(arrowstyle="->", color=COLORS[name], lw=1))
        ax.axhline(0, color=INK, lw=1)
        ax.axhspan(-0.5, 0.5, color="#0aac23", alpha=0.08, lw=0)
        ax.set_xticks(range(len(cycles)))
        ev_c = {r["cycle"]: r for r in ev["cycles"]}
        ax.set_xticklabels([f"cycle {c}\nwatered {local(ev_c[c]['watered']):%m-%d}" for c in cycles], fontsize=8)
        ax.set_ylabel("days late (+) / early (-) vs the scale", fontsize=9, color=INK)
        ax.set_title(label, loc="left", fontsize=10, color=INK)
    axes[0][0].legend(loc="upper left", fontsize=8, frameon=False)
    fig.suptitle("When each method first said WATER NOW, against when the pot really reached the water-now weight\n"
                 "Green band = within half a day. Hollow + arrow = never said it before the next watering (at least this late).",
                 x=0.01, ha="left", fontsize=11, color=INK)
    fig.tight_layout(rect=(0, 0, 1, 0.9))
    fig.savefig(path, dpi=120)
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--out", type=Path, default=OUT_DIR)
    parser.add_argument("--scratch", type=Path, default=None, help="where region replay inputs go (default: the system temp folder)")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    args.out.mkdir(parents=True, exist_ok=True)
    import tempfile
    scratch = args.scratch or Path(tempfile.gettempdir()) / "msv4_watering_model"
    scratch.mkdir(parents=True, exist_ok=True)

    results = {}
    for sensor in (10, 11):
        ev = evaluate(sensor, load_hours(sensor, end=SOIL_END[sensor]), scratch)
        report(sensor, ev, "(real record)")
        results[f"Sensor {sensor} (real record)"] = ev
        plot_timeline(sensor, ev, args.out / f"watering_model_s{sensor}_timeline.png",
                      f"Sensor {sensor}: multi-signal watering model vs region.ts vs the scale (real record)")

    # Stress test: disturbances written into sensor 10's real record. The scale is untouched, so
    # the right answer is the same as above; a robust method's verdicts should not move.
    base = load_hours(10, end=SOIL_END[10])
    utc = lambda s: datetime.fromisoformat(s).astimezone(timezone.utc)
    stressed = inject(base, utc("2026-10-23T10:00:00-07:00"), "pull", 5, delta_y=+600, delta_cs=+0.8)
    stressed = inject(stressed, utc("2026-10-26T08:00:00-07:00"), "shift", delta_y=-900, delta_cs=-0.3)
    stressed = inject(stressed, utc("2026-11-01T11:00:00-07:00"), "sun", 4, delta_y=-700, delta_cs=-1.0)
    stressed = inject(stressed, utc("2026-11-12T08:00:00-08:00"), "shift", delta_y=+900, delta_cs=+0.6)
    marks = [(utc("2026-10-23T10:00:00-07:00"), "pulled 5 h, back +600"),
             (utc("2026-10-26T08:00:00-07:00"), "knocked -900"),
             (utc("2026-11-01T11:00:00-07:00"), "out in the sun 4 h, back -700"),
             (utc("2026-11-12T08:00:00-08:00"), "knocked +900 (cap +0.6 pF)")]
    ev = evaluate(10, stressed, scratch, tag="_stress")
    report(10, ev, "(STRESS TEST: 4 disturbances injected)")
    results["Sensor 10 with 4 injected disturbances"] = ev
    plot_timeline(10, ev, args.out / "watering_model_s10_stress_timeline.png",
                  "Sensor 10 STRESS TEST: real record with a pull, a knock down, a sun trip and a knock up written in",
                  injected=marks)
    plot_errors(results, args.out / "watering_model_errors.png")
    print("\nplots:", *(str(p) for p in sorted(args.out.glob("*.png"))), sep="\n  ")


if __name__ == "__main__":
    main()
