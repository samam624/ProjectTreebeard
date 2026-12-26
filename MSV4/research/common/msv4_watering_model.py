"""Offline test of a multi-signal "when to water" model on the MSV4 soil records.

The model, hour by hour, using only what was known at that hour (causal):

1. Context gates. Each hour is IN SOIL, AIR (open verdict; Rsoil above 50 kohm with derived soil
   capacitance under 2 pF or unknown, which is air at R15 = 5.6 kohm; or Cm < 8 pF with Rsoil above
   30 kohm, which was air at R15 = 1 kohm), HOT (tip more than 6 C above its 3-day in-soil median,
   or above 32 C: sun, a hot bath, a charging trip), or a GAP (no readings). RSSI more than 12 dB
   off its 3-day median is flagged MOVED (informational only). Decisions are held through AIR, HOT
   and GAP hours; the timer keeps running.
2. Events. A step in the stored moisture number is a change of more than max(10 x hourly noise,
   500 units) between the 4 hours before and the 3 hours from the step. Each step is classified:
     insertion  the hours before it were AIR or GAP (going into soil or a cup is not a watering)
     watering   the number rose AND derived soil capacitance AND contact capacitance rose with it
     unconfirmed rise  a rise without that agreement: taken as a watering (plant-safe), never teaches,
                and switches the verdict to the level-free balance (see 5)
     pour merged  any rise within 24 h of the last watering's last pour: part of that watering,
                whose refill is then measured after the last pour; an unconfirmed one makes that
                watering unconfirmed (it stops teaching)
     shift      anything else (a knock, a reseat): spliced out, so the record stays continuous
   A hot hour pauses the advice, and a step is always measured on cool, in-soil hours either side; but
   it was measured in the soil, so it is not an absence: the step test reaches back across it.
   A return to soil after an absence measured as AIR starts a new segment that must be taught again,
   however short: the pot may be another one (2026-12-14). An unheard absence of 48 h or less is spliced
   onto the level before it (less the drying a rate would have done meanwhile). An absence nothing
   measured as AIR (only GAP hours, or GAP and HOT) never starts a segment, and across it a rise of all three
   channels, as at a watering step, is a WATERING (one during a receiver outage), not a splice.
   Without a soil capacitance (a boot with no air value) the contact capacitance confirms alone,
   and the window runs on the balance, whose refill then comes from the stored number.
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
5. A level-free water balance runs alongside from teaching: each watering credits its refill (a
   difference) onto the balance it carried, capped at full; between waterings the balance follows an
   exponential drydown toward the pot's dry asymptote (fitted on the scale), whose constant comes from
   the taught interval and LINE_ABOVE_DRY. After an unconfirmed rise (a possible knock taken as
   water) the verdict comes from this balance for the rest of the segment (WINDOW = "hybrid").
   DEFAULT since late 2026-12-07: WINDOW = "balance", the balance for every watering after teaching (no
   top-up case). Its refill is the capacitance and stored-number refills weighted by how well each
   measured the two teaching refills (REFILL_COMBINE = "teach-weighted"); see the doc section
   "One rule for every watering".

Scored against the scale: the true "water now" moment of a cycle is when the weighed pot crosses
the mean weight the user watered at in the teaching waterings. Everything is offline; nothing
here runs on the receiver or in the cloud.

    python MSV4/research/common/msv4_watering_model.py --self-test
    python MSV4/research/common/msv4_watering_model.py [--out DIR]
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

ROOT = Path(__file__).resolve().parents[3]
FLEET = ROOT / "MSV3" / "fleet.json"
OUT_DIR = ROOT / "data" / "sensor_logs" / "studies" / "watering-model"

AIR_CM_PF = 8.0
AIR_RSOIL_OHM = 30000.0
# With R15 at 5.6 kohm (every board since 2026-11-20/21) air no longer reads open or below 8 pF Cm:
# boards 1-5 read 120-135 kohm and Cm 17-23 pF in air (fleet.json air checks).
# Dry soil must never read as air: the probe would look pulled out, and the alert would be lost exactly
# when water is due. Measured, hourly medians to 2026-12-14: air 118-135 kohm and soil capacitance
# -1.1..+0.8 pF; the driest soil (sensor 14, 12-11) 52 kohm and 2.48 pF, inside 0.5 pF of the limits used
# until then (50 kohm and 2 pF). Dry soil always adds capacitance (water adds ~1.6 pF per unit of
# permittivity on this blade, so dry soil at 2 to 3 adds ~1.6 to 3; inferred). So an hour is air when:
#  - SURE: above AIR_SURE_RSOIL_OHM and under AIR_SURE_CS_PF, or nothing conducting at all; or
#  - LIKELY: above AIR_RSOIL_ANY_OHM (or AIR_RSOIL_OHM with Cm under AIR_CM_PF, the R15 1 and 3.3 kohm
#    records) and under AIR_CS_PF, AND it got there in a jump: soil dries over hours, a pull is sudden.
# Anything in between is soil, so the advice stands.
AIR_RSOIL_ANY_OHM = 85000.0
AIR_CS_PF = 1.2
AIR_SURE_RSOIL_OHM = 110000.0
AIR_SURE_CS_PF = 0.5
AIR_JUMP_HOURS = 6                     # the jump is from the last soil hours this recent...
AIR_JUMP_READINGS = 3                  # ...their median, of up to this many
AIR_JUMP_CS_PF = 1.0                   # a fall in soil capacitance this large is a jump...
AIR_JUMP_RSOIL = 1.35                  # ...and so is a rise in resistance by this factor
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
# Where a watering is measured, in hours after it: the 12-24 h median by default; --step-at 24h
# uses 22-26 h (the level a day later, after a top-up next to the blade has faded).
STEP_AT = (12, 24)
SPLICE_MAX_GAP_H = 48
RETURN_SETTLE_H = 3
TEACH = 2
F_OPEN = 0.075
F_OVERDUE = -0.12
PARTIAL_FILL = 0.5   # settled in the lower half of this pot's taught capacitance range
ESTIMATORS = ("E1 fixed line", "E2 cycle-relative", "E3 timer", "E4 drying rate")
REVISED = "Water balance"
# Which reading measures how much a watering refilled: "cs" derived soil capacitance (salt x3.25
# in the 10-14 cup test), "coupled" Cm + Cd - air (salt-flat in that test), "y" the stored number.
REFILL_CHANNEL = "cs"
# How the verdict is formed: "refill-aware" (fixed line + timer, refill rule below half range) or
# "balance" (a running water balance; after teaching the absolute level is never read).
WINDOW = "balance"      # 2026-12-07 late: one rule for every watering; "hybrid" = refill-aware until an unconfirmed rise
BALANCE_CAP = 1.0
PROVISIONAL_FROM_H = 6
REFILL_WETTER = True
# How the balance combines the two refill readings (capacitance on REFILL_CHANNEL, the stored number):
# "wetter" the larger (the setting REFILL_WETTER was); "teach-weighted" each channel weighted by how well its two
# teaching refills agreed (both teaching waterings are full by definition), 1 / spread^2. No scale enters it.
REFILL_COMBINE = "teach-weighted"
SPREAD_FLOOR = 0.05     # a teaching pair agreeing better than this is not trusted to be that exact
WEIGHT_RANGE = (0.1, 0.9)  # the capacitance weight is held inside this: two teaching refills are a thin basis
LINE_ABOVE_DRY = 1.0    # the exponential drydown's line height above the dry asymptote, in steps (None: linear)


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
            "coupled": med([r["coupled"] for r in rows]),
            "cm": med([r["cm"] for r in rows]),
            "rsoil": med([r["rsoil"] for r in rows if r["rsoil"]]),
            "tip": med([int(x["board_temp_quarter_c"]) / 4 for x in rec if x.get("board_temp_quarter_c")]),
            "mv": med([int(x["raw_battery_mv"]) for x in rec if x.get("raw_battery_mv")]),
            "rssi": med([int(x["rssi"]) for x in rec if x.get("rssi")]),
        })
        t += timedelta(hours=1)
    return hours


# ----------------------------------------------------------------------------- the cloud's inputs
# The live service (receiver-snapshot water-balance.ts, migration 046) cannot run reading.parse(): it gets
# one row of hourly medians per hour from msv2_sensor_hourly_moisture, and one air value per sensor. These
# reproduce exactly that, so the replay and the TypeScript port can be compared hour by hour.

RSOIL_OPEN_DECI = 4000000      # MSV4's Rsoil ceiling in 0.1 ohm: nothing conducting (reading.RSOIL_DECIOHM_OPEN)
AIR_REF_RSOIL_OHM = 50000.0    # an hour this dry before the first soil hour is air (AIR_RSOIL_ANY_OHM)
AIR_REF_MIN_HOURS = 3


def soil_capacitance(cd, cm, cd_air):
    """comp._soil()'s soil capacitance from an hour's medians: Cd above air, behind the contact capacitance."""
    if cd is None or cm is None or cd_air is None or cm <= 0.0:
        return None
    cx = cd - cd_air
    return cx * (1.0 + cx / cm)


def cloud_hour_rows(sensor: int, path: Path | None = None, *, end: datetime | None = None) -> list[dict]:
    """The hourly aggregates migration 046 stores, from the raw-history cache (one dict per hour with rows)."""
    path = path or reading.history_csv(sensor)
    buckets: dict[int, list[dict]] = {}
    with path.open(encoding="utf-8") as handle:
        for record in csv.DictReader(handle):
            stamp = record["timestamp_iso"].replace(" ", "T")
            if stamp.endswith("+00"):
                stamp += ":00"
            when = datetime.fromisoformat(stamp).astimezone(timezone.utc)
            if end is not None and when >= end:
                continue
            buckets.setdefault(int(when.timestamp() // 3600), []).append(record)
    out = []
    for hour in sorted(buckets):
        rec = buckets[hour]
        parsed = [x for x in rec if x.get("moisture_scale") == "4" and x.get("tank_phase") == "1"
                  and x.get("raw_fdc_counts") and x.get("bare_tank_fdc_counts") and x.get("moisture")]
        unparsed_zero = sum(1 for x in rec if x not in parsed and x.get("moisture") == "0")
        is_open = [int(x["raw_fdc_counts"]) >= RSOIL_OPEN_DECI for x in parsed]
        word = [int(x["bare_tank_fdc_counts"]) for x in parsed]
        out.append({
            "hour": hour,
            "n": len(rec),
            "open": (sum(is_open) + unparsed_zero) / len(rec),
            "y": med([int(x["moisture"]) for x, o in zip(parsed, is_open) if not o]),
            "cd": med([((w >> 32) & 0xFFFF) / 100.0 for w in word if (w >> 32) & 0xFFFF]),
            "cm": med([0.0 if o else (w & 0xFFFF) / 10.0 for w, o in zip(word, is_open)]),
            "rsoil": med([int(x["raw_fdc_counts"]) / 10.0 for x, o in zip(parsed, is_open) if not o]),
            "tip": med([int(x["board_temp_quarter_c"]) / 4 for x in rec if x.get("board_temp_quarter_c")]),
        })
    return out


def auto_air_cd(rows: list[dict]):
    """The air value the service takes when none is stored: the median Cd of the air hours (Rsoil above
    50 kohm, or nothing conducting) before the first in-soil hour, if there are AIR_REF_MIN_HOURS of them.
    Every probe sits in air before it goes into a pot; with Cp built into the firmware, Cd in air then holds
    for every later boot of that board."""
    air = []
    for r in rows:
        if r["n"] == 0:
            continue
        dry = (r["open"] or 0) >= 0.5 or r["y"] is None or (r["rsoil"] is not None and r["rsoil"] > AIR_REF_RSOIL_OHM)
        if not dry:
            break
        if r["cd"] is not None:
            air.append(r["cd"])
    return statistics.median(air) if len(air) >= AIR_REF_MIN_HOURS else None


def hours_from_cloud_rows(rows: list[dict], cd_air=None) -> list[dict]:
    """run()'s hourly input from cloud rows: every clock hour from first to last, gaps empty."""
    by_hour = {r["hour"]: r for r in rows}
    if cd_air is None:
        cd_air = auto_air_cd(rows)
    hours = []
    for hour in range(rows[0]["hour"], rows[-1]["hour"] + 1):
        r = by_hour.get(hour)
        t = datetime.fromtimestamp(hour * 3600, tz=timezone.utc)
        if r is None:
            hours.append({"t": t, "n": 0, "open": None, "y": None, "cs": None, "cm": None, "rsoil": None,
                          "tip": None, "rssi": None})
            continue
        cs = None if (r["open"] or 0) >= 0.5 else soil_capacitance(r["cd"], r["cm"], cd_air)
        hours.append({"t": t, "n": r["n"], "open": r["open"], "y": r["y"], "cs": cs, "cm": r["cm"],
                      "rsoil": r["rsoil"], "tip": r["tip"], "rssi": None})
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
    pre_rc: float | None = None          # the refill channel (REFILL_CHANNEL), spliced like cs
    settled_rc: float | None = None
    dry_rc_rate: float | None = None
    confirmed: bool = True               # False: a rise without a contact-capacitance rise
    carried: float | None = None         # the balance's own share remaining just before this watering
    settle_from: int | None = None       # the last pour merged into this watering (None: i itself)

    @property
    def anchor(self) -> int:
        return self.i if self.settle_from is None else self.settle_from


