"""Does the slope rule mistake a cool or humid spell for dry soil, and does a level condition fix it? (2026-12-14)

    python MSV4/research/watering/msv4_rate_level_stall_test.py

Replays the recorded sensor 10 and 11 cycles as they were, then with drying slowed to 10 % or 30 % of its real
speed for 3 days from 60, 84 or 108 h after the watering (the record is stretched in time: SIMULATED weather, real
readings). Rules, all with the 12 h hold and no backstop:
  rate        the live rule, rate / reference <= 0.2
  cycle <= x  and the 24 h median soil capacitance is at or under x of this cycle's level 12-24 h after its watering
  pot <= x    and it is at or under x of the wettest such level this pot has shown so far
Levels are the measured ones (an offset from a knock before this cycle is not carried in; one inside it is).
Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Rate and level together".
"""
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

NO_ALERT = {**sr.SLOPE, "LEVEL": -9, "BACKSTOP_H": 10**6}   # the ratio all the way through a cycle
RULES = [("rate", None)] + [(kind, x) for kind in ("cycle", "pot") for x in (0.5, 0.4, 0.35, 0.3)]
STALLS = [(at, speed) for at in (60, 84, 108) for speed in (0.1, 0.3)]
STALL_H = 72
TOO_WET = 0.4        # an alert above this share of the pot's wettest level counts as too early


def med(values):
    values = [v for v in values if v is not None]
    return median(values) if len(values) >= 4 else None


def levels(hours, m, w, e):
    """(24 h median soil C per hour from w, level 12-24 h after the watering), on the measured scale."""
    pairs = [(hours[i]["cs"], m["cs"][i]) for i in range(w + 3, min(w + 12, e))
             if hours[i]["cs"] is not None and m["cs"][i] is not None]
    off = median(a - b for a, b in pairs)
    lv = [None if c is None else c + off for c in m["cs"]]
    return {i: med(lv[max(w, i - 23):i + 1]) for i in range(w, e)}, med(lv[w + 12:w + 24])


def alerts(hours, w, e, wettest):
    """{rule: (hours after the watering, share of the pot's wettest level) or None}"""
    m = wm.run(hours)
    if not any(x.i == w for g in m["segments"] for x in g.waterings):
        return None, None
    ratio = sr.slope_hourly(m, NO_ALERT)["ratio"]
    lv, wet = levels(hours, m, w, e)
    wettest = max(wettest, wet)
    out = {}
    for kind, x in RULES:
        ref = wet if kind == "cycle" else wettest
        held, hit = 0, None
        for i in range(w + sr.SLOPE["REF_AT_H"], e):
            ok = ratio[i] is not None and ratio[i] <= sr.SLOPE["LEVEL"] and (
                x is None or (lv[i] is not None and lv[i] <= x * ref))
            held = held + 1 if ok else 0
            if held >= sr.SLOPE["HOLD_H"]:
                hit = (i - w, round(lv[i] / wettest, 2))
                break
        out[(kind, x)] = hit
    return out, wettest


def stalled(hours, w, e, at, speed):
    out, pos, n = list(hours[:w + at]), float(w + at), 0
    while pos < e - 1:
        out.append({**hours[int(pos)], "t": out[-1]["t"] + timedelta(hours=1)})
        pos += speed if n < STALL_H else 1
        n += 1
    return out


def main():
    label = lambda r: r[0] if r[1] is None else f"{r[0]} <= {r[1]}"
    for s, pot in ((11, "Begonia"), (10, "Alocasia")):
        hours = wm.load_hours(s, end=wm.SOIL_END[s])
        m = wm.run(hours)
        starts = [x.i for g in m["segments"] for x in g.waterings]
        wettest, cases = 0.0, 0
        wet_alerts = {r: 0 for r in RULES}
        print(f"\n{pot} (sensor {s}), as recorded: hours after watering, share of the pot's wettest level")
        for w, e in zip(starts, starts[1:] + [len(hours)]):
            real, seen = alerts(hours[:e], w, e, wettest)
            print(f"  {wm.local(hours[w]['t']):%m-%d} ({e - w} h): " + "; ".join(f"{label(r)} {real[r]}" for r in RULES))
            for at, speed in STALLS:
                if w + at >= e:
                    continue
                h2 = stalled(hours, w, e, at, speed)
                got, _ = alerts(h2, w, len(h2), wettest)
                if got is None:
                    continue
                cases += 1
                for r in RULES:
                    wet_alerts[r] += got[r] is not None and got[r][1] > TOO_WET
            wettest = seen
        print(f"  stalls: alerts above {TOO_WET:.0%} of the pot's wettest level, of {cases}: "
              + "; ".join(f"{label(r)} {wet_alerts[r]}" for r in RULES))


if __name__ == "__main__":
    main()
