"""Pot memory, step 1: does a remembered early drying speed bring back the alert lost after charging? (2026-12-14)

    python MSV4/research/watering/msv4_pot_memory_test.py           # about 2-3 min
    python MSV4/research/watering/msv4_pot_memory_test.py --quick   # 24 h steps

Plan: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md. OFFLINE ONLY; the live rule (slope.ts, SlopeRule.h) is unchanged.

Since cloud v47 any hour in air ends the cycle, and the probe comes back LEARNING with the slope rule running from
the insertion against a reference it measures itself 84 h later. Back in a nearly dry pot that reference is
already slow, so the 5x slowdown never comes. The memory changes ONE thing: in a cycle that starts at an
insertion (no watering), the reference is the remembered early drying speed instead of the one measured there.
Everything else (84 h start, 12 h hold, 0.2, the backstop) is the live rule's.

Memory variants (each a reference speed in pF/day, or none = the live rule):
  carry    this cycle's own reference, if it existed before the pull (a charge in the same cycle)
  past     median reference of this pot's earlier watered cycles (causal; needs >= 1)
  other    median reference of this pot's other watered cycles, earlier AND later: what a memory holds once it
           has seen several cycles (the record has 4-5 per pot, too few to wait for 3 agreeing ones causally)
For a move, the memory is the OLD pot's (median of all its cycles): the hardest case in the plan.
Guards against a move, on "other" (none passed, December 14):
  +gate      memory only if the level 3-9 h after the return is x0.6-1.6 of the level before the pull
  +check     the alert also needs the soil at or under 50 % of the remembered wettest level
  +slow0.8/0.6  the alert also needs the rate at or under 0.8 / 0.6 of the pot's own speed measured after the return
  +curve     (the one that works) the pot's curve of drying speed (% of the level per day) against soil R*C, learned
             from its other cycles; 72-84 h after the return the measured speed must be within SAME_BAND of the
             curve's at the measured R*C, or the memory is not used. R*C (Rsoil x soil C) cancels the electrode
             geometry: three probes at 7/5/3 cm in one pot read 0.080-0.084 us with soil C 2.3x apart (measured).

Scenarios, all SIMULATED on the real sensor 10 (Alocasia) and 11 (Begonia) records:
  charge   the probe out for 3, 12 or 30 h (air hours written in; the pot keeps drying), back at gain x0.75, 1 or
           1.3, from 12 h after the watering to the hour the live rule alerted, in steps of 12 h, in every cycle
           where the live rule alerted. Scored: an alert before the next watering, and how late (from the later of
           the undisturbed alert and the return).
           Also every other cycle (the live rule never alerted before the user watered): alerts more than 24 h
           before that watering are counted as EARLY (not proven false: the soil may have been dry).
  move     A's record to the hour of the pull, 3/12/30 h in air, then B's record from 24 h, 96 h after one of its
           waterings or 12 h before its next one. FALSE = WATER NOW for 6 h or more more than 24 h before B's own
           alert (or before B's next watering, if B never alerted in that cycle).
Record: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md, "First offline result".
"""
import argparse
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

S = sr.SLOPE
ALERT = ("water now", "overdue")


