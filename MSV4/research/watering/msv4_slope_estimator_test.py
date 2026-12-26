"""Other ways to estimate the drying speed, and can the reference lock at 24 h? (2026-12-17)

    python MSV4/research/watering/msv4_slope_estimator_test.py

The WATER NOW ratio is rate(now) / rate(reference). For a ratio to mean the same thing as the plant's water use, the
probe's GAIN (soil-C drop per gram lost) must be the same in the reference period as later. This test measures,
against the scale, on sensor 11 (Begonia) and sensor 10 (Alocasia) up to SOIL_END:

  1. gain profile    probe rate / scale rate over every pair of consecutive weighings, by hours since watering,
                     per estimator, normalised by that cycle's gain from 84 h on. If the early gain is 2-3x the late
                     gain, a reference taken then inflates every later ratio by that factor, whatever the estimator.
  2. reference test  for each estimator and each reference (fixed lock at 24/36/48/84 h, or adaptive), at every later
                     scale interval: probe ratio = estimator(interval) / probe reference, scale ratio = grams/day over
                     the interval / grams/day over the reference window. Reports, per cycle, the factor
                     probe ratio / scale ratio (median), and across cycles its spread. A constant factor is absorbed by
                     the line; spread between cycles is not.
  3. noise           relative standard error of the reference (AR(1)-inflated for regressions).

Estimators, all on in-soil hours of the spliced soil C the live rule uses (keep_clock_through_depth):
  med2     the live arithmetic: median of the first third minus median of the last third, over their centre distance
  ols      least-squares slope
  theil    Theil-Sen slope (median of pairwise slopes at least 3 h apart): robust to transients and outliers
  ols_T    least squares on time and tip temperature together (temperature estimated in the window)
  ols_Tk   soil C temperature-corrected with the scale's coefficient (-ln C 1.43 %/C, 12-16) then least squares
  ols_d    least squares on time plus a 24 h sine and cosine (the daily cycle, whatever drives it)
Adaptive lock: grow the window from the settle; lock the first hour (>= 12 h of data) where the relative SE <= Q.

Scale rates are the change between two real weighings (never across a watering), intervals of at least 8 h, the first
weighing at least 6 h after the watering. A reference window's scale rate uses the weighings that bracket it most
closely, only if both lie within 8 h of the window ends.
"""
from __future__ import annotations

import math
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

SETTLE = 6
TEMPCO_C = 0.0143          # ln C rises 1.43 %/C warmer at the tip (scale fit, MSV4_RC_TEMPCO_VS_SCALE_2026-12-16;
                           # in-window fits here give +0.5..+1.7 %/C, same sign)
LOCKS = [24, 36, 48, 84]
QS = [0.10, 0.15, 0.25]
# --day: weighing intervals of at least 20 h, so each spans a whole day (the plant's own water use swings 2-4x
# between day and night, which dominates 8-14 h intervals)
MIN_INTERVAL_H = 20 if "--day" in sys.argv else 8
REF_NEAR_H = 8
ESTS = ["med2", "ols", "theil", "ols_T", "ols_Tk", "ols_d"]
BINS = [(6, 30), (30, 54), (54, 84), (84, 120), (120, 400)]


def lstsq(X, y):
    """Least squares by normal equations (small k). Returns (coefs, residuals) or None."""
    k = len(X[0])
    A = [[sum(r[a] * r[b] for r in X) for b in range(k)] for a in range(k)]
    v = [sum(r[a] * yy for r, yy in zip(X, y)) for a in range(k)]
    # Gauss-Jordan
    M = [A[i] + [v[i]] for i in range(k)]
    for c in range(k):
        p = max(range(c, k), key=lambda r: abs(M[r][c]))
        if abs(M[p][c]) < 1e-12:
            return None
        M[c], M[p] = M[p], M[c]
        for r in range(k):
            if r != c:
                f = M[r][c] / M[c][c]
                M[r] = [a - f * b for a, b in zip(M[r], M[c])]
    coef = [M[i][k] / M[i][i] for i in range(k)]
    res = [yy - sum(c * x for c, x in zip(coef, r)) for r, yy in zip(X, y)]
    return coef, res, A


def inv(A):
    k = len(A)
    M = [A[i] + [1.0 if j == i else 0.0 for j in range(k)] for i in range(k)]
    for c in range(k):
        p = max(range(c, k), key=lambda r: abs(M[r][c]))
        M[c], M[p] = M[p], M[c]
        d = M[c][c]
        M[c] = [x / d for x in M[c]]
        for r in range(k):
            if r != c:
                f = M[r][c]
                M[r] = [a - f * b for a, b in zip(M[r], M[c])]
    return [row[k:] for row in M]


