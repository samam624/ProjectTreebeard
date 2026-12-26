"""Offline log R/C alert replay. Run with the cached Oct-Nov MSV4 histories."""
import math
import sys
from datetime import timedelta
from pathlib import Path
from statistics import mean, median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule
import msv4_watering_model as wm


def rate(rows):
    """Partial slope of log(R/C) on hour after projecting out intercept and tip."""
    rows = [r for r in rows if r]
    if len(rows) < 6 or rows[-1][0] - rows[0][0] < 6:
        return None
    def center(col):
        avg = mean(col)
        return [v-avg for v in col]

    x, y, t = map(center, zip(*rows))

    def dot(a, b):
        return sum(u*v for u, v in zip(a, b))

    tt = dot(t, t)
    if tt:
        k = dot(x, t)/tt
        x = [a-k*b for a, b in zip(x, t)]
    return 24*dot(x, y)/dot(x, x) if dot(x, x) > 1e-8 else None


def samples(weights, start, stop, ratios):
    # Non-overlapping whole-day-ish scale intervals. No interpolation across gaps.
    w = sorted(((v["time"]-start).total_seconds()/3600, v["grams"]) for v in weights
               if start+timedelta(hours=6) <= v["time"] < stop)
    ref = None
    if not w:
        return []
    a, g = w[0]
    out = []
    for b, h in w[1:]:
        if b-a < 20:
            continue
        loss = (g-h)/(b-a)
        if ref is None:
            if a > 36 or loss <= 0:
                return []
            ref = loss
        else:
            vals = [r for i, r in ratios.items() if a < i <= b]
            if len(vals) >= (b-a)/2:
                out.append((round(a), round(b), loss/ref, median(vals)))
        a, g = b, h
    return out


def replay(sensor, width):
    hours = wm.load_hours(sensor, end=wm.SOIL_END[sensor])
    m = wm.run(hours)
    live = rule.slope_hourly(m)
    # Continue measuring beyond the latched live alert for paired scale scoring.
    baseline = rule.slope_hourly(m, dict(rule.SLOPE, HOLD_H=len(hours)+1))["ratio"]
    cs, starts = rule.keep_clock_through_depth(m, rule.water_left_hourly(m)["events"])
    pts = [(i, math.log(h["rsoil"]/cs[i]), h["tip"])
           if m["ctx"][i] == "soil" and cs[i] and cs[i] > 0 and (h.get("rsoil") or 0) > 0
           and h.get("tip") is not None else None for i, h in enumerate(hours)]
    weights, waters = wm.pot_truth(sensor)
    bounds = sorted(starts | {seg.start for seg in m["segments"]} | {len(hours)})
    for a, b in zip(bounds, bounds[1:]):
        if a not in starts:
            continue
        start = hours[a]["t"]
        key = f"{sensor}-{wm.local(start):%m-%d}"
        ref = rate(pts[a+6:a+24])
        ratios = {}
        if ref and ref > 0:
            for i in range(a+24, b):
                r = rate(pts[max(a+6, i-width):i])
                if r is not None:
                    ratios[i-a] = r/ref
        actual = next((t for t in waters if abs(t-start) <= timedelta(hours=3)), None)
        pairs, control = [], []
        if actual:
            stop = next((t for t in waters if t > actual), wm.SOIL_END[sensor])
            pairs = samples(weights, start, stop, ratios)
            raw = {i-a: baseline[i] for i in range(a, b) if baseline[i] is not None}
            control = samples(weights, start, stop, raw)
        old = next((i-a for i in range(a, b) if live["state"][i] == "water now"), None)
        yield dict(control=control, key=key, ref=ref, ratios=ratios, left=live["left"][a:b], pairs=pairs, old=old)


def alert(c, line, gate=True):
    s = rule.SLOPE
    run = 0
    for i, left in enumerate(c["left"]):
        run = run+1 if c["ratios"].get(i, math.inf) <= line else 0
        if i >= s["BACKSTOP_H"] or (run >= s["HOLD_H"] and
                                    (not gate or left is None or left <= s["HOLD_LEFT"])):
            return i


def score(pairs, line, target):
    # Equal weight to sensitivity and specificity.
    return mean(mean((r <= line) == group for _, _, g, r in pairs if (g <= target) == group)
                for group in (True, False))


def fit(cycles, target):
    pairs = [p for c in cycles for p in c["pairs"]]
    levels = [i/100 for i in range(5, 101)]
    best = max(score(pairs, x, target) for x in levels)
    ties = [x for x in levels if score(pairs, x, target) == best]
    return ties[(len(ties)-1)//2], best


def main():
    for width in (24, 36, 48):
        cycles = [c for s in (11, 10) for c in replay(s, width)]
        common = [(g, r, v) for c in cycles for a,b,g,r in c["pairs"]
                  for i,j,_,v in c["control"] if (a,b) == (i,j)]
        print("paired intervals / median absolute error new vs live", len(common),
              median(abs(g-r) for g,r,v in common), median(abs(g-v) for g,r,v in common))
        print("minimum lines for Begonia alerts (%)",
              [next((k for k in range(1, 201) if alert(c, k/100) is not None), None) for c in cycles[:4]])
        for target in (.4, .5, .6):
            line, acc = fit(cycles, target)
            held = []
            print("window", width, "scale target", target, "line", line, "balanced accuracy", round(acc, 3))
            for c in cycles:
                test, _ = fit([d for d in cycles if d != c], target)
                held.extend((g <= target, r <= test) for _, _, g, r in c["pairs"])
                if target == .5:
                    print(c["key"], "ref", round(c["ref"], 3) if c["ref"] else None,
                          "live / new / ungated / held-out line & alert", c["old"], alert(c, line),
                          alert(c, line, False), test, alert(c, test),
                          "scale/probe", *[f"{g:.2f}/{r:.2f}" for _, _, g, r in c["pairs"]])
            print("held-out TP FN TN FP", *(held.count(pair) for pair in
                                           [(True, True), (True, False), (False, False), (False, True)]),
                  "alerts", [alert(c, line) for c in cycles])


if __name__ == "__main__":
    main()
