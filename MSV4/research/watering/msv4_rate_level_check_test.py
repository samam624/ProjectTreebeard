"""Rate decides, the moisture value is a sanity check: does the check ever block a real alert? (2026-12-14)

    python MSV4/research/watering/msv4_rate_level_check_test.py            # all scenarios (about 1 min)
    python MSV4/research/watering/msv4_rate_level_check_test.py --quick    # knocks at one time only

Follows msv4_rate_level_stall_test.py (same levels, same simulated slow spells) and tests what that first run left
out, on the real sensor 10 (Alocasia) and 11 (Begonia) records with SIMULATED disturbances written into them:

  knock      a step in soil C (and the stored number) of -25/-10/+10/+25 % of the cycle's level, 43/100/140 h
             after the watering, for good (the model splices it, or takes a rise as a watering)
  reseat     the blade reseated 1 h before a watering: soil C and the number x0.75/0.9/1.1/1.3 from then on
  salt (+)   fertilizer as a constant lift of +10/25/50 % of the cycle's level (12-24 h after the watering)
             from 1 h after the watering on
  salt (x)   fertilizer as a gain x1.25/1.5 from 1 h after a watering on
  first      the pot's record starts 72 h before this watering, so it is the first one the rule ever saw
  stall      drying slowed to 10 or 30 % for 3 days from 60/84/108 h (the first run's spells)

Rules (all: rate / reference <= 0.2 for 12 h; the check is on the same hours, so a held alert waits and comes
once the value is plausible and the rate still agrees):
  rate         the live rule, no check
  pot <= 0.5   24 h median soil C at or under 50 % of the wettest level this pot has shown (the first run's "pot")
  pot <= 0.4
  learn +m     pot <= min(0.5, highest share at this pot's own earlier real alerts + m); 0.5 until it has one
Scored against "rate" on the same disturbed record: an alert the check removed (BLOCKED) or delayed (hours).
In "stall" a block is the point (the soil was wet); everywhere else it is the failure to avoid.
Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Rate decides, value as a sanity check".
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_rate_level_stall_test as st  # noqa: E402
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

FIXED = [("pot <= 0.5", 0.5), ("pot <= 0.4", 0.4)]
MARGINS = (0.15, 0.10)
RULES = ["rate"] + [n for n, _ in FIXED] + [f"learn +{m:.2f}" for m in MARGINS]
TOO_WET = st.TOO_WET
MATCH_H = 3


def evaluate(rec, e, w, thresholds):
    """{rule: (hours after w, share of the pot's wettest) or None} for the cycle starting at w, on rec[:e]."""
    rec = rec[:e]
    m = wm.run(rec)
    starts = sorted(x.i for g in m["segments"] for x in g.waterings)
    near = [x for x in starts if abs(x - w) <= MATCH_H]
    if not near:
        return None
    w = near[0]   # the same watering, seen up to MATCH_H hours off by the disturbed record
    ratio = sr.slope_hourly(m, st.NO_ALERT)["ratio"]
    lv, wettest = [None] * e, [None] * e
    best = 0.0
    for k, s in enumerate(starts):
        s1 = starts[k + 1] if k + 1 < len(starts) else e
        if s + 24 >= e:
            break
        cyc, wet = st.levels(rec, m, s, s1)
        if wet is not None:
            best = max(best, wet)
        for i in range(s, s1):
            lv[i], wettest[i] = cyc.get(i), best
    out = {}
    for rule in RULES:
        t = thresholds.get(rule)
        held, hit = 0, None
        for i in range(w + sr.SLOPE["REF_AT_H"], e):
            ok = ratio[i] is not None and ratio[i] <= sr.SLOPE["LEVEL"] and (
                t is None or (lv[i] is not None and wettest[i] and lv[i] <= t * wettest[i]))
            held = held + 1 if ok else 0
            if held >= sr.SLOPE["HOLD_H"]:
                share = round(lv[i] / wettest[i], 2) if lv[i] is not None and wettest[i] else None
                hit = (i - w, share)
                break
        out[rule] = hit
    return out


def inject_scaled(hours, i0, gain=1.0, lift=0.0):
    out = [dict(h) for h in hours]
    for h in out[i0:]:
        if h["cs"] is not None:
            h["cs"] = h["cs"] * gain + lift
        if h["y"]:
            h["y"] = h["y"] * gain
    return out


def inject_step(hours, i0, dcs, dy):
    out = [dict(h) for h in hours]
    for h in out[i0:]:
        if h["cs"] is not None:
            h["cs"] += dcs
        if h["y"]:
            h["y"] += dy
    return out


class Tally:
    def __init__(self):
        self.n = 0
        self.rows = {r: {"alerts": 0, "blocked": 0, "late": [], "wet": 0} for r in RULES}

    def add(self, got):
        if got is None:
            return
        self.n += 1
        base = got["rate"]
        for r in RULES:
            row = self.rows[r]
            if got[r] is not None:
                row["alerts"] += 1
                row["wet"] += got[r][1] is not None and got[r][1] > TOO_WET
            if base is not None and r != "rate":
                if got[r] is None:
                    row["blocked"] += 1
                elif got[r][0] > base[0]:
                    row["late"].append(got[r][0] - base[0])

    def line(self, label):
        cells = []
        for r in RULES:
            row = self.rows[r]
            s = f"{r}: {row['alerts']} alerts, {row['wet']} above {TOO_WET:.0%}"
            if r != "rate":
                late = row["late"]
                s += f", {row['blocked']} blocked, {len(late)} late" + (f" (max {max(late)} h)" if late else "")
            cells.append(s)
        return f"  {label} [{self.n} records]\n    " + "\n    ".join(cells)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true")
    args = ap.parse_args()
    knock_at = (100,) if args.quick else (43, 100, 140)
    for s, pot in ((11, "Begonia"), (10, "Alocasia")):
        hours = wm.load_hours(s, end=wm.SOIL_END[s])
        m = wm.run(hours)
        starts = [x.i for g in m["segments"] for x in g.waterings]
        cycles = list(zip(starts, starts[1:] + [len(hours)]))

        # Real alerts first, cycle by cycle, so the learning check only knows earlier ones.
        thresholds, history = [], []
        print(f"\n{pot} (sensor {s}), as recorded: hours after the watering, share of the pot's wettest level")
        for w, e in cycles:
            th = {n: t for n, t in FIXED}
            for mg in MARGINS:
                th[f"learn +{mg:.2f}"] = min(0.5, max(history) + mg) if history else 0.5
            thresholds.append(th)
            got = evaluate(hours, e, w, th)
            print(f"  {wm.local(hours[w]['t']):%m-%d}: " + "; ".join(f"{r} {got[r]}" for r in RULES)
                  + "   (learn thresholds " + ", ".join(f"{th[f'learn +{mg:.2f}']:.2f}" for mg in MARGINS) + ")")
            if got["rate"] is not None and got["rate"][1] is not None:
                history.append(got["rate"][1])

        # Same-cycle level each real alert sits at, and the smallest first watering that still lets it through.
        print("  real alerts: share of the pot's wettest -> a first watering must reach at least share / T of it")
        for (w, e), th in zip(cycles, thresholds):
            got = evaluate(hours, e, w, th)
            if got["rate"] is not None:
                sh = got["rate"][1]
                print(f"    {wm.local(hours[w]['t']):%m-%d}: {sh:.2f}; at T 0.5 -> {sh / 0.5:.0%}, at T 0.4 -> {sh / 0.4:.0%}"
                      + "; tolerated salt lift (share of wettest) at T 0.5: "
                      + f"{max(0.0, (0.5 - sh) / 0.5):.2f}, at T 0.4: {max(0.0, (0.4 - sh) / 0.6):.2f}")

        scen = {}
        for (w, e), th in zip(cycles, thresholds):
            y_wet = st.med([h["y"] for h in hours[w + 12:w + 24]])
            _, c_wet = st.levels(hours, m, w, e)
            for at in knock_at:
                if w + at + 12 >= e:
                    continue
                for frac in (-0.25, -0.10, 0.10, 0.25):
                    rec = inject_step(hours, w + at, frac * c_wet, frac * (y_wet or 0))
                    scen.setdefault(f"knock {frac:+.0%}", Tally()).add(evaluate(rec, e, w, th))
            for g in (0.75, 0.9, 1.1, 1.3):
                rec = inject_scaled(hours, max(0, w - 1), gain=g)
                scen.setdefault(f"reseat x{g}", Tally()).add(evaluate(rec, e, w, th))
            for a in (0.10, 0.25, 0.50):
                rec = inject_scaled(hours, w + 1, lift=a * c_wet)
                scen.setdefault(f"salt +{a:.0%}", Tally()).add(evaluate(rec, e, w, th))
            for g in (1.25, 1.5):
                rec = inject_scaled(hours, w + 1, gain=g)
                scen.setdefault(f"salt x{g}", Tally()).add(evaluate(rec, e, w, th))
            for at, speed in st.STALLS:
                if w + at >= e:
                    continue
                rec = st.stalled(hours, w, e, at, speed)
                scen.setdefault("stall", Tally()).add(evaluate(rec, len(rec), w, th))
            if w >= 72:
                first = hours[w - 72:e]
                fth = {n: t for n, t in FIXED}
                fth.update({f"learn +{mg:.2f}": 0.5 for mg in MARGINS})
                got = evaluate(first, len(first), 72, fth)
                scen.setdefault("first watering", Tally()).add(got)
                if got is not None:
                    print(f"  first watering {wm.local(hours[w]['t']):%m-%d}: " + "; ".join(f"{r} {got[r]}" for r in RULES))
        print(f"  scenarios (blocked / late are against 'rate' on the same record):")
        for label, t in scen.items():
            print(t.line(label))


if __name__ == "__main__":
    main()