def slope(est, pts):
    """pts: [(hour, soil C, tip)]. Returns (drying rate in pF/day (positive = drying), relative SE or None)."""
    pts = [p for p in pts if p[1] is not None and (p[2] is not None or est not in ("ols_T", "ols_Tk"))]
    if len(pts) < 6 or pts[-1][0] - pts[0][0] < 6:
        return None, None
    t0 = pts[0][0]
    if est == "med2":
        span = pts[-1][0] - t0
        a = [c for h, c, _ in pts if h - t0 <= span / 3]
        b = [c for h, c, _ in pts if h - t0 >= 2 * span / 3]
        if len(a) < 3 or len(b) < 3:
            return None, None
        return -(median(b) - median(a)) / (2 * span / 3) * 24, None
    if est == "theil":
        s = [(pts[j][1] - pts[i][1]) / (pts[j][0] - pts[i][0]) for i in range(len(pts))
             for j in range(i + 1, len(pts)) if pts[j][0] - pts[i][0] >= 3]
        if not s:
            return None, None
        return -median(s) * 24, None
    y = [c for _, c, _ in pts]
    if est == "ols":
        X = [[1.0, h - t0] for h, _, _ in pts]
    elif est == "ols_T":
        X = [[1.0, h - t0, T - 20] for h, _, T in pts]
    elif est == "ols_Tk":
        X = [[1.0, h - t0] for h, _, _ in pts]
        k = {"C": TEMPCO_C, "lnC": TEMPCO_C, "lnRC": 0.033, "lnR": 0.019}[CHANNEL]   # scale fits, 12-16
        y = ([c * math.exp(-k * (T - 20)) for _, c, T in pts] if CHANNEL == "C"
             else [c - k * (T - 20) for _, c, T in pts])    # each channel reads wetter when warmer; undo it
    elif est == "ols_d":
        X = [[1.0, h - t0, math.sin(2 * math.pi * h / 24), math.cos(2 * math.pi * h / 24)] for h, _, _ in pts]
    out = lstsq(X, y)
    if out is None:
        return None, None
    coef, res, A = out
    n, k = len(y), len(X[0])
    if n <= k + 2:
        return None, None
    s2 = sum(r * r for r in res) / (n - k)
    num = sum(res[i] * res[i - 1] for i in range(1, n))
    den = sum(r * r for r in res) or 1e-12
    rho = max(0.0, min(0.95, num / den))
    infl = (1 + rho) / (1 - rho)
    var_b = inv(A)[1][1] * s2 * infl
    b = coef[1]
    rate = -b * 24
    rse = math.sqrt(var_b) / abs(b) if b else None
    return rate, rse


# --channel C | lnC | lnRC | lnR: the signal the slope is fitted on, as "falls when drying" (C, ln C, -ln(R/C), -ln R)
CHANNEL = next((sys.argv[k + 1] for k, a in enumerate(sys.argv) if a == "--channel"), "C")


def load(s):
    hours = wm.load_hours(s, end=wm.SOIL_END[s])
    m = wm.run(hours)
    wlh = rule.water_left_hourly(m)
    cs, _ = rule.keep_clock_through_depth(m, wlh["events"])
    ctx = m["ctx"]
    W, wat = wm.pot_truth(s)
    t = [h["t"] for h in hours]

    def idx(when):
        i = min(range(len(t)), key=lambda k: abs((t[k] - when).total_seconds()))
        return i if abs((t[i] - when).total_seconds()) <= 3600 else None
    def val(i):
        c, r = cs[i], hours[i].get("rsoil")
        if ctx[i] != "soil" or c is None or c <= 0:
            return None
        if CHANNEL == "C":
            return c
        if CHANNEL == "lnC":
            return math.log(c)
        if r is None or r <= 0:
            return None
        return -math.log(r / c) if CHANNEL == "lnRC" else -math.log(r)
    pts = [(i, val(i), hours[i].get("tip")) for i in range(len(hours))]
    cycles = []
    for j, w0 in enumerate(wat):
        w1 = wat[j + 1] if j + 1 < len(wat) else wm.SOIL_END[s]
        i0 = idx(w0)
        if i0 is None:
            continue
        ws = sorted((w for w in W if w0 + timedelta(hours=SETTLE) <= w["time"] < w1), key=lambda w: w["time"])
        cycles.append({"s": s, "w0": w0, "w1": w1, "i0": i0, "i1": idx(w1) or len(hours),
                       "ws": [((w["time"] - w0).total_seconds() / 3600, w["grams"]) for w in ws]})
    return pts, cycles


