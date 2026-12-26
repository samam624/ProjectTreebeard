#!/usr/bin/env python3
"""Are Rsoil, Cd, Cm and the fit residual one curve? (maintainer question 2026-12-15)

For each sensor over a window: correlation of levels, correlation of wake-to-wake differences (the
fit's own trade-off shows there), and a least-squares split of each signal into a drying trend
(per hour) plus a tip-temperature term (per degree C), both as percent of the signal's mean. A
signal that is only a rescaled copy of Rsoil would have the same trend-to-temperature ratio and
R^2 ~ 1 against Rsoil alone.

  python MSV4/research/impedance/msv4_raw_signal_independence.py --sensors 10 12 --end "2026-12-16T02:00:00+00:00" --hours 24

Reads the per-sensor cache (fetch_supabase_history.py --raw --cache first).
"""
import argparse
import sys
from datetime import datetime, timedelta
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_experimental_moisture as m

KEYS = ["rsoil", "cd", "cm", "residual", "residual_of_signal", "tip"]


def report(sensor: int, start: datetime, end: datetime) -> None:
    rows = [r for r in m.load(m.history_csv(sensor), None)
            if start <= r["time"] <= end and not r["open"] and r["residual_of_signal"] is not None]
    if len(rows) < 10:
        print(f"sensor {sensor}: {len(rows)} wakes, too few")
        return
    x = {k: np.array([r[k] for r in rows], float) for k in KEYS}
    t = np.array([(r["time"] - start).total_seconds() / 3600 for r in rows])
    print(f"\nsensor {sensor}: {len(rows)} wakes {rows[0]['time']:%m-%d %H:%M} to {rows[-1]['time']:%m-%d %H:%M}, "
          f"tip {x['tip'].min():.2f}-{x['tip'].max():.2f} C")
    print("  level correlation r      " + " ".join(f"{k[:8]:>9}" for k in KEYS[:5]))
    for a in KEYS:
        print(f"  {a:>22} " + " ".join(f"{np.corrcoef(x[a], x[b])[0, 1]:9.2f}" for b in KEYS[:5]))
    print("  wake-to-wake difference r " + " ".join(f"{k[:8]:>9}" for k in KEYS[:5]))
    d = {k: np.diff(x[k]) for k in KEYS}
    for a in KEYS[:5]:
        print(f"  {a:>22} " + " ".join(f"{np.corrcoef(d[a], d[b])[0, 1]:9.2f}" for b in KEYS[:5]))
    design = np.c_[np.ones_like(t), t, x["tip"]]
    only_r = np.c_[np.ones_like(t), x["rsoil"]]
    print("  signal: drying trend %/h, temperature %/C, hours-of-drying per C, R2(trend+tip), R2(Rsoil alone)")
    for k in KEYS[:5]:
        y = x[k]
        c, *_ = np.linalg.lstsq(design, y, rcond=None)
        r2 = 1 - (y - design @ c).var() / y.var()
        c2, *_ = np.linalg.lstsq(only_r, y, rcond=None)
        r2r = 1 - (y - only_r @ c2).var() / y.var()
        mean = y.mean()
        print(f"  {k:>22}: {100 * c[1] / mean:+7.3f} %/h {100 * c[2] / mean:+7.2f} %/C "
              f"{c[2] / c[1]:+7.2f} h/C  R2 {r2:.2f}  R2(Rsoil) {r2r:.2f}")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--sensors", type=int, nargs="+", default=[10, 11, 12])
    p.add_argument("--end", type=datetime.fromisoformat, required=True)
    p.add_argument("--hours", type=float, default=24.0)
    a = p.parse_args()
    for s in a.sensors:
        report(s, a.end - timedelta(hours=a.hours), a.end)


if __name__ == "__main__":
    main()
