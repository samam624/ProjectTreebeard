"""One rule for every watering: score the level-free water balance against the current hybrid window.

Offline only, on the same records and scale as msv4_watering_model.py (which this imports and
patches in-process; nothing in it is changed on disk). Written 2026-12-07 for the question "why
should a top-up change the estimate at all?".

  1. --refills  each watering's refill as a share of the taught step, on the stored number and on
                derived soil capacitance, next to the weighed grams
  2. (default)  hours late (+) / early (-) vs the scale per scored cycle, for the hybrid and for the
                balance with each refill channel and drydown shape
  3. --sweep N  the disturbance sweep (knocks every N hours, watering-like rises), same scoring

    python MSV4/research/watering/msv4_watering_balance_compare.py [--refills] [--sweep 26]
"""
from __future__ import annotations

import argparse
import math
import statistics
import sys
from datetime import timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_watering_model as M  # noqa: E402

TARGET = {10: statistics.mean([4674.0, 4605.0]), 11: statistics.mean([1068.0, 1050.0])}
ORIGINAL_BALANCE = M.balance_estimate


def balance_with(channel: str, a: float | None):
    """M.balance_estimate with the refill read from one channel ("cs", "y", "max", "mean"), or the model's own
    estimator with REFILL_COMBINE = "teach-weighted" ("teach")."""
    if channel == "teach":
        def teach(taught, w, elapsed, full, provisional=None):
            keep = (M.REFILL_COMBINE, M.LINE_ABOVE_DRY)
            M.REFILL_COMBINE, M.LINE_ABOVE_DRY = "teach-weighted", a
            try:
                return ORIGINAL_BALANCE(taught, w, elapsed, full, provisional)
            finally:
                M.REFILL_COMBINE, M.LINE_ABOVE_DRY = keep
        return teach

    def estimate(taught, w, elapsed, full, provisional=None):
        span, interval = taught.get("rc_step"), taught["interval_h"]
        if not (span and span > 0 and w.pre_rc is not None):
            return ORIGINAL_BALANCE(taught, w, elapsed, full, provisional)
        carried = w.carried if w.carried is not None else M.BALANCE_CAP
        settled = w.settled_rc if w.settled_rc is not None else provisional
        rc = None if settled is None else max(0.0, settled - w.pre_rc) / span
        ry = None if w.settled is None else max(0.0, w.settled - w.pre) / taught["step"]
        if rc is None:
            refill = None
        elif ry is None or channel == "cs":
            refill = rc
        else:
            refill = {"y": ry, "max": max(rc, ry), "mean": (rc + ry) / 2}[channel]
        if a is None:
            start = M.BALANCE_CAP if refill is None else min(M.BALANCE_CAP, carried + refill)
            return start - elapsed / interval
        k = math.log((1 + a) / a) / interval
        top = M.BALANCE_CAP + a
        water = top if refill is None else min(top, max(0.0, carried + a) + refill)
        return water * math.exp(-k * elapsed) - a
    return estimate


CONFIGS = [("hybrid (current default)", "hybrid", None)] + [
    (f"balance, refill {ch}, a={a}", "balance", (ch, a))
    for a in (1.0, 2.0, None) for ch in ("cs", "y", "max", "mean", "teach")]


def use(window, spec):
    M.WINDOW = window
    M.balance_estimate = ORIGINAL_BALANCE if spec is None else balance_with(*spec)


def score(rec, sensor):
    m = M.run(rec, M.SOIL_END[sensor].astimezone(timezone.utc))
    weighings, waterings = M.pot_truth(sensor)
    rows = M.score_cycles(m, {"x": m["state"]}, weighings, waterings, TARGET[sensor], M.SOIL_END[sensor])
    ev = {"model": m, "methods": {"x": m["state"]}, "weighings": weighings, "waterings": waterings,
          "target": TARGET[sensor]}
    late, early, _ = M.hour_score(ev, "x")
    errs = [(r["x"] - r["truth"]).total_seconds() / 3600 if r["x"] else None for r in rows if r["truth"]]
    return errs, late, early


def refills():
    for sensor in (10, 11):
        m = M.run(M.load_hours(sensor, end=M.SOIL_END[sensor]), M.SOIL_END[sensor].astimezone(timezone.utc))
        for seg in m["segments"]:
            T = seg.taught
            if not T:
                continue
            print(f"sensor {sensor}: taught step {T['step']:.0f} units, {T['cs_step']:.2f} pF")
            for w in seg.waterings:
                ry = (w.settled - w.pre) / T["step"]
                rc = (w.settled_cs - w.pre_cs) / T["cs_step"]
                print(f"  {M.local(w.t):%m-%d %H}h  refill: stored number {ry:.2f}, soil capacitance {rc:.2f}")


def sweep(step_h):
    import numpy as np
    cases = M.sweep_cases(step_h)
    print(f"{len(cases)} records; hours late (+) / early (-) vs the scale")
    for name, window, spec in CONFIGS:
        use(window, spec)
        for sensor in (10, 11):
            errs, never, late_h, early_h = [], 0, 0, 0
            for _, s, rec in cases:
                if s != sensor:
                    continue
                e, late, early = score(rec, s)
                never += sum(1 for x in e if x is None)
                errs += [x for x in e if x is not None]
                late_h += late
                early_h += early
            e = np.array(errs)
            print(f"  {name:30s} s{sensor}: worst early {e.min():+.0f}, median {np.median(e):+.0f}, "
                  f"p95 {np.percentile(e, 95):+.0f}, worst late {e.max():+.0f}, never {never}, "
                  f"late h {late_h}, early h {early_h}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--refills", action="store_true")
    p.add_argument("--sweep", type=int, default=None, metavar="STEP_H")
    args = p.parse_args()
    if args.refills:
        refills()
        return
    if args.sweep:
        sweep(args.sweep)
        return
    recs = {s: M.load_hours(s, end=M.SOIL_END[s]) for s in (10, 11)}
    for name, window, spec in CONFIGS:
        use(window, spec)
        (e10, l10, x10), (e11, l11, x11) = score(recs[10], 10), score(recs[11], 11)
        fmt = lambda e: "/".join("never" if x is None else f"{x:+.0f}" for x in e)
        print(f"{name:30s} s10 cycles 2/3/4 {fmt(e10)} h (late {l10} h, early {x10} h) | "
              f"s11 cycle 2 {fmt(e11)} h (late {l11} h, early {x11} h)")


if __name__ == "__main__":
    main()
