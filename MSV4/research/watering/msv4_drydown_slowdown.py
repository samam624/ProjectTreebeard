"""Does the probe's own drydown level off, and where is the pot then? (2026-12-08)

    python MSV4/research/watering/msv4_drydown_slowdown.py

Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Levelling off" (2026-12-08).
Hour by hour, causal: when does the probe's own drying rate first fall to X of its first settled
day's rate, and what does the scale say then? Rate = (median of the 24 h ending 48 h ago minus the
median of the last 24 h) / 2, per day. Reference rate = the first such rate (window starting 12 h
after the watering). The ratio must hold for 12 consecutive hours to count."""
import sys
from datetime import timedelta
from statistics import median
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as m

LEVELS = (0.5, 0.3, 0.2)
HOLD_H = 12


def win(hours, a, b, key):
    v = [h[key] for h in hours if a <= h["t"] < b and h[key] is not None and (h["open"] or 0) < 0.5]
    return median(v) if len(v) >= 8 else None


def rate(hours, t, key):
    a = win(hours, t - timedelta(hours=24), t, key)
    b = win(hours, t - timedelta(hours=72), t - timedelta(hours=48), key)
    return None if a is None or b is None else (b - a) / 2


for s in (10, 11):
    hours = m.load_hours(s, end=m.SOIL_END[s].astimezone(m.timezone.utc))
    weighings, waterings = m.pot_truth(s)
    ends = waterings[1:] + [m.SOIL_END[s]]
    print(f"\n=== sensor {s}")
    for w0, w1 in zip(waterings, ends):
        last = [w for w in weighings if w["time"] <= w1 - timedelta(minutes=1) and w["time"] > w0]
        pre = last[-1]["grams"] if last else None
        out = f"cycle {w0:%m-%d} ({(w1 - w0).total_seconds() / 86400:.1f} d, last weighing before next watering {pre})"
        for key in ("cs", "y"):
            t0 = w0 + timedelta(hours=12 + 72)
            r0 = rate(hours, t0, key)
            res = []
            for lv in LEVELS:
                t, run, hit = t0, 0, None
                while t <= w1:
                    r = rate(hours, t, key)
                    run = run + 1 if (r is not None and r0 and r / r0 <= lv) else 0
                    if run >= HOLD_H:
                        hit = t
                        break
                    t += timedelta(hours=1)
                if hit is None:
                    res.append(f"<={lv}: not by next watering")
                else:
                    g = m.weight_at(weighings, hit, waterings)
                    res.append(f"<={lv}: day {(hit - w0).total_seconds() / 86400:.1f}" + (f", {g:.0f} g" if g else ""))
            out += f"\n  {key:2s} " + " | ".join(res)
        print(out)
