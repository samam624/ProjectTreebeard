"""Can the WATER NOW drying-speed ratio start sooner than 84 h after a watering? (2026-12-17)

    python MSV4/research/watering/msv4_ref_window_sweep.py

The live rule (msv4_slope_rule.slope_hourly) has no ratio for 84 h after every watering:
    rate(t) = (median soil C over the WIN h ending GAP h before t - median over the WIN h ending at t) / (GAP/24)
    reference r0 = the first positive rate from SETTLE + GAP + WIN hours after the watering
with WIN 24, GAP 48, SETTLE 12. This replays the same rule, on the same spliced soil C, the same depth-step clock
and the same water-left hold (<= 25 %), with shorter WIN / GAP / SETTLE, on the two weighed pots (sensor 11
Begonia, sensor 10 Alocasia, to SOIL_END 2026-11-20). Every config is causal and runs hour by hour.

Per config it prints:
  start      hours after a watering before the ratio exists (SETTLE + GAP + WIN)
  track      median |probe ratio - scale ratio| at weighed points, the scale ratio built with the SAME windows and the
             SAME reference hour from interpolated weights (msv4_slope_vs_scale arithmetic), only where a real
             weighing lies within NEAR_H of both window centres
  alerts     per cycle: hours from the watering to WATER NOW, at LEVEL 0.20 and at the config's "matched" level (the
             level whose alerts land closest, median, to the live rule's), the shift against the live rule, and the
             scale at the alert: ratio by the live 84 h definition, and grams above the next watering's pre-weight
  jitter     median |ratio(t) - ratio(t-24 h)| over every drying hour (noise in the chart line)
"""
from __future__ import annotations

import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_slope_vs_scale as svs  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

# (WIN, GAP, SETTLE): the live rule first
CONFIGS = [
    (24, 48, 12),
    (24, 36, 12),
    (24, 24, 12),
    (24, 48, 0),
    (24, 36, 0),
    (24, 24, 6),
    (24, 24, 0),
    (12, 24, 12),
    (12, 24, 6),
    (12, 12, 6),
]
LIVE = CONFIGS[0]
LEVELS = [x / 100 for x in range(5, 61)]
NEAR_H = 18
HOLD_H = rule.SLOPE["HOLD_H"]
HOLD_LEFT = rule.SLOPE["HOLD_LEFT"]
# --no-hold: score the slope trigger alone (the water-left hold blocks every Alocasia alert with the fixed span 4.25)
USE_HOLD = "--no-hold" not in sys.argv
MIN_PER_WINDOW = rule.SLOPE["MIN_PER_WINDOW"]


def load(s):
    hours = wm.load_hours(s, end=wm.SOIL_END[s])
    m = wm.run(hours)
    wlh = rule.water_left_hourly(m)
    cs, waterings = rule.keep_clock_through_depth(m, wlh["events"])
    W, watt = wm.pot_truth(s)
    return {"s": s, "hours": hours, "m": m, "wl": wlh["shown"], "cs": cs, "ctx": m["ctx"],
            "waterings": sorted(waterings), "W": W, "watt": watt}