def slope_mem(m, mem_r0=None, wettest=None, slowing=None):
    """sr.slope_hourly with one change: a cycle that starts without a watering uses mem_r0 (pF/day) as its
    reference when given. With wettest (the remembered wettest level, pF) that cycle also needs the 24 h median
    soil C at or under CHECK_T of it (the sanity check, msv4_rate_level_check_test.py). With slowing, it also
    needs the rate at or under that share of its own reference (first positive rate from 84 h, as live).
    Returns states and {cycle start: (reference, watered)}."""
    cs, ctx = m["cs"], m["ctx"]
    n = len(cs)
    waterings = {w.i for seg in m["segments"] for w in seg.waterings}
    bounds = sorted(waterings | {seg.start for seg in m["segments"]})

    def win(end):
        v = [cs[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= S["MIN_PER_WINDOW"] else None

    def rate(i):
        a, b = win(i), win(i - 48)
        return None if a is None or b is None else (b - a) / 2

    state, refs = ["learning"] * n, {}
    for k, i0 in enumerate(bounds):
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        unwatered = i0 not in waterings
        r0 = mem_r0 if (unwatered and mem_r0) else None
        own = None
        run, fired = 0, None
        for i in range(i0, i1):
            if fired is None and i - i0 >= S["REF_AT_H"]:
                r = rate(i)
                if r0 is None and r is not None and r > 0:
                    r0 = r
                ratio = r / r0 if (r0 is not None and r is not None) else None
                ok = ratio is not None and ratio <= S["LEVEL"]
                if own is None and r is not None and r > 0:
                    own = r
                if ok and unwatered and mem_r0 and slowing:
                    ok = own is not None and r is not None and r / own <= slowing
                if ok and unwatered and mem_r0 and wettest:
                    lv = win(i + 1)
                    ok = lv is not None and lv <= CHECK_T * wettest
                run = run + 1 if ok else 0
                if run >= S["HOLD_H"]:
                    fired = i
            if fired is None and i - i0 >= S["BACKSTOP_H"]:
                fired = i
            if fired is not None:
                state[i] = "overdue" if i - fired >= S["OVERDUE_AFTER_H"] else "water now"
            elif not unwatered:
                state[i] = "ok"
        refs[i0] = (r0, not unwatered)
    return state, refs


def rc_series(hours, ctx):
    """Soil R*C per hour in microseconds (Rsoil x soil C), in-soil hours only."""
    return [h["cs"] * h["rsoil"] * 1e-6 if (h["cs"] and h["rsoil"] and ctx[i] == "soil") else None
            for i, h in enumerate(hours)]


def speed_at(m, rc, i):
    """(R*C, drying speed in % of the level per day) from the rule's own windows ending at i, or None."""
    cs, ctx = m["cs"], m["ctx"]

    def win(vals, end):
        v = [vals[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and vals[j] is not None]
        return median(v) if len(v) >= S["MIN_PER_WINDOW"] else None
    a, b, r = win(cs, i), win(cs, i - 48), win(rc, i)
    if a is None or b is None or r is None or a <= 0:
        return None
    return r, (b - a) / 2 / a * 100


def expected_speed(curve, rc):
    """Median speed of the CURVE_N samples nearest in R*C, if the nearest is within CURVE_REACH."""
    near = sorted(curve, key=lambda x: abs(x[0] - rc))[:CURVE_N]
    if len(near) < CURVE_N or abs(near[0][0] - rc) > CURVE_REACH:
        return None
    return median(x[1] for x in near)


def same_pot(m, rc, back, curve):
    """Measured speed over the remembered curve's at the same R*C, from back+72 to back+84 h (median), or None."""
    v = []
    for i in range(back + 72, min(len(m["cs"]), back + S["REF_AT_H"] + 1)):
        got = speed_at(m, rc, i)
        if got is None:
            continue
        exp = expected_speed(curve, got[0])
        if exp and exp > 0:
            v.append(got[1] / exp)
    return median(v) if len(v) >= 4 else None


def first_alert(state, a, b):
    """First hour in [a, b) that starts 6 h or more of WATER NOW / OVERDUE."""
    run = 0
    for i in range(a, min(b, len(state))):
        run = run + 1 if state[i] in ALERT else 0
        if run >= 6:
            return i - 5
    return None


def air_hour(like, t):
    return {**like, "t": t, "n": max(1, like["n"] or 1), "open": 1.0, "y": None, "cs": None, "coupled": None,
            "rsoil": None, "cm": 2.6}


def charged(hours, a, g, gain):
    out = [dict(h) for h in hours]
    for j in range(a, min(a + g, len(out))):
        out[j] = air_hour(out[j], out[j]["t"])
    for h in out[a + g:]:
        if h["cs"] is not None:
            h["cs"] *= gain
        if h["rsoil"]:
            h["rsoil"] /= gain       # geometry: C x g, R / g, so R*C is unchanged (Dugtrio pot, 2026-12-14)
        if h["y"]:
            h["y"] *= gain
    return out


def moved(A, a, g, B, b, length):
    out = [dict(h) for h in A[:a]]
    t = out[-1]["t"]
    for k in range(g):
        t += timedelta(hours=1)
        out.append(air_hour(A[a - 1], t))
    for h in B[b:b + length]:
        t += timedelta(hours=1)
        out.append({**h, "t": t})
    return out


class Pot:
    def __init__(self, sensor, name):
        self.s, self.name = sensor, name
        self.hours = wm.load_hours(sensor, end=wm.SOIL_END[sensor])
        self.m = wm.run(self.hours)
        live = sr.slope_hourly(self.m, use_left=False)["state"]   # the rule as of 2026-12-14 (no water-left check)
        self.state, refs = slope_mem(self.m)
        assert self.state == live, "slope_mem without memory must equal the live reference rule"
        self.w = sorted(x.i for g in self.m["segments"] for x in g.waterings)
        self.cycles = list(zip(self.w, self.w[1:] + [len(self.hours)]))
        self.r0 = {w: refs[w][0] for w in self.w if refs.get(w, (None,))[0]}
        self.alert = {w: first_alert(self.state, w, e) for w, e in self.cycles}
        # the hour each cycle's own reference existed (first positive rate from 84 h)
        rc = rc_series(self.hours, self.m["ctx"])
        self.samples = []     # (watering, R*C, speed)
        for w, e in self.cycles:
            for i in range(w + 60, e, 3):
                got = speed_at(self.m, rc, i)
                if got:
                    self.samples.append((w, *got))
        self.r0_at = {}
        for w, e in self.cycles:
            self.r0_at[w] = self._ref_hour(w, e)

    def _ref_hour(self, w, e):
        cs, ctx = self.m["cs"], self.m["ctx"]

        def win(end):
            v = [cs[j] for j in range(max(0, end - 24), end) if ctx[j] == "soil" and cs[j] is not None]
            return median(v) if len(v) >= S["MIN_PER_WINDOW"] else None
        for i in range(w + S["REF_AT_H"], e):
            a, b = win(i), win(i - 48)
            if a is not None and b is not None and (b - a) / 2 > 0:
                return i
        return None

    def curve(self, exclude=None):
        return [(r, v) for w, r, v in self.samples if w != exclude]

    def wettest(self, before=None):
        """Highest 12-24 h level after a watering (median raw soil C), of waterings before `before`."""
        v = []
        for x in self.w:
            if before is not None and x + 24 > before:
                continue
            c = [self.hours[j]["cs"] for j in range(x + 12, x + 24) if self.hours[j]["cs"] is not None]
            if len(c) >= 4:
                v.append(median(c))
        return max(v) if v else None

    def memory(self, kind, w, a):
        if kind == "carry":
            at = self.r0_at.get(w)
            return self.r0.get(w) if at is not None and at < a else None
        if kind == "past":
            v = [self.r0[x] for x in self.w if x < w and x in self.r0]
            return median(v) if v else None
        if kind == "other":
            v = [self.r0[x] for x in self.w if x != w and x in self.r0]
            return median(v) if v else None
        if kind == "all":
            return median(self.r0.values())
        return None


KINDS = ("live", "carry", "past", "other", "other+gate", "other+check", "other+slow0.8", "other+slow0.6", "other+curve")
CHECK_T = 0.5
CURVE_N, CURVE_REACH = 15, 0.015     # nearest samples, and how far (us) the nearest may be
SAME_BAND = (0.7, 1 / 0.7)          # measured / remembered speed at the same R*C: same pot (swept 0.5-0.75, 12-14)
GATE = (0.6, 1.6)       # memory only if the level on return is this share of the level before the pull


def continuity(rec, a, back):
    """Median raw soil C 3-9 h after the return over the median of the last 6 h before the pull."""
    before = [rec[j]["cs"] for j in range(max(0, a - 6), a) if rec[j]["cs"] is not None]
    after = [rec[j]["cs"] for j in range(back + 3, min(len(rec), back + 9)) if rec[j]["cs"] is not None]
    if len(before) < 3 or len(after) < 3 or median(before) <= 0:
        return None
    return median(after) / median(before)


def gated(mem, ratio):
    return mem if (mem and ratio is not None and GATE[0] <= ratio <= GATE[1]) else None


def charge_test(pot, step, gs, gains):
    hit = {k: 0 for k in KINDS}
    hit_ok = {k: 0 for k in KINDS}
    late = {k: [] for k in KINDS}
    early = {k: 0 for k in KINDS}
    n_need, n_ok, n_other, ratios, idents = 0, 0, 0, {}, []
    for w, e in pot.cycles:
        H = pot.alert[w]
        stop = H if H is not None else e - 24
        for t in range(12, stop - w, step):
            a = w + t
            for g in gs:
                if a + g >= e - 12:
                    continue
                for gain in gains:
                    rec = charged(pot.hours[:e], a, g, gain)
                    m = wm.run(rec)
                    back = a + g
                    cont = continuity(rec, a, back)
                    ratios.setdefault(gain, []).append(cont)
                    room = e - back >= S["REF_AT_H"] + S["HOLD_H"]     # time for any alert before the watering
                    if H is not None:
                        n_need += 1
                        n_ok += room
                    else:
                        n_other += 1
                    for k in KINDS:
                        if k == "live":
                            mem = None
                        elif k == "other+gate":
                            mem = gated(pot.memory("other", w, a), cont)
                        elif k in ("other+check", "other+slow0.8", "other+slow0.6"):
                            mem = pot.memory("other", w, a)
                        elif k == "other+curve":
                            ident = same_pot(m, rc_series(rec, m["ctx"]), back, pot.curve(exclude=w))
                            idents.append(ident)
                            ok = ident is not None and SAME_BAND[0] <= ident <= SAME_BAND[1]
                            mem = pot.memory("other", w, a) if ok else None
                        else:
                            mem = pot.memory(k, w, a)
                        slow = float(k[-3:]) if "slow" in k else None
                        state, _ = slope_mem(m, mem, pot.wettest(a) if k == "other+check" else None, slow)
                        got = first_alert(state, back, e)
                        if H is not None:
                            if got is not None:
                                hit[k] += 1
                                hit_ok[k] += room
                                late[k].append(got - max(H, back))
                        elif got is not None and e - got > 24:
                            early[k] += 1
    return n_need, n_ok, hit, hit_ok, late, n_other, early, ratios, idents


def move_test(A, B, gs, b_points):
    keys = ("live", "memory", "memory+gate", "memory+check", "memory+slow0.8", "memory+slow0.6", "memory+curve")
    idents = []
    false, total, alerts, ratios = {k: 0 for k in keys}, 0, {k: 0 for k in keys}, []
    mem = A.memory("all", None, None)
    a = A.w[-2] + 48          # A on day 2 of a cycle (its cycle was going fine)
    for w, e in B.cycles:
        for label, b in (("24 h", w + 24), ("96 h", w + 96), ("dry", e - 12)):
            if label not in b_points or b <= w or b >= e - 6:
                continue
            length = e - b + 30          # to just past B's next watering
            limit = B.alert[w] if B.alert[w] is not None else e
            for g in gs:
                rec = moved(A.hours, a, g, B.hours, b, length)
                m = wm.run(rec)
                total += 1
                back = a + g
                cont = continuity(rec, a, back)
                ratios.append(cont)
                ident = same_pot(m, rc_series(rec, m["ctx"]), back, A.curve())
                idents.append(ident)
                curve_mem = mem if (ident is not None and SAME_BAND[0] <= ident <= SAME_BAND[1]) else None
                for k, r, wet in (("live", None, None), ("memory", mem, None), ("memory+gate", gated(mem, cont), None),
                                  ("memory+curve", curve_mem, None),
                                  ("memory+check", mem, A.wettest()), ("memory+slow0.8", mem, None),
                                  ("memory+slow0.6", mem, None)):
                    state, _ = slope_mem(m, r, wet, float(k[-3:]) if "slow" in k else None)
                    got = first_alert(state, back, back + (e - b))
                    if got is not None:
                        alerts[k] += 1
                        if (limit - b) - (got - back) > 24:
                            false[k] += 1
    return total, alerts, false, mem, ratios, idents


def spread(v):
    v = sorted(x for x in v if x is not None)
    if not v:
        return "none"
    q = lambda f: v[min(len(v) - 1, int(f * len(v)))]
    return f"min {v[0]:.2f}, 10 % {q(0.1):.2f}, median {q(0.5):.2f}, 90 % {q(0.9):.2f}, max {v[-1]:.2f} ({len(v)})"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--band", type=float, default=None, help="same-pot band low edge (high = 1/low)")
    args = ap.parse_args()
    if args.band:
        global SAME_BAND
        SAME_BAND = (args.band, 1 / args.band)
    step = 24 if args.quick else 12
    gs, gains = (3, 12, 30), (0.75, 1.0, 1.3)
    pots = {11: Pot(11, "Begonia"), 10: Pot(10, "Alocasia")}
    for p in pots.values():
        print(f"\n{p.name} (sensor {p.s}): references, pF/day, by watering (* = the live rule alerted, hours after)")
        print("  " + "; ".join(f"{wm.local(p.hours[w]['t']):%m-%d} {p.r0.get(w, float('nan')):.2f}"
                               + (f" *{p.alert[w] - w} h" if p.alert[w] is not None else "") for w in p.w))
        n_need, n_ok, hit, hit_ok, late, n_other, early, ratios, idents = charge_test(p, step, gs, gains)
        print(f"  charge, cycles that needed water: {n_need} cases, {n_ok} back at least "
              f"{S['REF_AT_H'] + S['HOLD_H']} h before the next watering (the rule's own minimum)")
        for k in KINDS:
            lt = sorted(late[k])
            s = f"median {lt[len(lt) // 2]:+d} h, worst {lt[-1]:+d} h, earliest {lt[0]:+d} h" if lt else ""
            print(f"    {k:13s} alert before the next watering in {hit[k]} of {n_need} ({hit_ok[k]} of {n_ok})  {s}")
        print(f"  charge, cycles the user watered before any alert: {n_other} cases, alerts > 24 h before that watering: "
              + ", ".join(f"{k} {early[k]}" for k in KINDS))
        for gain, v in ratios.items():
            print(f"  level on return / before, gain x{gain}: {spread(v)}")
        print(f"  same-pot test, measured / remembered speed at the same R*C: {spread(idents)}; "
              f"no answer {sum(1 for x in idents if x is None)}")
    for A, B in ((pots[10], pots[11]), (pots[11], pots[10])):
        total, alerts, false, mem, ratios, idents = move_test(A, B, gs, ("24 h", "96 h", "dry"))
        print(f"\nmove {A.name} -> {B.name}, memory {mem:.2f} pF/day: {total} cases; alerts / FALSE: "
              + ", ".join(f"{k} {alerts[k]} / {false[k]}" for k in alerts))
        print(f"  level on return / before: {spread(ratios)}")
        print(f"  wettest levels, pF: {A.name} {A.wettest():.1f}, {B.name} {B.wettest():.1f}")
        print(f"  same-pot test, measured / remembered speed at the same R*C: {spread(idents)}; "
              f"no answer {sum(1 for x in idents if x is None)}")

if __name__ == "__main__":
    main()
