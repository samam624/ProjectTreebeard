"""Can the probe find its own knee, without the scale? Offline test (2026-12-15)

    python MSV4/research/watering/msv4_knee_detect_test.py

Record: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md, "Finding the knee without the scale".

The knee: the day the probe's slowdown flattens (Begonia day 4.8-5.9). From the knee on, the probe's gain
(pF per gram the pot lost) holds within about +-15 %, so its rate is a fixed multiple of the pot's real water loss.
Truth here comes from the scale. The detectors see only the slope rule's own hourly ratio (msv4_slope_rule,
no level gate), and only the hours up to now (causal). Each reports two things:
  knee day     where it puts the bend
  known day    the hour it could first say so (what a live rule could act on)

Detectors (signal-size agnostic: they use the ratio only, never pF):
  flat F/H     the ratio fell by less than F of itself over the last 24 h, held H hours
  twoline S/G  a two-line fit from the reference to now: the line after the bend is at least S times
               flatter than the line before, the fit removes at least G of the one-line error, and the
               line after the bend spans at least 24 h

Scale truth (msv4_probe_gain_vs_scale.gain_series, weighed windows only): the settle day is the first window
from which every later gain stays within +-20 % of the median gain after it. A cycle "never settles" if the
gain is still falling more than 20 % in its last day of weighings.
"""
import sys
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_probe_gain_vs_scale as pg  # noqa: E402
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

NO_ALERT = {**sr.SLOPE, "LEVEL": -9, "BACKSTOP_H": 10**6}
SETTLE_TOL = 0.20
MATCH_H = 6


def records():
    out = []
    for s, name in ((11, "Begonia"), (10, "Alocasia")):
        hours = wm.load_hours(s, end=wm.SOIL_END[s])
        m = wm.run(hours)
        ratio = sr.slope_hourly(m, NO_ALERT)["ratio"]
        idx = sorted(x.i for g in m["segments"] for x in g.waterings)
        W, wat = wm.pot_truth(s)
        hours_g = wm.load_hours(s, end=wm.SOIL_END[s].astimezone(wm.timezone.utc))
        for a, b in zip(idx, idx[1:] + [len(hours)]):
            t0 = hours[a]["t"]
            pts = [((i - a) / 24, ratio[i]) for i in range(a, b) if ratio[i] is not None]
            w0 = min(wat, key=lambda w: abs((w - t0).total_seconds()))
            gain = []
            if abs((w0 - t0).total_seconds()) <= MATCH_H * 3600:     # the scale log must hold this watering
                nxt = [w for w in wat if w > w0]
                gain = pg.gain_series(hours_g, W, wat, w0, nxt[0] if nxt else wm.SOIL_END[s])
            out.append(dict(name=f"{name} {wm.local(t0):%m-%d}", days=(b - a) / 24, pts=pts, gain=gain,
                            settle=settle_day(gain)))
    return out


def settle_day(gain):
    if len(gain) < 6:
        return "no weighings"
    for k in range(len(gain) - 3):
        rest = [v for _, v in gain[k:]]
        med = median(rest)
        if all(abs(v - med) <= SETTLE_TOL * med for v in rest):
            return gain[k][0]
    return "never"


def fit(xs, ys):
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs) or 1e-12
    b = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx
    a = my - b * mx
    return b, sum((y - a - b * x) ** 2 for x, y in zip(xs, ys))


def flat(pts, F, H):
    by_h = {round(d * 24): r for d, r in pts}
    run = 0
    for d, r in pts:
        h = round(d * 24)
        prev = by_h.get(h - 24)
        ok = prev is not None and prev > 0 and (prev - r) / prev < F
        run = run + 1 if ok else 0
        if run >= H:
            return d - (H + 24) / 24 / 2, d     # bend placed mid-way through the evidence
    return None, None


def twoline(pts, S, G):
    for n in range(36, len(pts) + 1):
        xs, ys = [d for d, _ in pts[:n]], [r for _, r in pts[:n]]
        _, e1 = fit(xs, ys)
        best = None
        for k in range(12, n - 24):
            b1, ea = fit(xs[:k], ys[:k])
            b2, eb = fit(xs[k:], ys[k:])
            if best is None or ea + eb < best[0]:
                best = (ea + eb, xs[k], b1, b2)
        if best is None or e1 <= 0:
            continue
        err, kd, b1, b2 = best
        if b1 < 0 and abs(b1) >= S * max(abs(b2), 1e-6) and 1 - err / e1 >= G:
            return kd, xs[-1]
    return None, None


def gain_spread(gain, start):
    after = [v for d, v in gain if d >= start]
    if len(after) < 3:
        return None
    med = median(after)
    return max(abs(v - med) for v in after) / med


def main():
    recs = records()
    print("cycle            length  scale settle   probe ratio at settle")
    for r in recs:
        st = r["settle"]
        at = None
        if isinstance(st, float):
            at = min(r["pts"], key=lambda p: abs(p[0] - st))[1]
        print(f"  {r['name']:15s} {r['days']:4.1f} d  {st if isinstance(st, str) else f'day {st:.2f}':12s}  "
              f"{'' if at is None else f'{at:.2f}'}")
    dets = [("flat", F, H) for F in (0.15, 0.2, 0.25, 0.3) for H in (6, 12)] + \
           [("twoline", S, G) for S in (4, 6, 8) for G in (0.85, 0.9)]
    for kind, p1, p2 in dets:
        print(f"\n{kind} {p1}/{p2}")
        for r in recs:
            kd, known = (flat if kind == "flat" else twoline)(r["pts"], p1, p2)
            spread = gain_spread(r["gain"], known) if known is not None else None
            st = r["settle"]
            lag = f"{known - st:+.1f} d vs settle" if (known is not None and isinstance(st, float)) else ""
            print(f"  {r['name']:15s} knee {'-' if kd is None else f'{kd:4.1f}'}  known "
                  f"{'-' if known is None else f'{known:4.1f}'}  {lag:18s} gain spread after "
                  f"{'n/a' if spread is None else f'+-{spread:.0%}'}")


if __name__ == "__main__":
    main()
