"""The previous WATER NOW rule (drying speed, 2026-12-08 to 2026-12-24): builds test data and runs replays.

NOT what the displays run now. MSV4 cards use water left (DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/
WaterLeft.h, DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md). This stays the reference for receiver-snapshot slope.ts
and the receiver's SlopeRule.h, which the days reminder still uses to spot waterings.

    python MSV4/research/common/msv4_slope_rule.py --export-parity cloud/supabase/functions/receiver-snapshot/fixtures
    python MSV4/research/common/msv4_slope_rule.py --show 10      # hour-by-hour verdicts on a sensor's raw cache

THE RULE SINCE 2026-12-23 (maintainer: "once this plant has reached that slow decline in moisture for x amount
of days then water it again"; approved with the backstop change the same day; tests and limits in
MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md):
  - speed(t) = median soil C over the 24 h ending 24 h before t, minus the median over the 24 h ending at t, pF/day.
    In-soil hours only, at least 8 in each window, none from the first SETTLE_H hours of the cycle.
  - ratio = speed / the fastest speed so far in this cycle. Slow: ratio <= LEVEL (default 25 %).
  - WATER NOW once slow has lasted SLOW_H measured hours in a row and water left is <= HOLD_LEFT. An hour with no
    speed neither counts nor breaks the run. The BACKSTOP_H reminder needs the same water left.
  - Everything else below (cycles, water left, depth steps, OVERDUE, the card percent) is unchanged.
The rule before it (reference speed fixed 84 h after the watering, 20 % held 12 h, a 14-day backstop with no
water-left check) never fired on a pot that had dried by then, and fired on wet ones on day 14. It is kept as
SLOPE_84H for the dated replay scripts, which import msv4_slope_rule_84h.py.

HISTORY. The maintainer chose the first version for the DisplayCenter on 2026-12-08: it is signal-size agnostic (no
absolute level, no step size, no learned habit) and repeatable. Decisions that day: the bar shows the
slowdown as a percent, the threshold is 15-20 % ("30 is too much") -> 0.2, a backstop at 14 days, and
OVERDUE 48 h after WATER NOW.

Hour by hour, on the watering model's own record (msv4_watering_model.run(): air / hot / gap context,
watering detection, splices, and the spliced soil capacitance):
  - A cycle starts at every rise the model takes as a watering (confirmed or not: plant-safe, late) and
    at every new segment (a long absence: LEARNING until the next watering there).
  - rate(t) = (median soil C over the 24 h ending 48 h before t - median over the 24 h ending at t) / 2,
    per day, from in-soil hours only (at least 8 in each window).
  - The reference r0 is the first positive rate from 84 h after the watering (12 h settle + 72 h windows).
  - WATER NOW once rate / r0 <= LEVEL has held for HOLD_H consecutive hours, or BACKSTOP_H after the
    watering, whichever is first. OVERDUE from OVERDUE_AFTER_H after that.
  - Display percent while drying: the median ratio of the last 24 h mapped so ratio 1 -> 100 % and
    LEVEL -> 0 %, clamped to 0..100 and never rising within a cycle. 100 % until the reference exists.

2026-12-15 (maintainer approved; record MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md): the C rate stays the
trigger, and a second, slower signal checks it.
  - LEVEL is per plant (the card's moisture.waterLine percent, default 20).
  - Water left, from temperature-corrected R/C: y = ln(Rsoil / soil C) + TEMP_K * (tip - 20). The wet floor is
    the median of the last three settled watering references; water left = 100 * (1 - (6 h median of y -
    floor) / SPAN). SPAN is the rise the healthy Begonia showed between its floor and its waterings.
  - Sudden steps are classified with R*C (soil property: geometry cancels): a step starts when y moves
    >= ONSET in one hour and is judged from the hour before to the hour after. Wetter soil (y and R*C fall)
    is kept; a depth change (R*C steady) and a disturbed contact (R*C jumps toward dry) are spliced out.
    The onset hour, and the hour after a classified step, are left out of the curve.
  - WATER NOW from the slope rule also needs water left <= HOLD_LEFT (the latest value in the segment); with
    no water left (no resistance or tip temperature) the slope rule alone decides. The backstop is unchanged.
  - The card percent while "ok" is water left clamped to 1..100 (0 % only ever means WATER NOW); with no
    water left it is the slope percent above.

2026-12-15 (maintainer approved; outside review, MSV4_POT_MEMORY_PLAN_2026-12-14.md "Outside review"): a rise the
model takes as a watering that the water-left classifier labels a wetward DEPTH step (R*C steady, the blade pushed
deeper) within one hour does not restart the clock. Soil C from that hour on is divided by the step's gain (raw
soil C after / before) and anchored at the last value before it, so the rate carries on. keep_clock_through_depth().
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msv4_watering_model as wm  # noqa: E402

SLOPE = {
    "LEVEL": 0.25,          # slow: drying at or below this share of the cycle's fastest speed
    "SLOW_H": 72,           # ... for this many measured hours in a row
    "SETTLE_H": 6,          # the speed reads nothing from the first hours after a watering
    "WINDOW_H": 24,         # speed: the fall between the medians of two neighbouring windows this long
    "BACKSTOP_H": 14 * 24,
    "OVERDUE_AFTER_H": 48,
    "DISPLAY_MEDIAN_H": 24,
    "MIN_PER_WINDOW": 8,
    "HOLD_LEFT": 25.0,
}

# The rule until 2026-12-23, for msv4_slope_rule_84h.py only. slope_hourly() takes it by its REF_AT_H.
SLOPE_84H = {
    "LEVEL": 0.2,
    "REF_AT_H": 12 + 72,
    "HOLD_H": 12,
    "BACKSTOP_H": 14 * 24,
    "OVERDUE_AFTER_H": 48,
    "DISPLAY_MEDIAN_H": 24,
    "MIN_PER_WINDOW": 8,
    "HOLD_LEFT": 25.0,
}

# Water left from R/C (2026-12-15). Every constant is fit on the Begonia/Alocasia season and the 12-07..12-13
# disturbances of sensor 14 (MSV4_POT_MEMORY_PLAN_2026-12-14.md, "The fixed history-tab curve").
WATER_LEFT = {
    # ln R/C per degree C at the tip. 2026-12-16: 3.3 %/C against the Alocasia's weighings (32 intervals;
    # Begonia 8 intervals, 5.4 +/- 2.1). The 12-15 value 0.012 was a within-day fit, pulled low by noon drying.
    "TEMP_K": 0.033,
    "SPAN": 4.25,           # ln R/C from the wet floor to the Begonia's waterings (median)
    "ONSET": 0.10,          # y moved this much in one hour (drying is under 0.03/h)
    "STEP": 0.30,           # a watering or a geometry step moves y at least this much over two hours
    "RC_STEADY": 0.04,      # R*C moved less than this: depth changed
    # 2026-12-23: a fall this large is water whatever R*C did. 12 of 27 replayed waterings of the dried-out Hoya
    # (falls 3.9-4.7) had a steady R*C and were taken for a push; pushes on record fall 1.0, settling 2.5.
    "DEPTH_MAX": 3.0,
    # 2026-12-24: a wetter step falling this much is a watering even when run()'s step test never saw it (it needs three
    # clock hours, and looks away for 6 h after a shift: a warming room read as one and hid a watering 5 h later). The
    # 11 waterings on record fall 1.73-5.12, the largest push 1.0. Not in a pot's first WATER_AFTER_H hours, when
    # the soil still settles round the blade (up to 2.5).
    "WATER_FALL": 1.5,
    "WATER_AFTER_H": 24,
    "BOOKED_NEAR_H": 3,     # ... unless the step test booked (or judged a push) within this many hours of it
    "RC_GAP": 0.06,         # R*C jumped this much toward dry: contact disturbed
    "GAP_DY": 0.05,
    "REFRACTORY_H": 6,      # at most one step per 6 h
    "FLOOR_N": 24,          # finish collecting within a day of watering
    "FLOOR_MIN": 12,
    "SHOW_H": 6,            # the curve is the median of the last 6 h
    "SETTLE_H": 6,          # the floor ignores the first 6 h after a watering (free water draining; 2026-12-15)
}

DEFAULT_WATER_LINE_PERCENT = 25.0


def level_of(water_line_percent) -> float:
    """The card's moisture.waterLine (percent) as the rule's LEVEL; default 25, clamped to 5..60."""
    try:
        v = float(water_line_percent)
    except (TypeError, ValueError):
        v = DEFAULT_WATER_LINE_PERCENT
    if v != v:
        v = DEFAULT_WATER_LINE_PERCENT
    return max(5.0, min(60.0, v)) / 100.0


def water_left_hourly(m: dict, W: dict = WATER_LEFT) -> dict:
    """Causal, hour by hour: left (None on hours left out), shown (the latest left in the segment), events
    [(onset hour, kind, dy)], y (temperature-corrected ln R/C)."""
    import math
    hours, ctx = m["hours"], m["ctx"]
    n = len(hours)
    y = [None] * n
    lrc = [None] * n
    in_soil = False
    for i, h in enumerate(hours):
        if ctx[i] != "hot":
            in_soil = ctx[i] == "soil"
        r, c, t = h.get("rsoil"), h.get("cs"), h.get("tip")
        if in_soil and r is not None and r > 0 and c is not None and c > 0 and t is not None:
            y[i] = math.log(r / c) + W["TEMP_K"] * (t - 20)
            if ctx[i] == "soil":
                lrc[i] = math.log(r * c)

    def supports_step(a, b, dy):
        return dy * (hours[b]["rsoil"] / hours[b]["cs"] - hours[a]["rsoil"] / hours[a]["cs"]) > 0

    starts = {seg.start for seg in m["segments"]}
    left = [None] * n
    shown = [None] * n
    floors = [None] * n     # the floor each left was measured against (History rebasing, offline)
    events = []
    seg0, shift, floor, last, pending = None, 0.0, None, -99, None
    wet = -99               # the last wetter step (a watering): the floor skips the draining hours after it
    vals, zs = [], [None] * n
    references = []
    latest = None
    fresh = W.get("FRESH_AFTER_WATERING", True)     # False: the curve before 2026-12-23
    for i in range(n):
        if i in starts:
            seg0, shift, floor, last, pending, vals, latest, wet = i, 0.0, None, -99, None, [], None, -99
            references = []
        if seg0 is None:
            continue
        skip = False
        if pending is not None and pending == i - 1:
            k = pending
            pending = None
            if None not in (y[k - 1], y[i], lrc[k - 1], lrc[i]) and supports_step(k - 1, i, y[i] - y[k - 1]):
                dy, drc = y[i] - y[k - 1], lrc[i] - lrc[k - 1]
                kind = None
                if dy <= -W["STEP"] and (drc <= -W["RC_STEADY"] or dy <= -W.get("DEPTH_MAX", math.inf)):
                    kind = "wetter"
                elif abs(dy) >= W["STEP"] and abs(drc) < W["RC_STEADY"]:
                    kind = "depth"
                elif drc >= W["RC_GAP"] and dy >= W["GAP_DY"]:
                    kind = "contact"
                if kind is not None:
                    events.append((k, kind, dy))
                    last = k
                    skip = True
                    if kind != "wetter":
                        shift += dy
                    else:
                        wet = k
                        vals = []
                        if fresh and floor is not None:
                            # 2026-12-23: the card showed the last dry value (1 %) for ~2 h after a watering, then a
                            # median still half dry. This hour's own soil stands until the next one joins the curve.
                            latest = 100 * (1 - (y[i] - shift - floor) / W["SPAN"])
        pending = None
        if (not skip and i - 1 >= seg0 and i - last >= W["REFRACTORY_H"] and y[i] is not None
                and y[i - 1] is not None and lrc[i - 1] is not None and lrc[i] is not None
                and abs(y[i] - y[i - 1]) >= W["ONSET"] and supports_step(i - 1, i, y[i] - y[i - 1])):
            pending = i
            skip = True
        if y[i] is not None and not skip:
            z = y[i] - shift
            zs[i] = z
            # Same one-vote-per-watering rule as WetReference in SlopeRule.h.
            needed = W["FLOOR_MIN"] if wet < 0 else W["SHOW_H"]
            eligible = wet < 0 or W["SETTLE_H"] <= i - wet < W["FLOOR_N"]
            if ctx[i] == "soil" and eligible and len(vals) < needed:
                vals.append(z)
                if len(vals) == needed:
                    if wet < 0:
                        floor = median(vals)
                    else:
                        references = (references + [median(vals)])[-3:]
                        floor = median(references)
            w = [zs[j] for j in range(max(seg0, i - W["SHOW_H"] + 1, wet if fresh else seg0), i + 1)
                 if zs[j] is not None]
            if floor is not None and w:
                left[i] = 100 * (1 - (median(w) - floor) / W["SPAN"])
                floors[i] = floor
                latest = left[i]
        shown[i] = latest
    return {"left": left, "shown": shown, "events": events, "y": y, "floors": floors}


def keep_clock_through_depth(m: dict, events: list) -> tuple[list, set]:
    """(soil C for the rate, the waterings that restart the clock). A watering within one hour of a wetward depth
    step (water_left_hourly events) is dropped; from that hour on soil C is divided by the step's gain (raw hourly
    soil C one hour after / one hour before) and anchored at the last value before it. With no such step both
    come back unchanged (x / 1.0 + 0.0 is x). A wetter step of WATER_FALL or more that run() missed is added to the
    waterings (2026-12-24). slope.ts slopeStatus also shows such a step in the hour it happens (its `fresh`)."""
    cs, hours, segs = m["cs"], m["hours"], m["segments"]
    n = len(cs)
    depths = {k for k, kind, dy in events if kind == "depth" and dy < 0}
    out = list(cs)
    kept = set()
    for idx, seg in enumerate(segs):
        end = segs[idx + 1].start if idx + 1 < len(segs) else n
        fixes = set()
        for w in seg.waterings:
            match = next((k for k in (w.i, w.i - 1, w.i + 1) if k in depths and k > seg.start and k + 1 < n
                          and cs[k - 1] is not None and cs[k] is not None and cs[k + 1] is not None), None)
            if match is None:
                kept.add(w.i)
            else:
                fixes.add(match)
        W = WATER_LEFT
        kept |= {k for k, kind, dy in events
                 if kind == "wetter" and dy <= -W["WATER_FALL"] and seg.start + W["WATER_AFTER_H"] < k < end
                 and all(abs(w.i - k) > W["BOOKED_NEAR_H"] for w in seg.waterings)}
        if not fixes:
            continue
        gain, offset = 1.0, 0.0
        for i in range(seg.start, end):
            if i in fixes:
                gain *= hours[i + 1]["cs"] / hours[i - 1]["cs"]
                offset = out[i - 1] - cs[i + 1] / gain
                out[i] = out[i - 1]
            elif cs[i] is not None:
                out[i] = cs[i] / gain + offset
    return out, kept


def slope_hourly(m: dict, S: dict = SLOPE, level: float | None = None, use_left: bool = True,
                 depth_clock: bool = True, *, water_params: dict = WATER_LEFT) -> dict:
    """Per hour: state ("learning" | "ok" | "water now" | "overdue"), display percent (ok only),
    ratio, water left (shown), and the index of the cycle's watering (None while learning).
    level: the plant's LEVEL (level_of(waterLine)); None = S["LEVEL"]. use_left=False is the rule before
    2026-12-15 (no water-left gate, slope percent on the card); depth_clock=False is water-left-v1 (a depth
    step restarts the clock)."""
    L = S["LEVEL"] if level is None else level
    wlh = water_left_hourly(m, water_params) if use_left else None
    wl = wlh["shown"] if use_left else [None] * len(m["cs"])
    cs, ctx = m["cs"], m["ctx"]
    n = len(cs)
    waterings = {w.i for seg in m["segments"] for w in seg.waterings}
    if use_left and depth_clock:
        cs, waterings = keep_clock_through_depth(m, wlh["events"])
    seg_starts = {seg.start for seg in m["segments"]}
    bounds = sorted(waterings | seg_starts)

    before_12_23 = "REF_AT_H" in S          # SLOPE_84H, and its offline window experiments
    width = S.get("WINDOW_H", 24)
    lag = S.get("LAG_H", 48) if before_12_23 else width

    def win(end, start=0):
        v = [cs[j] for j in range(max(start, end - width), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= S["MIN_PER_WINDOW"] else None

    def rate(i, start=0):
        a, b = win(i, start), win(i - lag, start)
        return None if a is None or b is None else (b - a) / (lag / 24)

    def dry(i):
        return wl[i] is None or wl[i] <= S.get("HOLD_LEFT", SLOPE["HOLD_LEFT"])

    state = ["learning"] * n
    percent = [None] * n
    ratio = [None] * n
    cycle = [None] * n
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        # A new segment with no watering yet reads LEARNING, but it is never silent for good: the rule runs
        # from the insertion and may end in WATER NOW (maintainer 2026-12-14), by BACKSTOP_H if the soil is dry.
        unwatered = i0 not in waterings
        r0 = None                   # the reference speed: the fastest so far (SLOPE_84H: fixed at REF_AT_H)
        run = 0
        fired = None
        shown = 100.0
        for i in range(i0, i1):
            if not unwatered:
                cycle[i] = i0
            if fired is None and not before_12_23:
                r = rate(i, i0 + S["SETTLE_H"])
                if r is not None and r > 0 and (r0 is None or r > r0):
                    r0 = r
                if r is not None and r0 is not None:
                    ratio[i] = r / r0
                    run = run + 1 if ratio[i] <= L else 0
                    if run >= S["SLOW_H"] and dry(i):
                        fired = i
            elif fired is None and i - i0 >= S["REF_AT_H"]:
                r = rate(i)
                if r0 is None and r is not None and r > 0:
                    r0 = r
                if r0 is not None and r is not None:
                    ratio[i] = r / r0
                run = run + 1 if (ratio[i] is not None and ratio[i] <= L) else 0
                if run >= S["HOLD_H"] and dry(i):
                    fired = i
            if fired is None and i - i0 >= S["BACKSTOP_H"] and (before_12_23 or dry(i)):
                fired = i
            if fired is not None:
                state[i] = "overdue" if i - fired >= S["OVERDUE_AFTER_H"] else "water now"
                continue
            if unwatered:
                continue
            state[i] = "ok"
            recent = [ratio[j] for j in range(max(i0, i - S["DISPLAY_MEDIAN_H"] + 1), i + 1) if ratio[j] is not None]
            if recent:
                p = (median(recent) - L) / (1 - L) * 100
                shown = min(shown, max(0.0, min(100.0, p)))
            percent[i] = shown if wl[i] is None else max(1.0, min(100.0, wl[i]))
    return {"state": state, "percent": percent, "ratio": ratio, "cycle": cycle, "left": wl}


def export_parity(out_dir: Path) -> None:
    """slope-<name>.json for every water-balance-<name>.json fixture: the same rows through run() and
    slope_hourly(). slope.test.ts reads the rows from the water-balance fixture and compares."""
    for src in sorted(out_dir.glob("water-balance-*.json")):
        fx = json.loads(src.read_text(encoding="utf-8"))
        rows = fx["rows"]
        air = fx["autoCdAir"] if fx["cdAir"] is None else fx["cdAir"]
        m = wm.run(wm._hours_from_rows(rows, air))
        out = slope_hourly(m)
        line35 = slope_hourly(m, level=level_of(35))
        wl = water_left_hourly(m)
        r9 = lambda v: None if v is None else round(v, 9)
        fixture = {"name": fx["name"], "rowsFrom": src.name, "slope": SLOPE, "waterLeft": WATER_LEFT,
                   "state": out["state"], "percent": [r9(p) for p in out["percent"]],
                   "ratio": [r9(r) for r in out["ratio"]], "left": [r9(v) for v in wl["left"]], "floors": [r9(v) for v in wl["floors"]],
                   "events": [[i, k, r9(d)] for i, k, d in wl["events"]],
                   "stateLine35": line35["state"], "percentLine35": [r9(p) for p in line35["percent"]]}
        path = out_dir / src.name.replace("water-balance-", "slope-")
        path.write_text(json.dumps(fixture, separators=(",", ":")), encoding="utf-8")
        fires = sum(1 for a, b in zip(out["state"], out["state"][1:]) if a == "ok" and b == "water now")
        print(f"  {path.name}: {len(out['state'])} hours, {fires} water-now transition(s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--export-parity", type=Path)
    ap.add_argument("--show", type=int, help="sensor id: print state changes on its raw cache")
    args = ap.parse_args()
    if args.export_parity:
        export_parity(args.export_parity)
    if args.show:
        hours = wm.load_hours(args.show, end=wm.SOIL_END.get(args.show))
        m = wm.run(hours)
        out = slope_hourly(m)
        prev = None
        for i, st in enumerate(out["state"]):
            if st != prev:
                p = out["percent"][i]
                print(f"{wm.local(hours[i]['t']):%m-%d %H:%M}  {st}" + (f"  {p:.0f} %" if p is not None else ""))
                prev = st


if __name__ == "__main__":
    main()
