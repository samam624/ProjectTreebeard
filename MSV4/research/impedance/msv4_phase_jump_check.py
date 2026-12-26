"""Find the fixed-size jumps in stored MSV4 sweeps and the single chopper phase that explains them.

Record: MSV4/docs/MSV4_AIR_CM_SPIKES_2026-12-13.md

    python MSV4/research/impedance/msv4_phase_jump_check.py --sensors 11 12 14 --since-hours 1700

Consecutive sweeps from msv4_raw_sweeps are differenced. A jump is a step at one frequency while
the median frequency stays still. For each chopper phase i in turn, a fixed error ds in that
phase's SENSE reading and dd in its DRV reading predict dH = (ds - H*dd) * exp(-j*theta_i) / X1(DRV),
and the phase with the smallest leftover is reported. Phases i and i + M/2 cannot be told apart
from a sweep: the same error with the opposite sign gives the same dH. Needs per-phase readings.
"""
from __future__ import annotations

import argparse

import numpy as np

import msv4_chopper_load_fit as load
import msv4_cloud_sweeps as cloud_sweeps

Q12 = 2048
VDD_MV = 3300.0                 # nominal, only scales the mV columns
QUIET_Q12 = 1.5                 # the median frequency must move less than this
STEP_Q12 = (10.0, 24.0)         # one bad orientation of the two averaged; a double one is larger
ANGLE_DEG = (95.0, 160.0)       # the family seen on boards 2, 3 and 5


def drive_fundamental(n: int, m: int) -> complex:
    total = 0j
    for i in range(m):
        k = i * n // m
        overlap = sum(1 for t in range(n) if (t - k) % n >= n // 2 and t < n // 2) / n
        total += overlap * np.exp(-2j * np.pi * i / m)
    return total


def jumps(h: np.ndarray, point: int) -> tuple[np.ndarray, np.ndarray, int]:
    """(dH of one orientation, H at the jump, sweep pairs) at one frequency."""
    step, mid = np.diff(h, axis=0), (h[1:] + h[:-1]) / 2
    size = abs(step[:, point]) * Q12
    keep = (np.median(abs(step), axis=1) * Q12 < QUIET_Q12) & (size >= STEP_Q12[0]) & (size < STEP_Q12[1])
    d = step[keep, point]
    d = np.where(d.imag < 0, -d, d)      # onset and recovery are the same jump
    angle = np.degrees(np.angle(d))
    family = (angle > ANGLE_DEG[0]) & (angle < ANGLE_DEG[1])
    return d[family] * 2, mid[keep, point][family], len(step)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sensors", type=int, nargs="+", default=[11, 12, 14])
    parser.add_argument("--since-hours", type=float, default=1700)
    args = parser.parse_args()
    sweeps = {s: np.array([cloud_sweeps.decode_hex(r["sweep_hex"]) for r in cloud_sweeps.fetch(s, args.since_hours)])
              for s in args.sensors}
    sweeps = {s: h for s, h in sweeps.items() if len(h) > 1}
    for point, n in enumerate(load.SPEC_N):
        m, parts = load.spec_phases(n), [jumps(h, point) for h in sweeps.values()]
        if not parts:
            break
        d, at = np.concatenate([p[0] for p in parts]), np.concatenate([p[1] for p in parts])
        pairs = sum(p[2] for p in parts)
        print(f"N={n:2d} {16000 / n:6.0f} kHz M={m:2d}: {len(d)} jumps in {pairs} sweep pairs", end="")
        if len(d) < 50:
            print()
            continue
        found = []
        for i in range(m):
            e = np.exp(-2j * np.pi * i / m) / drive_fundamental(n, m)
            a = np.r_[np.c_[np.full(len(at), e.real), (-at * e).real], np.c_[np.full(len(at), e.imag), (-at * e).imag]]
            y = np.r_[d.real, d.imag]
            x = np.linalg.lstsq(a, y, rcond=None)[0]
            found.append((np.sqrt(np.mean((y - a @ x) ** 2)) * Q12, i, x * VDD_MV))
        raw = np.sqrt(np.mean(np.r_[d.real, d.imag] ** 2)) * Q12
        found.sort(key=lambda f: f[0])
        print(f", size {raw:.1f}/2048; best phases "
              + "; ".join(f"i={i} leaves {r:.1f} (SENSE {v[0]:+.0f} mV, DRV {v[1]:+.0f} mV)" for r, i, v in found[:3]))


if __name__ == "__main__":
    main()