def window(pts, c, a_h, b_h):
    a, b = c["i0"] + int(round(a_h)), min(c["i0"] + int(round(b_h)), c["i1"])
    return [p for p in pts[a:b + 1]]


def intervals(c):
    """Chained, non-overlapping: from each weighing to the next one at least MIN_INTERVAL_H later."""
    ws, out, k = c["ws"], [], 0
    while k < len(ws):
        j = next((j for j in range(k + 1, len(ws)) if ws[j][0] - ws[k][0] >= MIN_INTERVAL_H), None)
        if j is None:
            break
        a, b = ws[k], ws[j]
        out.append((a[0], b[0], (a[1] - b[1]) / (b[0] - a[0]) * 24))
        k = j
    return out


def scale_ref(c, a_h, b_h):
    ws = c["ws"]
    lo = min(ws, key=lambda w: abs(w[0] - a_h), default=None)
    hi = min(ws, key=lambda w: abs(w[0] - b_h), default=None)
    if lo is None or hi is None or hi[0] - lo[0] < MIN_INTERVAL_H:
        return None
    if abs(lo[0] - a_h) > REF_NEAR_H or abs(hi[0] - b_h) > REF_NEAR_H:
        return None
    return (lo[1] - hi[1]) / (hi[0] - lo[0]) * 24


def adaptive_lock(pts, c, est, q):
    for T in range(SETTLE + 12, min(c["i1"] - c["i0"], 120)):
        r, rse = slope(est, window(pts, c, SETTLE, T))
        if r is not None and r > 0 and rse is not None and rse <= q:
            return T, r
    return None, None


def gains(pts, c, est):
    g = []
    for a, b, sr in intervals(c):
        r, _ = slope(est, window(pts, c, a, b))
        if r is not None and sr > 0:
            g.append((a, b, r / sr))
    return g


def main():
    data = [load(11), load(10)]
    cycles = [(pts, c) for pts, cs in data for c in cs]
    pst = wm.timezone(timedelta(hours=-8))
    tag = lambda c: f"s{c['s']} {c['w0'].astimezone(pst):%m-%d}"

    print("=== 0. Weighing intervals per cycle (hours since watering, grams/day)")
    for pts, c in cycles:
        print(f"  {tag(c)}: " + "  ".join(f"{a:.0f}-{b:.0f} {sr:.0f}" for a, b, sr in intervals(c)))

    print("\n=== 1. Gain profile: (probe pF/day / scale g/day) over each interval, / the cycle's median gain from 84 h on")
    print("    1.0 = the probe sees the same pF per gram as late in the cycle. Median over intervals (n), by midpoint.")
    print("    " + " " * 7 + "".join(f"{f'{a}-{b} h':>16}" for a, b in BINS) + "   cycles")
    detail = {}
    for est in ESTS:
        per_bin = {bn: [] for bn in BINS}
        used = 0
        for pts, c in cycles:
            g = gains(pts, c, est)
            late = [x for a, b, x in g if (a + b) / 2 >= 84]
            if not late or median(late) <= 0:
                continue
            used += 1
            gl = median(late)
            detail[(est, tag(c))] = [(a, b, x / gl) for a, b, x in g]
            for a, b, x in g:
                for bn in BINS:
                    if bn[0] <= (a + b) / 2 < bn[1]:
                        per_bin[bn].append(x / gl)
        print(f"  {est:7}" + "".join(f"{(f'{median(v):.2f} (n {len(v)})' if v else '-'):>16}"
                                     for v in per_bin.values()) + f"   {used}")
    print("\n  per cycle, ols_T (interval: relative gain):")
    for (est, tg), rows in detail.items():
        if est == "ols_T":
            print(f"    {tg}: " + "  ".join(f"{a:.0f}-{b:.0f} {x:.2f}" for a, b, x in rows))

    print("\n=== 2. A reference locked by T: its gain / the late gain = the factor every later ratio is inflated by.")
    print("    Reference gain = probe rate / scale rate over the longest chain of weighing intervals inside [6, T + 6] h.")
    print("    spread = max/min across cycles (a constant factor is absorbed by the line; spread is not).")
    for est in ESTS:
        row = []
        for T in LOCKS:
            f = []
            for pts, c in cycles:
                ws = [w for w in c["ws"] if w[0] <= T + 6]
                if len(ws) < 2 or ws[-1][0] - ws[0][0] < MIN_INTERVAL_H or ws[-1][0] < T - 12:
                    continue
                sr0 = (ws[0][1] - ws[-1][1]) / (ws[-1][0] - ws[0][0]) * 24
                r0, _ = slope(est, window(pts, c, ws[0][0], ws[-1][0]))
                late = [x for a, b, x in gains(pts, c, est) if (a + b) / 2 >= 84 and a >= T]
                if r0 is None or sr0 <= 0 or not late or median(late) <= 0:
                    continue
                f.append((tag(c), (r0 / sr0) / median(late)))
            vals = [x for _, x in f if x > 0]
            row.append(f"T{T}: " + (f"x{median(vals):.2f} spread x{max(vals) / min(vals):.2f} n{len(vals)}"
                                    if len(vals) >= 2 else "n<2") + " [" + ", ".join(f"{t} {x:.2f}" for t, x in f) + "]")
        print(f"  {est}")
        for r in row:
            print(f"    {r}")

    print("\n=== 3. Reference noise on all cycles (no scale needed)")
    print("    wobble = max |r0(T +/- 3 h) / r0(T) - 1|, median over cycles; rse = AR(1)-inflated relative SE (regressions)")
    for est in ESTS:
        cells = []
        for T in LOCKS:
            wob, rses = [], []
            for pts, c in cycles:
                if T + 3 >= c["i1"] - c["i0"]:
                    continue
                r0, rse = slope(est, window(pts, c, SETTLE, T))
                rm, _ = slope(est, window(pts, c, SETTLE, T - 3))
                rp, _ = slope(est, window(pts, c, SETTLE, T + 3))
                if r0 and rm and rp and r0 > 0:
                    wob.append(max(abs(rm / r0 - 1), abs(rp / r0 - 1)))
                if rse is not None:
                    rses.append(rse)
            cells.append(f"T{T} wobble {median(wob):.2f}" + (f" rse {median(rses):.2f}" if rses else "")
                         if wob else f"T{T} -")
        print(f"  {est:7} " + " | ".join(cells))
    print("\n  adaptive lock (grow from 6 h; lock at the first hour >= 18 h with rse <= Q):")
    for est in ("ols", "ols_T", "ols_Tk", "ols_d"):
        for q in QS:
            locks = []
            for pts, c in cycles:
                T, r0 = adaptive_lock(pts, c, est, q)
                locks.append(f"{tag(c)} {T if T is not None else 'none'}")
            print(f"    {est:7} Q{q:.2f}: " + ", ".join(locks))