def ratios(d, cfg):
    """{cycle start index: (r0 index, {hour: ratio})} for every watered cycle."""
    win_h, gap, settle = cfg
    cs, ctx, n = d["cs"], d["ctx"], len(d["cs"])
    min_n = max(4, MIN_PER_WINDOW * win_h // 24)

    def win(end):
        v = [cs[j] for j in range(max(0, end - win_h), end) if ctx[j] == "soil" and cs[j] is not None]
        return median(v) if len(v) >= min_n else None

    def rate(i):
        a, b = win(i), win(i - gap)
        return None if a is None or b is None else (b - a) / (gap / 24)

    seg_starts = {seg.start for seg in d["m"]["segments"]}
    bounds = sorted(set(d["waterings"]) | seg_starts)
    out = {}
    for k, i0 in enumerate(bounds):
        if i0 not in d["waterings"]:
            continue
        i1 = bounds[k + 1] if k + 1 < len(bounds) else n
        r0, rs = None, {}
        for i in range(i0 + settle + gap + win_h, i1):
            r = rate(i)
            if r0 is None and r is not None and r > 0:
                r0 = (i, r)
            if r0 is not None and r is not None:
                rs[i] = r / r0[1]
        out[i0] = (i1, r0, rs)
    return out


def alert(d, i1, rs, level):
    run = 0
    for i in sorted(rs):
        if i >= i1:
            break
        run = run + 1 if rs[i] <= level else 0
        if run >= HOLD_H and (not USE_HOLD or d["wl"][i] is None or d["wl"][i] <= HOLD_LEFT):
            return i
    return None


def scale_rate_cfg(d, t, win_h, gap):
    a = wm.weight_at(d["W"], t - timedelta(hours=gap + win_h / 2), d["watt"])
    b = wm.weight_at(d["W"], t - timedelta(hours=win_h / 2), d["watt"])
    return None if a is None or b is None else (a - b) / (gap / 24)


def near(d, t):
    return any(abs((w["time"] - t).total_seconds()) <= NEAR_H * 3600 for w in d["W"])


def track(d, cfg, rat):
    win_h, gap, _ = cfg
    gaps = []
    for i0, (i1, r0, rs) in rat.items():
        if r0 is None:
            continue
        ref = scale_rate_cfg(d, d["hours"][r0[0]]["t"], win_h, gap)
        if not ref or ref <= 0:
            continue
        for i in range(min(rs, default=i1), i1, 3):
            if i not in rs:
                continue
            t = d["hours"][i]["t"]
            if not (near(d, t - timedelta(hours=gap + win_h / 2)) and near(d, t - timedelta(hours=win_h / 2))):
                continue
            sr = scale_rate_cfg(d, t, win_h, gap)
            if sr is not None:
                gaps.append((i - i0, abs(rs[i] - sr / ref)))
    return gaps


def jitter(rat):
    v = []
    for i1, r0, rs in rat.values():
        v += [abs(rs[i] - rs[i - 24]) for i in rs if i - 24 in rs]
    return v


def scale_at_alert(d, i0, i):
    """(scale ratio by the live 84 h definition, grams above the next watering's pre-weight)"""
    t, t0 = d["hours"][i]["t"], d["hours"][i0]["t"]
    w0 = min(d["watt"], key=lambda w: abs((w - t0).total_seconds()))
    ref, tg = None, w0 + timedelta(hours=84)
    while ref is None and tg <= w0 + timedelta(hours=108):
        ref = svs.scale_rate(d["W"], d["watt"], tg)
        tg += timedelta(hours=1)
    r = svs.scale_rate(d["W"], d["watt"], t)
    ratio = r / ref if (r is not None and ref) else None
    nxt = next((w for w in d["watt"] if w > w0 + timedelta(hours=12)), None)
    g = wm.weight_at(d["W"], t, d["watt"])
    pre = None
    if nxt is not None:
        b = [w["grams"] for w in d["W"] if nxt - timedelta(hours=12) <= w["time"] <= nxt]
        pre = min(b) if b else None
    above = g - pre if (g is not None and pre is not None) else None
    return ratio, above


def main():
    data = [load(11), load(10)]
    live = {}
    for d in data:
        rat = ratios(d, LIVE)
        live[d["s"]] = {i0: alert(d, i1, rs, 0.20) for i0, (i1, r0, rs) in rat.items()}
    pst = wm.timezone(timedelta(hours=-8))
    summary = []
    for cfg in CONFIGS:
        win_h, gap, settle = cfg
        print(f"\n===== WIN {win_h} h, GAP {gap} h, SETTLE {settle} h: ratio starts {settle + gap + win_h} h "
              f"({(settle + gap + win_h) / 24:.1f} d) after a watering")
        rats = {d["s"]: ratios(d, cfg) for d in data}
        trh, jt = [], []
        for d in data:
            trh += track(d, cfg, rats[d["s"]])
            jt += jitter(rats[d["s"]])
        tr = [g for h, g in trh]
        tr_late = [g for h, g in trh if h >= sum(LIVE)]
        tr_early = [g for h, g in trh if h < sum(LIVE)]
        # matched level: alerts closest (median |shift|, missed alerts count 48 h) to the live rule's
        best = None
        for lv in LEVELS:
            sh = []
            for d in data:
                for i0, (i1, r0, rs) in rats[d["s"]].items():
                    a, b = alert(d, i1, rs, lv), live[d["s"]][i0]
                    if a is None and b is None:
                        continue
                    sh.append(48 if (a is None or b is None) else abs(a - b))
            score = (median(sh) if sh else 999, sum(sh))
            if best is None or score < best[0]:
                best = (score, lv)
        mlv = best[1]
        print(f"  track vs scale: median {median(tr):.2f} over {len(tr)} points" if tr else "  track: no points")
        if tr_late:
            print(f"    from {sum(LIVE)} h (the live rule's hours): {median(tr_late):.2f} over {len(tr_late)}; "
                  + (f"before {sum(LIVE)} h (gained): {median(tr_early):.2f} over {len(tr_early)}" if tr_early else
                     "nothing gained"))
        print(f"  jitter (24 h change of the ratio): median {median(jt):.3f}" if jt else "  jitter: n/a")
        print(f"  matched level {mlv:.2f}")
        print("  sensor cycle      water-to  | at 0.20: alert h, shift vs live, scale ratio, g above | "
              f"at {mlv:.2f}: alert h, shift, scale ratio, g above")
        shifts20, shiftsm, sr_m, missed20, missedm, newm = [], [], [], 0, 0, 0
        for d in data:
            for i0, (i1, r0, rs) in rats[d["s"]].items():
                cells = []
                for lv in (0.20, mlv):
                    a = alert(d, i1, rs, lv)
                    b = live[d["s"]][i0]
                    if a is None:
                        cells.append("   none" + " " * 30)
                        if lv == 0.20:
                            missed20 += b is not None
                        else:
                            missedm += b is not None
                        continue
                    sh = None if b is None else a - b
                    if lv == mlv and b is None:
                        newm += 1
                    sr, ab = scale_at_alert(d, i0, a)
                    if lv == 0.20 and sh is not None:
                        shifts20.append(sh)
                    if lv == mlv and sh is not None:
                        shiftsm.append(sh)
                        if sr is not None:
                            sr_m.append(sr)
                    cells.append(f"{a - i0:5d} h {'' if sh is None else f'{sh:+5d}':>6} "
                                 f"{'' if sr is None else f'{sr:5.2f}':>6} {'' if ab is None else f'{ab:5.0f} g':>8}")
                print(f"  s{d['s']} {wm.local(d['hours'][i0]['t']):%m-%d}  {i1 - i0:5d} h   | "
                      + " | ".join(cells))
        summary.append((cfg, settle + gap + win_h, median(tr_late) if tr_late else None,
                        median(tr_early) if tr_early else None, median(jt) if jt else None,
                        mlv, median(shiftsm) if shiftsm else None, max((abs(x) for x in shiftsm), default=None),
                        missedm, newm, median(shifts20) if shifts20 else None))
    print(f"\n===== summary (WIN/GAP/SETTLE, start h, track from {sum(LIVE)} h, track before {sum(LIVE)} h, jitter, "
          "matched level, at matched level: median shift h, worst |shift| h, live alerts lost, alerts added; "
          "at 0.20: median shift h)")
    for cfg, st, tr, tre, jt, mlv, ms, ws, lost, new, s20 in summary:
        f = lambda v, fmt: "n/a" if v is None else format(v, fmt)
        print(f"  {cfg[0]:>2}/{cfg[1]:>2}/{cfg[2]:>2}  {st:3d} h  track {f(tr, '.2f')} / {f(tre, '.2f')}  "
              f"jitter {f(jt, '.3f')}  level {mlv:.2f}  shift {f(ms, '+.0f')} h  worst {f(ws, '.0f')} h  "
              f"lost {lost} added {new}  "
              f"| 0.20 shift {f(s20, '+.0f')} h")


if __name__ == "__main__":
    main()