@dataclass
class Segment:
    start: int
    waterings: list = field(default_factory=list)
    taught: dict | None = None
    uncertain: bool = False


def _located(h: dict) -> bool:
    """Whether any reading of the hour can tell soil from air. An hour of repeated packets alone cannot: a gap."""
    return bool(h["n"]) and (h["y"] is not None or (h["open"] or 0) > 0)


def _is_air(hours: list[dict], ctx: list[str], i: int) -> bool:
    """Whether hour i was measured in air (see AIR_RSOIL_ANY_OHM). ctx is filled up to i."""
    h = hours[i]
    if (h["open"] or 0) >= 0.5 or h["y"] is None:
        return True
    cs, rsoil, cm = h["cs"], h["rsoil"], h["cm"]
    if rsoil is not None and rsoil > AIR_SURE_RSOIL_OHM and (cs is None or cs < AIR_SURE_CS_PF):
        return True
    likely = (cs is None or cs < AIR_CS_PF) and (
        (rsoil is not None and rsoil > AIR_RSOIL_ANY_OHM)
        or (cm is not None and cm < AIR_CM_PF and (rsoil is None or rsoil > AIR_RSOIL_OHM)))
    if not likely:
        return False
    # Already in air, or nothing recent in the soil to compare with: the limits decide.
    last = next((j for j in range(i - 1, max(0, i - AIR_JUMP_HOURS) - 1, -1) if ctx[j] != "gap"), None)
    if last is None or ctx[last] == "air":
        return True
    recent = [j for j in range(max(0, i - AIR_JUMP_HOURS), i) if ctx[j] == "soil"][-AIR_JUMP_READINGS:]
    was_cs = med([hours[j]["cs"] for j in recent if hours[j]["cs"] is not None])
    was_rsoil = med([hours[j]["rsoil"] for j in recent if hours[j]["rsoil"] is not None])
    if cs is None or was_cs is None:
        return True
    return was_cs - cs >= AIR_JUMP_CS_PF or (
        rsoil is not None and was_rsoil is not None and rsoil >= AIR_JUMP_RSOIL * was_rsoil)