def ref_compare():
    """Per cycle: the factor a reference taken over the first day (the first weighing interval, starting <= 20 h
    after the watering) inflates later ratios by, against a reference spanning ~12-84 h like the live rule (the chain
    of intervals from the first weighing to the last one at or before 90 h). Later = intervals starting >= the
    reference's end, normalised gain median. Run with --day."""
    data = [load(11), load(10)]
    pst = wm.timezone(timedelta(hours=-8))
    print(f"\n=== 4. Reference factor per cycle, channel {CHANNEL}: first-day reference vs a ~12-84 h reference")
    for est in ("med2", "theil", "ols_T"):
        rows = {"first day": [], "~84 h": []}
        for pts, cs in data:
            for c in cs:
                ws = c["ws"]
                if len(ws) < 3 or ws[0][0] > 20:
                    continue
                first = next((w for w in ws if w[0] - ws[0][0] >= MIN_INTERVAL_H), None)
                upto = [w for w in ws if w[0] <= 90]
                for name, end in (("first day", first), ("~84 h", upto[-1] if len(upto) >= 2 else None)):
                    if end is None or end[0] - ws[0][0] < MIN_INTERVAL_H:
                        continue
                    sr0 = (ws[0][1] - end[1]) / (end[0] - ws[0][0]) * 24
                    r0, _ = slope(est, window(pts, c, ws[0][0], end[0]))
                    later = []
                    for a, b, sr in intervals(c):
                        if a >= end[0] and sr > 0:
                            r, _ = slope(est, window(pts, c, a, b))
                            if r is not None:
                                later.append(r / sr)
                    if r0 is None or sr0 <= 0 or not later or median(later) <= 0:
                        continue
                    rows[name].append((f"s{c['s']} {c['w0'].astimezone(pst):%m-%d}", (r0 / sr0) / median(later),
                                       f"{ws[0][0]:.0f}-{end[0]:.0f} h"))
        for name, v in rows.items():
            x = [f for _, f, _ in v if f > 0]
            head = (f"median x{median(x):.2f}, spread x{max(x) / min(x):.2f}, n {len(x)}" if len(x) >= 2 else "n<2")
            print(f"  {est:6} {name:9} {head}  [" + ", ".join(f"{t} ({w}) {f:.2f}" for t, f, w in v) + "]")


if __name__ == "__main__":
    if "--compare" in sys.argv:
        ref_compare()
    else:
        main()
