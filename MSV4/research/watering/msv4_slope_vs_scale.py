"""Is the probe's slope ratio the plant's water-use ratio? (2026-12-08)

    python MSV4/research/watering/msv4_slope_vs_scale.py

Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Slope threshold: literature and scale".
The literature (FAO-56 Ks, Sinclair's normalized transpiration vs fraction of transpirable soil water)
expresses water stress as a RATE ratio: the pot's water loss now / its unstressed loss. The scale
measures that rate directly. Here, at the hour the probe's soil-capacitance ratio first holds at or
below each level for 12 h (the slope rule's own windows and reference), the scale's loss rate over the
same windows is put beside it:
    scale rate(t) = (pot grams at t-60 h - grams at t-12 h) / 2, per day (the probe windows' centres)
    scale ratio = scale rate(t) / scale rate(reference hour, 84 h after the watering; if the weighings
                  do not cover it, the first hour within the next 24 h that they do)
Weights are interpolated between weighings and never across a watering."""
import sys
from datetime import timedelta
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
from statistics import median
import msv4_watering_model as m

HOLD_H = 12

LEVELS = (0.7, 0.5, 0.3, 0.2)
REF_H = 12 + 72


def win(hours, a, b, key):
    # msv4_drydown_slowdown.py's windows (copied: that script runs on import)
    v = [h[key] for h in hours if a <= h["t"] < b and h[key] is not None and (h["open"] or 0) < 0.5]
    return median(v) if len(v) >= 8 else None


def rate(hours, t, key):
    a = win(hours, t - timedelta(hours=24), t, key)
    b = win(hours, t - timedelta(hours=72), t - timedelta(hours=48), key)
    return None if a is None or b is None else (b - a) / 2


def scale_rate(weighings, waterings, t):
    a = m.weight_at(weighings, t - timedelta(hours=60), waterings)
    b = m.weight_at(weighings, t - timedelta(hours=12), waterings)
    return None if a is None or b is None else (a - b) / 2


def main():
    for s in (11, 10):
        hours = m.load_hours(s, end=m.SOIL_END[s].astimezone(m.timezone.utc))
        weighings, waterings = m.pot_truth(s)
        ends = waterings[1:] + [m.SOIL_END[s]]
        print(f"\n=== sensor {s}  (probe ratio level -> day, pot g, scale g/day, scale ratio)")
        for w0, w1 in zip(waterings, ends):
            t0 = w0 + timedelta(hours=REF_H)
            r0 = rate(hours, t0, "cs")
            # scale reference: at the probe's reference hour, or the first hour after it with weighings
            g0, tg = None, t0
            while g0 is None and tg <= t0 + timedelta(hours=24):
                g0 = scale_rate(weighings, waterings, tg)
                tg += timedelta(hours=1)
            head = f"cycle {w0:%m-%d} {(w1 - w0).total_seconds() / 86400:.1f} d"
            if not r0 or r0 <= 0:
                print(f"{head}: no positive reference rate")
                continue
            print(f"{head}: reference scale rate {g0:.1f} g/day" if g0 else f"{head}: reference scale rate n/a")
            for lv in LEVELS:
                t, run, hit = t0, 0, None
                while t <= w1:
                    r = rate(hours, t, "cs")
                    run = run + 1 if (r is not None and r / r0 <= lv) else 0
                    if run >= HOLD_H:
                        hit = t
                        break
                    t += timedelta(hours=1)
                if hit is None:
                    print(f"  <= {lv}: not by the next watering")
                    continue
                g = m.weight_at(weighings, hit, waterings)
                sr = scale_rate(weighings, waterings, hit)
                ratio = f"{sr / g0:.2f}" if (sr is not None and g0) else "n/a"
                print(f"  <= {lv}: day {(hit - w0).total_seconds() / 86400:.1f}, "
                      f"{g:.0f} g" if g else f"  <= {lv}: day {(hit - w0).total_seconds() / 86400:.1f}, g n/a",
                      end="")
                print(f", scale {sr:.1f} g/day, scale ratio {ratio}" if sr is not None else ", scale n/a")


if __name__ == "__main__":
    main()
