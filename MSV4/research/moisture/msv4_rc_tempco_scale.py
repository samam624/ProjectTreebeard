#!/usr/bin/env python3
"""Temperature coefficient of ln R, -ln C and ln(R/C), fitted against the scale (2026-12-16).

The card's water left is ln(Rsoil / soil C) + TEMP_K * (tip - 20). This fits TEMP_K the way
msv4_tempco_check.py fits the receiver's 2 %/C for resistance: between two weighings in the same
drydown (from 30 h after a watering), the scale's grams are regressed on the signal's change and the
tip's change, so noon-timed drying cannot leak into the coefficient. Within-day fits can: that is
why the 12-15 value 0.012 came out low.

Pots: the Alocasia (sensor 10, weighings under pots.shared-alocasia.mass) and the original Begonia
(sensor 11 to the 11-20 pull, weighings under its board's physical_state.mass). Reads each sensor's
raw history CSV (msv4_experimental_moisture.history_csv).

    python MSV4/research/moisture/msv4_rc_tempco_scale.py
"""
from __future__ import annotations

import math
import sys
from datetime import datetime
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_experimental_moisture as reading
import msv4_moisture_competition as comp
import msv4_tempco_check as tempco
import msv4_watering_model as wm

GRID = (0.0, 0.012, 0.02, 0.03, 0.033)
MIN_PER_CYCLE = 5
POTS = {
    10: ("Alocasia", None),
    11: ("Begonia", datetime.fromisoformat("2026-11-20T11:00:00-08:00")),  # the half-pull ends that run
}


def soil_c(row: dict) -> float | None:
    s = comp._soil(row)
    return s[0] if s and s[0] and s[0] > 0 else None


SIGNALS = {
    "ln R": lambda r: math.log(r["rsoil"]) if r["rsoil"] else None,
    "-ln C": lambda r: -math.log(soil_c(r)) if soil_c(r) else None,
    "ln(R/C)": lambda r: math.log(r["rsoil"] / soil_c(r)) if r["rsoil"] and soil_c(r) else None,
}


def pot_pairs(sensor: int, end: datetime | None):
    rows = [r for r in reading.load(reading.history_csv(sensor), None)
            if r["coupled"] is not None and not r["open"] and r["tip"] is not None and (end is None or r["time"] < end)]
    if sensor == 10:
        weighings, waterings = comp.load_pot(10)
    else:
        w, waterings = wm.pot_truth(sensor)
        weighings = [dict(x, saucer=False, excluded=False) for x in w]
    merged = comp.merge_repeats(weighings, waterings)
    pairs = [p for p in comp.pair(rows, merged, waterings)
             if not p["excluded"] and p["saucer"] is False and len(p["rows"]) >= comp.MIN_PAIR_READINGS]
    return pairs, waterings, len(weighings)


def main() -> None:
    for sensor, (name, end) in POTS.items():
        pairs, waterings, n_weigh = pot_pairs(sensor, end)
        print(f"{name} (sensor {sensor}): {n_weigh} weighings")
        for label, value in SIGNALS.items():
            iv = tempco.intervals(pairs, waterings, value)
            # Main figure: cycles with at least MIN_PER_CYCLE intervals (the Alocasia's cycles 1-2, the
            # 10-27 check's set). Later Alocasia cycles have few intervals and the 10-30/11-10 offset steps.
            for scope, cycles in (("cycles >= %d intervals" % MIN_PER_CYCLE, [c for c, v in iv.items() if len(v) >= MIN_PER_CYCLE]),
                                  ("all cycles", [c for c, v in iv.items() if len(v)])):
                if not cycles:
                    continue
                both = np.vstack([iv[c] for c in cycles])
                _, k, se = tempco.scale_fit(both)
                # scale_fit's k is the signal's change per C; the correction that cancels it is -k
                miss = " / ".join(f"{tempco.interval_miss(both, -g):.1f}" for g in GRID)
                print(f"  {label:8s} {scope:22s} {-k * 100:+.2f} +/- {se * 100:.2f} %/C, {len(both):2d} intervals;"
                      f" miss (g) at {'/'.join(str(g) for g in GRID)}: {miss}")


if __name__ == "__main__":
    main()