def run(hours: list[dict], end_utc: datetime | None = None) -> dict:
    n = len(hours)
    ctx = ["gap"] * n
    moved = [False] * n
    for i, h in enumerate(hours):
        if end_utc and h["t"] >= end_utc:
            ctx[i] = "gap"
            continue
        if not _located(h):
            continue
        ctx[i] = "air" if _is_air(hours, ctx, i) else "soil"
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
    rc_offset = 0.0
    rc = [None] * n
    rcraw = [h.get(REFILL_CHANNEL) for h in hours]
    ys = [None] * n                       # spliced number
    events = []
    segments: list[Segment] = []
    seg: Segment | None = None
    last_soil = None                      # index of the last in-soil hour
    skip_until = -1
    steady_from = -1                      # raw numbers from here on share one offset (a step may compare them)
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
    balance = [None] * n                  # the level-free water balance, run from teaching onward
    spread = [None] * n
    state = ["-"] * n
    level = [None] * n

    def book_watering(k, dy, confirmed):
        if not confirmed and seg.taught is None:
            # The teaching interval can no longer span two confirmed waterings.
            seg.waterings.clear()
        pre_s = med(soil_window(k - 6, k))
        if seg.waterings:
            seg.waterings[-1].next_i = k
            seg.waterings[-1].rate_before_next = rate24(k - 1)
        pre_cs = med(cs[max(seg.start, k-6):k], minimum=3)
        pre_rc = med(rc[max(seg.start, k-6):k], minimum=3)
        dry_rate = dry_rc = None
        if seg.waterings and k - 54 >= seg.waterings[-1].i + SETTLE_H[1]:
            # Two same-clock windows reduce day/night bias at the dry end of the cycle.
            earlier = med(cs[k-54:k-48], minimum=3)
            if earlier is not None and pre_cs is not None:
                dry_rate = (earlier - pre_cs) / 48
            earlier = med(rc[k-54:k-48], minimum=3)
            if earlier is not None and pre_rc is not None:
                dry_rc = (earlier - pre_rc) / 48
        carried = next((balance[j] for j in range(k - 1, max(seg.start, k - 72) - 1, -1)
                        if balance[j] is not None), None) if seg.taught else None
        seg.waterings.append(Watering(i=k, t=hours[k]["t"], pre=pre_s, step_raw=dy,
                                      pre_cs=pre_cs, dry_cs_rate=dry_rate,
                                      pre_rc=pre_rc, dry_rc_rate=dry_rc, confirmed=confirmed,
                                      carried=carried))

    for i, h in enumerate(hours):
        c = ctx[i]
        if c == "soil":
            # Hours paused only for heat were measured WITH the probe in the soil: nothing to splice,
            # and a step during or after them is found by the step test across them. Treating them as an
            # absence (as before 2026-12-07 evening) shut the step test for 6 h after every warm noon and let the
            # splice swallow a step in its settle hours: the 12-07 17:00 half-pull of sensor 14.
            hot_only = last_soil is not None and all(ctx[j] == "hot" for j in range(last_soil + 1, i))
            if last_soil is not None and i - last_soil > 1 and seg is not None and not hot_only:
                if pending_return:
                    # The return before this one never settled, so the absence runs on from the same last
                    # settled soil hour. 2026-12-12: one wet-blade hour on the bench counted as a return,
                    # and sensor 10's insertion a day later was spliced onto a pot it had left 22 days before.
                    _, before, r_before, il, _ = pending_return
                else:
                    il = last_soil
                    # 2026-12-23: the last hour heard was itself the first of a rise the step test had no time to
                    # judge (a receiver restart in the hour after a watering). Measure from the hour before it, or
                    # that wet hour hides the watering.
                    if (il - 1 >= seg.start and ctx[il - 1] == "soil" and hours[il]["y"] is not None
                            and hours[il - 1]["y"] is not None
                            and not (seg.waterings and seg.waterings[-1].i >= il)
                            and hours[il]["y"] - hours[il - 1]["y"] > max(STEP_SIGMA * noise(il), STEP_FLOOR)):
                        il -= 1
                    before, r_before = med(soil_window(il - 2, il + 1)), rate24(il)
                pending_return = (i, before, r_before, il, i - il - 1)
            if seg is None:
                seg = Segment(start=i)
                segments.append(seg)
                events.append({"i": i, "kind": "insertion", "note": "first soil"})
                skip_until = i + 24
                steady_from = i
            if pending_return and i >= pending_return[0] + RETURN_SETTLE_H:
                ir, before, r_before, il, gap = pending_return
                age = il - seg.start
                after = med([hours[j]["y"] for j in range(i - 1, i + 1) if ctx[j] == "soil" and hours[j]["y"] is not None])
                # Nothing measured the probe out of the soil: the hours between were too hot to use, or
                # nothing reached the cloud. Such an absence is not handling, so it never starts a new
                # segment however young this one is (a warm afternoon on day 1 is not a re-insertion).
                unseen = all(ctx[j] != "air" for j in range(il + 1, ir))
                # Measured in AIR means handled, and nothing says it went back into the same pot: always a new
                # segment (maintainer 2026-12-14). Splicing it, as before for 48 h or less, gave a freshly
                # watered pot the old pot's WATER NOW for a week in a third of simulated pot moves.
                if unseen and gap <= SPLICE_MAX_GAP_H and before is not None and after is not None:
                    # Match the hours of day and the temperature change during this absence.
                    since = seg.waterings[-1].i + SETTLE_H[0] if seg.waterings else seg.start
                    change = return_change(il, i, since, ys)
                    expect = before + (change if change is not None else (r_before or 0.0) * (i - il))
                    delta = (after - offset) - expect
                    before_cs = med(cs[max(seg.start, il-2):il+1])
                    after_cs = med([hours[j]["cs"] for j in (i-1, i)])
                    new_cs_offset = new_rc_offset = None
                    if before_cs is not None and after_cs is not None:
                        new_cs_offset = after_cs - before_cs - (return_change(il, i, since, cs) or 0.0)
                    before_rc = med(rc[max(seg.start, il-2):il+1])
                    after_rc = med([rcraw[j] for j in (i-1, i)])
                    if before_rc is not None and after_rc is not None:
                        new_rc_offset = after_rc - before_rc - (return_change(il, i, since, rc) or 0.0)
                    # A watering while nothing was heard (a receiver outage): the stored number, the soil
                    # capacitance and the contact capacitance all rose across the gap, as at a watering
                    # step. Splicing that away would read a just-watered pot as dry for a whole cycle.
                    # Only where nothing saw the probe out of the soil: a reseat is measured as air.
                    pre_cm = [hours[j]["cm"] for j in range(max(seg.start, il - 3), il + 1)
                              if ctx[j] == "soil" and hours[j]["cm"] is not None]
                    post_cm = med([hours[j]["cm"] for j in (i - 1, i) if hours[j]["cm"] is not None])
                    gap_dcs = None if new_cs_offset is None else new_cs_offset - cs_offset
                    cap_floor = max(0.5, 0.1 * ((seg.taught or {}).get("cs_step") or 0))
                    watered = (unseen and delta > max(STEP_SIGMA * noise(il + 1), STEP_FLOOR)
                               and gap_dcs is not None and gap_dcs > cap_floor
                               and bool(pre_cm) and post_cm is not None and post_cm > max(pre_cm))
                    if not watered:
                        offset += delta
                        cs_offset = new_cs_offset if new_cs_offset is not None else cs_offset
                        rc_offset = new_rc_offset if new_rc_offset is not None else rc_offset
                    for j in range(ir, i):
                        if hours[j]["y"] is not None and ctx[j] == "soil":
                            ys[j] = hours[j]["y"] - offset
                    steady_from = ir
                    if watered:
                        last_w = seg.waterings[-1] if seg.waterings else None
                        if last_w is not None and last_w.next_i is None and ir - last_w.anchor < SETTLE_H[1]:
                            last_w.settle_from = ir
                            last_w.step_raw += delta
                            events.append({"i": ir, "kind": "pour merged", "dy": delta, "dcs": gap_dcs,
                                           "gap_h": gap, "across_gap": True})
                        else:
                            book_watering(ir, delta, True)
                            events.append({"i": ir, "kind": "watering", "dy": delta, "dcs": gap_dcs,
                                           "gap_h": gap, "across_gap": True})
                    else:
                        events.append({"i": ir, "kind": "return (spliced)", "delta": delta, "gap_h": gap,
                                       "unseen": unseen})
                else:
                    seg = Segment(start=ir)
                    segments.append(seg)
                    offset = 0.0
                    cs_offset = 0.0
                    rc_offset = 0.0
                    for j in range(ir, i):
                        if hours[j]["y"] is not None and ctx[j] == "soil":
                            ys[j] = hours[j]["y"]
                    events.append({"i": ir, "kind": "insertion", "note": f"new segment (in soil {age} h before, out {gap} h)"})
                    skip_until = ir + 24
                    steady_from = ir
                pending_return = None
                # A window straddling the return cannot distinguish handling from a watering.
                skip_until = max(skip_until, i + STEP_PRE_H)
                for j in range(ir, i):
                    cs[j] = hours[j]["cs"] - cs_offset if hours[j]["cs"] is not None else None
                    rc[j] = rcraw[j] - rc_offset if rcraw[j] is not None else None
            last_soil = i
            ys[i] = h["y"] - offset if h["y"] is not None else None
            cs[i] = h["cs"] - cs_offset if h["cs"] is not None else None
            rc[i] = rcraw[i] - rc_offset if rcraw[i] is not None else None

        # step detection, confirmed STEP_POST_H - 1 hours after the step hour
        k = i - (STEP_POST_H - 1)
        if seg is not None and k > seg.start + STEP_PRE_H and k > skip_until and pending_return is None:
            post_idx = [j for j in range(k, i + 1) if ctx[j] == "soil" and hours[j]["y"] is not None]
            # The last STEP_PRE_H in-soil hours before the step, reaching back across hot hours (12 h
            # at most), never across a splice or a shift: raw numbers either side of one differ by its offset.
            pre_idx = [j for j in range(k - 1, max(seg.start, steady_from, k - 12) - 1, -1)
                       if ctx[j] == "soil" and hours[j]["y"] is not None][:STEP_PRE_H][::-1]
            if len(post_idx) == STEP_POST_H and len(pre_idx) >= 3:
                pre = med([hours[j]["y"] for j in pre_idx])
                post = med([hours[j]["y"] for j in post_idx])
                # take out the drying trend over the distance between the window centres (3.5 h unless
                # hot hours separate them)
                trend = [hours[j]["y"] - hours[j - 1]["y"] for j in range(k - 13, k)
                         if j > 0 and ctx[j] == "soil" and ctx[j - 1] == "soil"
                         and hours[j]["y"] is not None and hours[j - 1]["y"] is not None]
                centres = statistics.mean(post_idx) - statistics.mean(pre_idx)
                dy = post - pre - (statistics.median(trend) * centres if len(trend) >= 6 else 0.0)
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
                    # The step is measured on in-soil, normal-temperature hours either side, so a hot hour
                    # at the jump itself does not make it a temperature effect: the change persisted into
                    # cool hours. It is classified by its signals like any other step (once, a hot jump
                    # hour booked even a FALL as a watering).
                    # Without a soil capacitance this boot (no air value on record) the contact
                    # capacitance, a raw fit field, confirms alone: otherwise such a boot never teaches.
                    if dy > 0 and (dcs is None or dcs > cap_floor) and cm_rise:
                        kind = "watering"
                    elif dy > 0 and (dcs is None or dcs > 0.5 or cm_rise):
                        kind = "unconfirmed rise"
                    else:
                        kind = "shift"
                    last_w = seg.waterings[-1] if seg.waterings else None
                    raw_kind = kind
                    if (kind in ("watering", "unconfirmed rise") and last_w is not None and last_w.next_i is None
                            and k - last_w.anchor < SETTLE_H[1]):
                        # A rise while the last watering is still settling is a second pour of it (or
                        # handling during it): one watering, measured after the last pour. Booking it as
                        # a new watering would end the first before its refill was ever measured.
                        kind = "pour merged"
                    ev = {"i": k, "kind": kind, "dy": dy, "dcs": dcs, "hot_hour": hot}
                    if kind == "pour merged":
                        ev["merged"] = raw_kind
                    events.append(ev)
                    skip_until = k + 6
                    if kind == "shift":
                        steady_from = k
                        offset += dy
                        cs_offset += dcs or 0.0
                        pre_rc_raw = med([rcraw[j] for j in pre_idx])
                        post_rc_raw = med([rcraw[j] for j in post_idx])
                        if pre_rc_raw is not None and post_rc_raw is not None:
                            rc_offset += post_rc_raw - pre_rc_raw
                        for j in range(k, i + 1):
                            if hours[j]["y"] is not None:
                                ys[j] = hours[j]["y"] - offset
                            if hours[j]["cs"] is not None:
                                cs[j] = hours[j]["cs"] - cs_offset
                            if rcraw[j] is not None:
                                rc[j] = rcraw[j] - rc_offset
                    elif kind == "pour merged":
                        last_w.settle_from = k
                        last_w.step_raw += dy
                        if raw_kind == "unconfirmed rise":
                            # Without the contact-capacitance rise this may be a knock, not a second pour:
                            # the watering's settled level can no longer be trusted to teach, and after
                            # teaching its refill is doubted like any unconfirmed rise.
                            last_w.confirmed = False
                    else:
                        # An unconfirmed rise cannot be put to the user (display only), so it is
                        # taken as a watering: the plant-safe guess, since calling a real watering a
                        # knock would ask for water on a wet pot. It starts a cycle; it never teaches.
                        book_watering(k, dy, kind == "watering")

        # settle bookkeeping
        if seg is not None:
            for w in seg.waterings:
                if i == w.anchor + STEP_AT[1] and w.next_i is None and pending_return is None:
                    least = min(7, STEP_AT[1] - STEP_AT[0])
                    w.settled = med(soil_window(w.anchor + STEP_AT[0], i + 1), minimum=least)
                    w.settled_cs = med(cs[w.anchor + STEP_AT[0]:i+1], minimum=least)
                    w.settled_rc = med(rc[w.anchor + STEP_AT[0]:i+1], minimum=least)
                if i == w.anchor + SETTLE_H[1] + 24 and w.next_i is None:
                    w.rate_settle = rate24(i)
            # teaching: fixed once TEACH waterings have settled (and the first interval is known)
            ws = seg.waterings[-TEACH:]
            if (seg.taught is None and len(ws) == TEACH and all(w.confirmed for w in ws)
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
                if all(w.pre_rc is not None and w.settled_rc is not None for w in ws):
                    seg.taught.update(rc_line=statistics.mean(w.pre_rc for w in ws),
                                     rc_step=statistics.mean(w.settled_rc-w.pre_rc for w in ws),
                                     rc_rate=med([w.dry_rc_rate for w in ws if (w.dry_rc_rate or 0) > 0]))
                    # How far each channel's two teaching refills disagree, as a share of its taught step.
                    seg.taught.update(
                        y_spread=(max(w.settled - w.pre for w in ws) - min(w.settled - w.pre for w in ws)) / step,
                        rc_spread=(max(w.settled_rc - w.pre_rc for w in ws) - min(w.settled_rc - w.pre_rc for w in ws))
                        / seg.taught["rc_step"])

        # estimators
        lv = med(soil_window(i - 2, i + 1)) if c == "soil" else None
        level[i] = lv
        if c != "soil" or pending_return:
            state[i] = f"paused ({c if c != 'soil' else 'return'})"
            continue
        if seg is None or seg.taught is None:
            state[i] = "-"
            continue
        T = seg.taught
        cur = seg.waterings[-1]
        since = i - cur.i
        if i - cur.anchor < SETTLE_H[0]:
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
        # After an unconfirmed rise the absolute level may carry an offset the model accepted as
        # water, and the fixed line would read it as water for good; from then on in this segment
        # the verdict comes from the level-free balance instead.
        doubted = WINDOW == "hybrid" and any(not w.confirmed and w.i >= T["at"] for w in seg.waterings)
        provisional = None
        if cur.settled_rc is None:
            provisional = med(rc[cur.i + PROVISIONAL_FROM_H:i + 1], minimum=1)
        balance[i] = balance_estimate(T, cur, since, fused2[i], provisional)
        if WINDOW == "balance":
            revised[i] = balance[i]
        elif doubted or cur.pre_rc is None or (cur.settled_rc is None and cur.settled is not None):
            # No refill channel for this watering (a boot without an air value): the balance, which
            # measures the refill on the stored number as a difference, so a level offset cannot
            # enter it. The refill-aware level test read both sensor-10 top-ups as full (41, 133 h late).
            revised[i] = balance[i]
        else:
            revised[i] = refill_estimate(T, cur, since, fused2[i])
        f = statistics.median(vals)
        fused[i] = f
        spread[i] = max(vals) - min(vals)
        state[i] = verdict(revised[i])

    return {"hours": hours, "ctx": ctx, "moved": moved, "ys": ys, "level": level, "events": events,
            "segments": segments, "est": est, "fused": fused, "fused2": fused2, "revised": revised, "balance": balance, "cs": cs, "rc": rc,
            "spread": spread, "state": state}


def verdict(value):
    if value <= F_OVERDUE:
        return "overdue"
    return "water now" if value <= F_OPEN else "ok"


def refill_estimate(taught, watering, elapsed, full_estimate):
    span = taught.get("rc_step")
    rate = taught.get("rc_rate")
    if not span or span <= 0 or not rate or watering.pre_rc is None or watering.settled_rc is None:
        return full_estimate     # run() hands a watering without the channel to the balance
    dry = taught["rc_line"]
    if watering.settled_rc >= dry + PARTIAL_FILL * span or watering.settled_rc <= watering.pre_rc:
        return full_estimate
    # Convert the refill to a fraction of a taught cycle. Carry the signed pre-watering
    # balance forward using the dry-end slope observed before teaching finished.
    refill = (watering.settled_rc - watering.pre_rc) / span
    balance_hours = (watering.pre_rc - dry) / rate
    interval = taught["interval_h"]
    return refill + max(-1.0, min(1.0, balance_hours / interval)) - elapsed / interval


def balance_estimate(taught, watering, elapsed, full_estimate, provisional=None):
    """Running water balance in shares of the taught usable drop, never reading the absolute level.

    Credit: this watering's refill on the refill channel (a difference, so a level offset between
    cycles cannot enter it), added to the balance the window itself carried into the watering and
    capped at BALANCE_CAP (a pot cannot hold more than a full watering leaves). Debit: the taught
    interval. Before the refill is measured (12-24 h) a provisional refill from the hours since
    PROVISIONAL_FROM_H is used when given, else the watering is taken as full (late-biased)."""
    span = taught.get("rc_step")
    interval = taught["interval_h"]
    rc_ok = bool(span and span > 0 and watering.pre_rc is not None)
    if not rc_ok and not (taught.get("step") and watering.pre is not None):
        return full_estimate
    # No balance before this watering (a teaching watering, or a rise in the very hour teaching
    # finished): take it as leaving the pot full, the late-biased reading.
    carried = watering.carried if watering.carried is not None else BALANCE_CAP
    if rc_ok:
        settled = watering.settled_rc if watering.settled_rc is not None else provisional
        refill = None if settled is None else max(0.0, settled - watering.pre_rc) / span
    else:
        # No refill channel this boot (no air value): the stored number alone measures the refill.
        refill = None if watering.settled is None else max(0.0, watering.settled - watering.pre) / taught["step"]
    if (rc_ok and refill is not None and REFILL_COMBINE == "teach-weighted" and watering.settled is not None
            and taught.get("step") and taught.get("rc_spread") is not None):
        # Weight each channel by how consistently it measured the two (full) teaching refills.
        ry = max(0.0, watering.settled - watering.pre) / taught["step"]
        wc = 1.0 / max(SPREAD_FLOOR, taught["rc_spread"]) ** 2
        wy = 1.0 / max(SPREAD_FLOOR, taught["y_spread"]) ** 2
        share = min(WEIGHT_RANGE[1], max(WEIGHT_RANGE[0], wc / (wc + wy)))
        refill = share * refill + (1.0 - share) * ry
    elif rc_ok and refill is not None and REFILL_WETTER and watering.settled is not None and taught.get("step"):
        # The two pots disagree on which channel reads a refill truly (sensor 10: capacitance;
        # sensor 11: the stored number). Credit the larger, so a disagreement can only make the
        # verdict later, never early.
        refill = max(refill, max(0.0, watering.settled - watering.pre) / taught["step"])
    if LINE_ABOVE_DRY is None:
        start = BALANCE_CAP if refill is None else min(BALANCE_CAP, carried + refill)
        return start - elapsed / interval
    # Drydown proportional to the water above the pot's dry asymptote (fitted on the scale: 16.5 g
    # RMS on sensor 10, 4.5 g on sensor 11, against 32 g and 23 g for one linear rate). In shares of
    # the usable drop the line sits LINE_ABOVE_DRY above that asymptote, and the taught interval fixes
    # the decay: (1 + a) exp(-k T) = a. A pot left past the line therefore dries ever more slowly
    # instead of running a deficit up without limit.
    a = LINE_ABOVE_DRY
    k = math.log((1.0 + a) / a) / interval
    full = BALANCE_CAP + a
    water = full if refill is None else min(full, max(0.0, carried + a) + refill)
    return water * math.exp(-k * elapsed) - a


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
            if not h["n"]:
                continue
            # As the cloud's hourly series has it (migration 045): an open reading, or Rsoil at or above
            # 60 kohm (air at R15 5.6 kohm), is "nothing conducting", 0, so region.ts sees an insertion.
            if (h["open"] or 0) >= 0.5 or (h["rsoil"] is not None and h["rsoil"] >= 60000.0):
                w.writerow([h["t"].strftime("%Y-%m-%d %H:%M:%S+00"), 0, 1, 4, h["tip"]])
            elif h["y"] is not None:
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
        # taken as a watering: a new cycle starts (settling), and it does not re-teach
        assert trial["state"][345] == "settling" and trial["state"][490] == "ok", (trial["state"][345], trial["state"][490])
        assert trial["segments"][-1].taught == m["segments"][-1].taught
        # the cycle after the next real watering is not poisoned by the accepted offset
        first = lambda states: next(i for i in range(470, len(states)) if states[i] in ("water now", "overdue"))
        assert abs(first(trial["state"]) - first(m["state"])) <= 8, (first(trial["state"]), first(m["state"]))

    # the balance: a full watering reaches the line at the taught interval, and a pot carried past
    # the line dries ever more slowly instead of running its deficit up without limit
    T = dict(rc_step=10, rc_line=15, rc_rate=0.05, interval_h=200, at=0)
    full = Watering(0, t0, 1000, 800, pre_rc=15, settled_rc=25, carried=0.0)
    assert math.isclose(balance_estimate(T, full, 0, None), 1.0)
    assert math.isclose(balance_estimate(T, full, 200, None), 0.0, abs_tol=1e-12)
    past = Watering(0, t0, 1000, 800, pre_rc=12, settled_rc=17, carried=-0.5)
    assert math.isclose(balance_estimate(T, past, 0, None), 0.0, abs_tol=1e-12)
    assert balance_estimate(T, full, 10_000, None) > -LINE_ABOVE_DRY
    # no balance before the watering (a rise in the hour teaching finished): taken as full, not dry
    unknown = Watering(0, t0, 1000, 800, pre_rc=15, settled_rc=16, carried=None)
    assert math.isclose(balance_estimate(T, unknown, 0, None), 1.0)
    # the channels disagree on the refill: the larger is credited, so disagreement only delays
    T["step"] = 5000
    split = Watering(0, t0, 1000, 800, pre_rc=12, settled_rc=17, carried=-0.5, settled=1000 + 0.9 * 5000)
    assert math.isclose(balance_estimate(T, split, 0, None), 0.4, abs_tol=1e-9)

    # a second pour 6 h into the 260 watering is one watering, measured after the last pour
    second = copy.deepcopy(hours)
    for h in second[266:]:
        h["y"] += 2500.0
        h["cs"] += 4.0
        h["cm"] += 4.0
    trial = run(second)
    kinds = [(e["i"], e["kind"]) for e in trial["events"]]
    assert [i for i, k in kinds if k == "watering"] == waters and any(k == "pour merged" for _, k in kinds), kinds
    w260 = next(w for s in trial["segments"] for w in s.waterings if abs(w.i - 260) <= 1)
    assert w260.anchor >= 265 and w260.settled_cs is not None and w260.settled_cs > w260.pre_cs + 12, w260   # first pour alone: ~9.1

    # at R15 = 5.6 kohm: high resistance with soil capacitance is dry soil, not air
    dry = copy.deepcopy(hours)
    for h in dry[480:500]:
        h["rsoil"] = 120000.0
    assert all(c == "soil" for c in run(dry)["ctx"][480:500])
    for h in dry[480:500]:
        h["cs"], h["cm"] = 0.1, 20.0
    assert all(c == "air" for c in run(dry)["ctx"][480:500])

    # hours of repeated packets alone say nothing: neither air nor a new pot
    repeats = copy.deepcopy(hours)
    for h in repeats[480:485]:
        h["open"], h["y"], h["cs"], h["cm"], h["rsoil"] = 0.0, None, None, None, None
    assert run(repeats)["ctx"][480:485] == ["gap"] * 5 and len(run(repeats)["segments"]) == len(run(hours)["segments"])

    # a lasting fall whose jump hour is hot is spliced as a shift, never booked as a watering
    hot = copy.deepcopy(hours)
    hot[380]["tip"] = 40.0
    for h in hot[380:]:
        h["y"] -= 1500.0
    trial = run(hot)
    ev380 = [e for e in trial["events"] if abs(e["i"] - 380) <= 1]
    assert ev380 and ev380[0]["kind"] in ("shift", "return (spliced)") and abs(ev380[0].get("delta", ev380[0].get("dy")) + 1500) < 100, ev380
    assert [e["i"] for e in trial["events"] if e["kind"] in ("watering", "unconfirmed rise")] == waters

    # a watering during a receiver outage: all three channels rose across the gap, so it is a watering,
    # not a return to splice away
    outage = copy.deepcopy(hours)
    for h in outage[560:]:
        h["y"] += 5000.0
        h["cs"] += 10.0
        h["cm"] += 10.0
    for h in outage[559:562]:
        h.update(n=0, open=None, y=None, cs=None, cm=None, rsoil=None, tip=None, mv=None, rssi=None)
    trial = run(outage)
    gap_w = [e for e in trial["events"] if e.get("across_gap")]
    assert len(gap_w) == 1 and gap_w[0]["kind"] == "watering" and abs(gap_w[0]["i"] - 562) <= 1, trial["events"][-4:]
    assert not any(e["kind"] == "return (spliced)" and e["i"] >= 559 for e in trial["events"])
    assert all(s not in ("water now", "overdue") for s in trial["state"][565:640]), sorted(set(trial["state"][565:640]))
    # the same rise after the probe was SEEN out of the soil may be another pot: a new segment, never a
    # watering and never joined to the old one
    reseat = copy.deepcopy(outage)
    for h in reseat[559:562]:
        h.update(n=60, open=1.0, y=None, cs=None, cm=0.0, rsoil=None, tip=22.0, mv=3800, rssi=-65)
    trial = run(reseat)
    assert not any(e.get("across_gap") for e in trial["events"])
    assert not any(e["kind"] == "return (spliced)" and e["i"] >= 559 for e in trial["events"])
    assert trial["segments"][-1].start == 562 and not [w for w in trial["segments"][-1].waterings if w.i < 566]
    # soil that dries out completely, a little every hour, never reads as air, whatever it ends at; pulling
    # the probe out of that same dry soil does, at once
    def drying(end_rsoil, end_cs, pulled):
        out = copy.deepcopy(hours[:500])
        base = out[-1]
        for k in range(120):
            f = min(1.0, (k + 1) / 100)
            out.append({**base, "t": base["t"] + timedelta(hours=k + 1), "tip": 22.0, "cm": 15.0,
                        "y": 9000.0 - 10 * k, "rsoil": 20000.0 * (end_rsoil / 20000.0) ** f,
                        "cs": 7.0 + (end_cs - 7.0) * f})
            if pulled and k >= 110:
                out[-1].update(rsoil=130000.0, cs=0.1)
        return run(out)["ctx"]
    for end_rsoil, end_cs in ((52000.0, 2.5), (84000.0, 1.6), (105000.0, 1.2), (125000.0, 0.9)):
        assert "air" not in drying(end_rsoil, end_cs, False)[24:], (end_rsoil, end_cs)
        got = drying(end_rsoil, end_cs, True)
        assert "air" not in got[24:610] and all(c == "air" for c in got[610:]), (end_rsoil, end_cs, got[600:])
    # one hour that reads as soil inside 52 h of air is not a return: the absence is the whole of it,
    # so what follows is a new pot (sensor 10, 2026-12-12)
    blip = copy.deepcopy(hours)
    for j in [*range(500, 525), *range(526, 552)]:
        blip[j].update(n=60, open=1.0, y=None, cs=None, cm=0.0, rsoil=None, tip=22.0, mv=3800, rssi=-65)
    trial = run(blip)
    assert [e["i"] for e in trial["events"] if e["kind"] == "insertion"] == [24, 552], trial["events"]
    # a warm afternoon on the first day pauses the advice; it is not a second insertion
    warm = copy.deepcopy(hours)
    for h in warm[38:42]:
        h["tip"] = 40.0
    trial = run(warm)
    assert [e["i"] for e in trial["events"] if e["kind"] == "insertion"] == [24], trial["events"][:4]
    assert all(s.startswith("paused") for s in trial["state"][38:42])
    # an hour paused for heat is not an absence: a half-pull 4 h after it (sensor 14, 12-07 17:00, an
    # hour after the 13:00 pause) is found and spliced as a shift, and a watering 4 h after one is booked
    half = copy.deepcopy(hours)
    half[356]["tip"] = 40.0
    for h in half[360:]:
        h["y"] -= 1800.0
        h["cs"] -= 3.0
        h["cm"] -= 7.0
    trial = run(half)
    assert not any(e["kind"] == "return (spliced)" for e in trial["events"]), trial["events"]
    pulled = [e for e in trial["events"] if abs(e["i"] - 360) <= 1]
    assert pulled and pulled[0]["kind"] == "shift" and abs(pulled[0]["dy"] + 1800) < 150, pulled
    late = copy.deepcopy(hours)
    late[waters[2] - 4]["tip"] = 40.0
    trial = run(late)
    assert [e["i"] for e in trial["events"] if e["kind"] in ("watering", "unconfirmed rise")] == waters, trial["events"]
    # a rise without contact capacitance 10 h into the first teaching watering may be a knock: it is
    # merged, and that watering no longer teaches (the next two confirmed ones do)
    knock = copy.deepcopy(hours)
    for h in knock[70:]:
        h["y"] += 1700.0
        h["cs"] += 3.0
    knock = [{**h, "cm": hours[j]["cm"]} for j, h in enumerate(knock)]
    trial = run(knock)
    merged = [e for e in trial["events"] if e["kind"] == "pour merged"]
    assert merged and merged[0]["merged"] == "unconfirmed rise", trial["events"][:6]
    taught_from = [w.i for s in trial["segments"] for w in s.waterings if w.teaches]
    assert taught_from and min(taught_from) > 200, taught_from

    pulled = inject(hours, hours[400]["t"], "pull", 5, delta_y=600, delta_cs=1)
    trial = run(pulled)
    assert all(s.startswith("paused") for s in trial["state"][400:408])
    for stop in (261, 285, 301, 405, 408, 463):
        prefix = run(pulled[:stop])
        assert prefix["state"] == trial["state"][:stop] and prefix["revised"] == trial["revised"][:stop]

    T = dict(rc_step=10, rc_line=15, rc_rate=0.05, interval_h=200)
    partial = Watering(0, t0, 1000, 800, pre_rc=13, settled_rc=17)
    assert math.isclose(refill_estimate(T, partial, 24, 0.9), 0.08)
    for pre, settled in ((13, 22), (None, 17), (13, None)):
        partial.pre_rc, partial.settled_rc = pre, settled
        assert refill_estimate(T, partial, 24, 0.9) == 0.9
    # with no refill channel (a boot without an air value) the balance measures the refill on the
    # stored number, as a difference
    T2 = dict(step=5000, interval_h=200, rc_step=10)
    lost = Watering(0, t0, 900, 1500, pre_rc=None, settled=900 + 0.3 * 5000, carried=-0.2)
    a = LINE_ABOVE_DRY
    assert math.isclose(balance_estimate(T2, lost, 0, None), (a - 0.2 + 0.3) - a)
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


_REGION_CACHE: dict = {}


def region_json(sensor, hours, scratch: Path, tag=""):
    """Run the production region (region.ts via node) over this record, hour by hour."""
    import subprocess
    if (sensor, tag) in _REGION_CACHE:
        return _REGION_CACHE[(sensor, tag)]
    csv_path = scratch / f"buckets_s{sensor}{tag}.csv"
    hours_to_buckets(hours, csv_path)
    out = scratch / f"region_s{sensor}{tag}.json"
    dump = scratch / "region_dump.mjs"
    dump.write_text(REGION_DUMP, encoding="utf-8")
    subprocess.run(["node", str(dump), str(ROOT), str(csv_path), str(out), REGION_FROM[sensor]], check=True,
                   capture_output=True)
    _REGION_CACHE[(sensor, tag)] = out
    return out


REGION_DUMP = """
import { readFileSync, writeFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
const root = process.argv[2];
const { deriveRegion } = await import(pathToFileURL(root + "/cloud/supabase/functions/receiver-snapshot/region.ts").href);
const { hourlyMedians } = await import(pathToFileURL(root + "/cloud/research/region_replay.mjs").href);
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


def truth_by_hour(ev):
    """Per model hour: "water" / "ok" from the scale, or None where the weighings cannot say.

    Within one cycle the pot only dries, so a stretch whose two bracketing weighings are both
    below (above) the target is below (above) it throughout, however long; a stretch that
    straddles the target is interpolated only when its weighings are at most 36 h apart. Hours
    before teaching finished and in the first 12 h after a watering are not scored."""
    m = ev["model"]
    times = [h["t"] + timedelta(hours=1) for h in m["hours"]]
    waterings = ev["waterings"]
    target = ev["target"]
    taught = next((times[s.taught["at"]] for s in m["segments"] if s.taught), None)
    out = []
    for t in times:
        if taught is None or t < taught:
            out.append(None)
            continue
        before = [w for w in waterings if w <= t]
        if not before or t < before[-1] + timedelta(hours=SETTLE_H[0]):
            out.append(None)
            continue
        c0 = before[-1]
        c1 = next((w for w in waterings if w > t), None)
        inside = sorted((w for w in ev["weighings"] if c0 <= w["time"] and (c1 is None or w["time"] < c1)),
                        key=lambda w: w["time"])
        a = [w for w in inside if w["time"] <= t]
        b = [w for w in inside if w["time"] > t]
        a = a[-1] if a else None
        b = b[0] if b else None
        state = None
        if a and a["grams"] <= target:
            state = "water"
        elif b and b["grams"] > target:
            state = "ok"
        elif a and b and (b["time"] - a["time"]) <= timedelta(hours=36):
            frac = (t - a["time"]) / (b["time"] - a["time"])
            state = "water" if a["grams"] + (b["grams"] - a["grams"]) * frac <= target else "ok"
        out.append(state)
    return out


# Weights the scale was watered at (sensor 10): the mean at the two teaching waterings, then the
# later waterings at 4,520 / 4,485 / 4,424 g. NEITHER IS A HEALTHY TARGET (maintainer, 2026-12-07):
# following the scale overwatered the plant, and the later waterings were smaller and rarer to let
# it recover (fleet.json, the Alocasia pot's watering_history_interpretation). The scale says when
# the pot reached a weight; these only test timing against such a crossing.
TARGETS = {10: (4639.5, 4580.0, 4520.0), 11: (1059.0,)}


def trust_report(sensor, ev, method=REVISED):
    """What a person reading the display would need to trust it, per cycle and target:
    where the first alert fell against the bracket of weighings around the scale's crossing
    (inside / before it, i.e. the pot was still above target / after it), how wide that bracket
    is, how many scored hours the scale can label each way, and how many hours after teaching the
    display could give no advice (paused)."""
    m = ev["model"]
    times = [h["t"] + timedelta(hours=1) for h in m["hours"]]
    taught = next((times[s.taught["at"]] for s in m["segments"] if s.taught), None)
    lines = [f"  trust ({method}):"]
    after = [s for t, s in zip(times, ev["methods"][method]) if taught and t >= taught]
    paused = sum(s.startswith("paused") for s in after)
    lines.append(f"    hours after teaching {len(after)}: no advice (paused) {paused} ({100 * paused / max(1, len(after)):.1f} %)")
    for target in TARGETS.get(sensor, (ev["target"],)):
        sub = {**ev, "target": target}
        truth = truth_by_hour(sub)
        lines.append(f"    target {target:.0f} g: scale labels {sum(t == 'water' for t in truth)} h dry, "
                     f"{sum(t == 'ok' for t in truth)} h above target")
        rows = score_cycles(m, {method: ev["methods"][method]}, ev["weighings"], ev["waterings"], target,
                            SOIL_END[sensor])
        for r in rows:
            alert, bracket = r[method], r["bracket"]
            if bracket is None:
                where = "no crossing between weighings this cycle"
            elif alert is None:
                where = "never alerted"
            else:
                a, z = bracket
                where = ("INSIDE the bracket" if a <= alert <= z else
                         f"BEFORE it by {(a - alert).total_seconds() / 3600:.0f} h (pot still above target)" if alert < a else
                         f"AFTER it by {(alert - z).total_seconds() / 3600:.0f} h")
            width = "" if bracket is None else f" bracket {local(bracket[0]):%m-%d %H}-{local(bracket[1]):%m-%d %H} ({(bracket[1] - bracket[0]).total_seconds() / 3600:.0f} h)"
            lines.append(f"      cycle {r['cycle']} watered {local(r['watered']):%m-%d %H}:{width}; first alert "
                         f"{'-' if alert is None else local(alert).strftime('%m-%d %H')}: {where}")
    print(chr(10).join(lines))


def hour_score(ev, method):
    """(hours late, hours early, hours scored) for one method against the scale."""
    truth = truth_by_hour(ev)
    late = early = scored = 0
    for t, s in zip(truth, ev["methods"][method]):
        s = "ok" if s == "not yet" else s          # region.ts spells "ok" as "not yet"
        if t is None or s not in ("ok", "water now", "overdue"):
            continue
        scored += 1
        says_water = s in ("water now", "overdue")
        late += t == "water" and not says_water
        early += t == "ok" and says_water
    return late, early, scored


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
    ax.set_title("(c) Water-balance verdict and earlier estimators (yellow band = water now, below it = overdue)",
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


def stress_record():
    base = load_hours(10, end=SOIL_END[10])
    utc = lambda s: datetime.fromisoformat(s).astimezone(timezone.utc)
    stressed = inject(base, utc("2026-10-23T10:00:00-07:00"), "pull", 5, delta_y=+600, delta_cs=+0.8)
    stressed = inject(stressed, utc("2026-10-26T08:00:00-07:00"), "shift", delta_y=-900, delta_cs=-0.3)
    stressed = inject(stressed, utc("2026-11-01T11:00:00-07:00"), "sun", 4, delta_y=-700, delta_cs=-1.0)
    return inject(stressed, utc("2026-11-12T08:00:00-08:00"), "shift", delta_y=+900, delta_cs=+0.6)


def step_per_gram(ev):
    """Units of the stored number per gram the scale gained, for each watering of sensor 10."""
    gained = {"10-10": 461, "10-19": 363, "10-30": 192, "11-10": 219.5, "11-15": 337}
    out = []
    for seg in ev["model"]["segments"]:
        for w in seg.waterings:
            key = f"{local(w.t):%m-%d}"
            if w.settled is not None and key in gained:
                out.append((key, gained[key], (w.settled - w.pre) / gained[key]))
    return out


def compare_step(out_dir, scratch):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    global STEP_AT
    variants = {"12-24 h median (as before)": (12, 24), "level 24 h later (22-26 h)": (22, 26)}
    records = {"Sensor 10 (real record)": (10, lambda: load_hours(10, end=SOIL_END[10]), ""),
               "Sensor 11 (real record)": (11, lambda: load_hours(11, end=SOIL_END[11]), ""),
               "Sensor 10, 4 injected disturbances": (10, stress_record, "_stress")}
    results = {}
    for vname, window in variants.items():
        STEP_AT = window
        for rname, (sensor, loader, tag) in records.items():
            ev = evaluate(sensor, loader(), scratch, tag)
            report(sensor, ev, f"{rname}, watering measured at {vname}")
            results[(vname, rname)] = ev
        print("  units per weighed gram (sensor 10): " + ", ".join(
            f"{k} {g:g} g -> {u:.1f}" for k, g, u in step_per_gram(results[(vname, "Sensor 10 (real record)")])))
    STEP_AT = (12, 24)

    methods = [REVISED, "FUSED E1+E3", "E3 timer", "E2 cycle-relative"]
    fig, axes = plt.subplots(1, len(records), figsize=(6.2 * len(records), 6.4), squeeze=False)
    for ax, rname in zip(axes[0], records):
        _style(ax)
        base = results[(list(variants)[0], rname)]
        cycles = [r["cycle"] for r in base["cycles"] if r["truth"] is not None]
        reg = {c: e for c, e, _ in cycle_errors(base)["region.ts (production)"]}
        for j, c in enumerate(cycles):
            ax.plot([j - 0.4, j + 0.4], [reg[c] / 24] * 2, color=COLORS["region.ts (production)"], lw=2,
                    label="region.ts (production)" if j == 0 else None)
        for m_i, name in enumerate(methods):
            x0 = (m_i - (len(methods) - 1) / 2) * 0.18
            for v_i, vname in enumerate(variants):
                errs = {c: (e, cen) for c, e, cen in cycle_errors(results[(vname, rname)])[name]}
                xs = [cycles.index(c) + x0 + (v_i - 0.5) * 0.07 for c in cycles if c in errs]
                ys = [errs[c][0] / 24 for c in cycles if c in errs]
                cen = [errs[c][1] for c in cycles if c in errs]
                filled = v_i == 1
                for x, y, cn in zip(xs, ys, cen):
                    ax.scatter(x, y, s=70, marker=MARKERS[name], linewidth=1.5, zorder=3,
                               color=COLORS[name] if filled and not cn else "white", edgecolor=COLORS[name])
                    if cn:
                        ax.annotate("", xy=(x, y + 0.6), xytext=(x, y), arrowprops=dict(arrowstyle="->", color=COLORS[name], lw=1))
                if v_i == 1:
                    for c in cycles:
                        a = {cc: e for cc, e, _ in cycle_errors(results[(list(variants)[0], rname)])[name]}.get(c)
                        b = errs.get(c, (None,))[0]
                        if a is not None and b is not None:
                            j = cycles.index(c)
                            ax.plot([j + x0 - 0.035, j + x0 + 0.035], [a / 24, b / 24], color=COLORS[name], lw=1, alpha=0.6)
        ax.axhline(0, color=INK, lw=1)
        ax.axhspan(-0.5, 0.5, color="#0aac23", alpha=0.08, lw=0)
        rows = {r["cycle"]: r for r in base["cycles"]}
        ax.set_xticks(range(len(cycles)))
        ax.set_xticklabels([f"cycle {c}\nwatered {local(rows[c]['watered']):%m-%d}" for c in cycles], fontsize=8)
        ax.set_ylabel("days late (+) / early (-) vs the scale", fontsize=9, color=INK)
        ax.set_title(rname, loc="left", fontsize=10, color=INK)
    from matplotlib.lines import Line2D
    handles = [Line2D([], [], color=COLORS["region.ts (production)"], lw=2, label="region.ts (production)")]
    handles += [Line2D([], [], marker=MARKERS[n], color=COLORS[n], ls="", ms=8, label=n) for n in methods]
    handles += [Line2D([], [], marker="o", mfc="white", mec=INK2, ls="", ms=8, label="hollow: watering measured 12-24 h (as before)"),
                Line2D([], [], marker="o", color=INK2, ls="", ms=8, label="filled: measured by the level 24 h later")]
    fig.legend(handles=handles, loc="lower center", ncol=4, fontsize=8, frameon=False)
    fig.suptitle("Does measuring each watering by its level 24 h later fix the late verdicts?\n"
                 "Each pair: hollow = before, filled = 24 h level, joined by a line. Green band = within half a day. "
                 "Arrow = never said water now before the next watering.", x=0.01, ha="left", fontsize=11, color=INK)
    fig.tight_layout(rect=(0, 0.1, 1, 0.9))
    path = out_dir / "watering_model_step24h_compare.png"
    fig.savefig(path, dpi=120)
    plt.close(fig)
    print("\nplot:", path)


def sweep_cases(step_h: int = 13):
    """Disturbances written into the real records: knocks of five sizes every step_h hours, and a
    second rise with contact capacitance 2-16 h after each real watering (a disturbance that looks
    exactly like water). Returns (name, sensor, hours)."""
    utc = timezone.utc
    cases = []
    for sensor, first in ((10, datetime(2026, 10, 20, 8, tzinfo=utc)), (11, datetime(2026, 10, 29, 8, tzinfo=utc))):
        base = load_hours(sensor, end=SOIL_END[sensor])
        cases.append((f"s{sensor} real", sensor, base))
        if sensor == 10:
            cases.append(("s10 stress", 10, stress_record()))
        t = first
        while t < datetime(2026, 11, 19, tzinfo=utc):
            for dy, dcs in ((600, 1.0), (900, 1.5), (1700, 3), (3000, 5), (5000, 8)):
                cases.append((f"s{sensor} knock {local(t):%m-%d %H} +{dy}", sensor, inject(base, t, "shift", delta_y=dy, delta_cs=dcs)))
            t += timedelta(hours=step_h)
        for w in pot_truth(sensor)[1]:
            for lag in (2, 5, 9, 16):
                at = w.astimezone(utc) + timedelta(hours=lag)
                if at < first - timedelta(days=2) or at >= SOIL_END[sensor].astimezone(utc):
                    continue
                rec = copy.deepcopy(base)
                i0 = next(i for i, h in enumerate(rec) if h["t"] >= at)
                for h in rec[i0:]:
                    if h["y"]:
                        h["y"] += 2500 if sensor == 10 else 4000
                    if h["cs"] is not None:
                        h["cs"] += 4.0 if sensor == 10 else 10.0
                    if h["cm"] is not None:
                        h["cm"] += 3.0
                cases.append((f"s{sensor} watering-like rise {local(at):%m-%d %H} (+{lag} h)", sensor, rec))
    return cases


def sweep(step_h: int = 13):
    """Score the refill-aware, hybrid and balance windows on every sweep case, by the scale."""
    import numpy as np
    global WINDOW
    targets = {10: statistics.mean([4674.0, 4605.0]), 11: statistics.mean([1068.0, 1050.0])}
    cases = sweep_cases(step_h)
    keep = WINDOW
    print(f"{len(cases)} records (real, stress, knocks every {step_h} h, watering-like rises); hours late (+) / early (-) vs the scale")
    for mode in ("refill-aware", "hybrid", "balance"):
        WINDOW = mode
        for sensor in (10, 11):
            errs, never, late_h, early_h, n = [], 0, 0, 0, 0
            for name, s, rec in cases:
                if s != sensor:
                    continue
                m = run(rec, SOIL_END[s].astimezone(timezone.utc))
                weighings, waterings = pot_truth(s)
                ev = {"model": m, "methods": {REVISED: m["state"]}, "weighings": weighings, "waterings": waterings, "target": targets[s]}
                late, early, _ = hour_score(ev, REVISED)
                rows = score_cycles(m, {REVISED: m["state"]}, weighings, waterings, targets[s], SOIL_END[s])
                never += sum(1 for r in rows if r["truth"] and r[REVISED] is None)
                errs += [(r[REVISED] - r["truth"]).total_seconds() / 3600 for r in rows if r["truth"] and r[REVISED]]
                late_h += late
                early_h += early
                n += 1
            e = np.array(errs)
            print(f"  {mode:12s} sensor {sensor} ({n}): worst early {e.min():+.0f} h, 5th pct {np.percentile(e, 5):+.0f}, median {np.median(e):+.0f}, "
                  f"95th {np.percentile(e, 95):+.0f}, worst late {e.max():+.0f} | cycles > 30 h early {int((e < -30).sum())} | "
                  f"never alerted {never} | late h {late_h}, early h {early_h}")
    WINDOW = keep


def _rounded_rows(rows):
    """Cloud rows at the precision the parity fixtures store (the replay then runs on exactly these)."""
    r4 = lambda v: None if v is None else round(float(v), 4)
    out = []
    for r in rows:
        out.append({"hour": r["hour"], "n": r["n"], "open": r4(r["open"]), "y": r4(r["y"]), "cd": r4(r.get("cd")),
                    "cm": r4(r["cm"]), "rsoil": r4(r["rsoil"]), "tip": r4(r["tip"]),
                    **({"cs": r4(r["cs"])} if "cs" in r else {})})
    return out


def _rows_from_hours(hours):
    """Dense run() hours as cloud rows that carry the soil capacitance directly (injected records)."""
    return [{"hour": int(h["t"].timestamp() // 3600), "n": h["n"], "open": h["open"], "y": h["y"], "cd": None,
             "cm": h["cm"], "rsoil": h["rsoil"], "tip": h["tip"], "cs": h["cs"]} for h in hours if h["n"]]


def _hours_from_rows(rows, cd_air):
    hours = hours_from_cloud_rows(rows, cd_air)
    by_hour = {r["hour"]: r for r in rows}
    for h in hours:
        r = by_hour.get(int(h["t"].timestamp() // 3600))
        if r is not None and "cs" in r:
            h["cs"] = r["cs"]
    return hours


def export_parity(out_dir: Path):
    """Fixtures for cloud/supabase/functions/receiver-snapshot/water-balance.test.ts: each record's cloud
    rows, the air value (null: the service takes it itself) and this replay's state and balance per hour."""
    out_dir.mkdir(parents=True, exist_ok=True)
    cases = []
    for sensor in (10, 11, 14):
        # sensor 14's fixture is FROZEN at its 2026-12-08 export (learning, no watering yet; its last hour was
        # partial then): slope.test.ts relies on it, so its rows are reused, never rebuilt from the growing cache.
        frozen = out_dir / "water-balance-sensor14.json"
        if sensor == 14 and frozen.exists():
            rows = json.loads(frozen.read_text(encoding="utf-8"))["rows"]
        else:
            rows = cloud_hour_rows(sensor, end=SOIL_END.get(sensor))
        cases.append((f"sensor{sensor}", rows, None))
    cases.append(("sensor10-stress", _rows_from_hours(stress_record()), 0.0))
    picks = ("s10 knock 10-21 03 +3000", "s10 knock 10-21 16 +3000", "s10 watering-like rise 10-30 17 (+2 h)", "s10 watering-like rise 10-31 07 (+16 h)",
             "s11 watering-like rise 10-27 14 (+2 h)", "s10 watering-like rise 10-19 09 (+9 h)",
             "s11 knock 10-31 18 +1700", "s10 knock 11-10 16 +900")
    for name, s, rec in sweep_cases(13):
        if name in picks:
            cases.append(("sweep-" + "".join(ch if ch.isalnum() else "-" for ch in name), _rows_from_hours(rec), 0.0))
    # 2026-12-15: the blade pushed deeper 100 h into the Begonia's 10-27 cycle (WATER NOW was due 11-03 02:00), so
    # the parity tests exercise the slope rule's depth-step clock (msv4_slope_rule.keep_clock_through_depth).
    # Clean push and the 12-07 half-pull of sensor 14 run in reverse: msv4_depth_reset_replay.py.
    import msv4_depth_reset_replay as depth_replay
    s11 = hours_from_cloud_rows(cloud_hour_rows(11, end=SOIL_END[11]))
    at = next(i for i, h in enumerate(s11) if h["t"] == datetime.fromisoformat("2026-10-31T16:00:00-07:00").astimezone(timezone.utc))
    cases.append(("depth-push-s11-10-31-16", _rows_from_hours(depth_replay.push(s11, at, 1.0, False)), 0.0))
    cases.append(("depth-pull-reversed-s11-10-31-16",
                  _rows_from_hours(depth_replay.inject_profile(s11, at, depth_replay.reversed_pull_profile())), 0.0))
    # 2026-12-23: the Hoya (frozen record of the timer tests) dried 104 h, then its own watering again. R*C holds
    # steady there, so the slope rule once took it for a push (msv4_slope_rule.py DEPTH_MAX). And the same with the
    # hours a receiver restart can lose right after a watering (pending_return in run()).
    hoya = json.loads((out_dir / "timer-sensor13.json").read_text(encoding="utf-8"))
    wet = next(i for i, r in enumerate(hoya["rows"]) if r["rsoil"] is not None and r["rsoil"] < 2500)
    dried = hoya["rows"][:wet + 104]
    again = [{**r, "hour": dried[-1]["hour"] + 1 + k} for k, r in enumerate(hoya["rows"][wet:wet + 96])]
    cases.append(("rewet-dry-s13", dried + again, hoya["cdAir"]))
    cases.append(("rewet-lost-hours-s13", dried + [r for k, r in enumerate(again) if k not in (1, 3)], hoya["cdAir"]))
    # 2026-12-24: board 5 (sensor 14) watered at 23:55 PST on 12-23, five hours after the room warmed 6 C. That warming
    # read as a shift, and the step test looks away for 6 h after one. Frozen real hours to 00:17, then the wet hour held.
    late = json.loads((out_dir / "late-watering-sensor14.json").read_text(encoding="utf-8"))
    last = late["rows"][-1]
    cases.append(("late-watering-s14", late["rows"] + [{**last, "hour": last["hour"] + k} for k in range(1, 21)], late["cdAir"]))
    for name, rows, cd_air in cases:
        rows = _rounded_rows(rows)
        air = auto_air_cd(rows) if cd_air is None else cd_air
        m = run(_hours_from_rows(rows, air))
        fixture = {"name": name, "cdAir": cd_air, "autoCdAir": auto_air_cd(rows) if cd_air is None else None,
                   "rows": rows, "state": m["state"],
                   "balance": [None if b is None else round(b, 9) for b in m["balance"]]}
        path = out_dir / f"water-balance-{name}.json"
        path.write_text(json.dumps(fixture, separators=(",", ":")), encoding="utf-8")
        taught = sum(1 for seg in m["segments"] if seg.taught)
        verdicts = sum(1 for st in m["state"] if st in ("ok", "water now", "overdue"))
        print(f"  {path.name}: {len(rows)} rows, {taught} taught segment(s), {verdicts} hours with a verdict")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--out", type=Path, default=OUT_DIR)
    parser.add_argument("--scratch", type=Path, default=None, help="where region replay inputs go (default: the system temp folder)")
    parser.add_argument("--sweep", action="store_true",
                        help="score refill-aware against the hybrid on hundreds of disturbed copies of the records")
    parser.add_argument("--export-parity", type=Path, default=None, metavar="DIR",
                        help="write the parity fixtures for the cloud port (water-balance.test.ts) into DIR")
    parser.add_argument("--compare-step", action="store_true",
                        help="score the 12-24 h step against the level 22-26 h after each watering, and plot both")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if args.sweep:
        sweep()
        return
    if args.export_parity:
        export_parity(args.export_parity)
        return
    args.out.mkdir(parents=True, exist_ok=True)
    import tempfile
    scratch = args.scratch or Path(tempfile.gettempdir()) / "msv4_watering_model"
    scratch.mkdir(parents=True, exist_ok=True)
    if args.compare_step:
        compare_step(args.out, scratch)
        return

    results = {}
    for sensor in (10, 11):
        ev = evaluate(sensor, load_hours(sensor, end=SOIL_END[sensor]), scratch)
        report(sensor, ev, "(real record)")
        trust_report(sensor, ev)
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
