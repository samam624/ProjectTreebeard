"""Regression test for the MSV4 `spectrum` fit, and the evidence for dropping Cs.

Tests the Python copy of the firmware's fit (`research/common/msv4_spectrum_fit.py`, from `specNodeH` /
`specModel` / `specFit` in `MSV4_Probe_Bringup_BLE.ino`) so a change to the estimator can be judged
before it is flashed. A bootloader-free app reflash is cheap, but a wrong estimator is silent -- it
returns plausible numbers -- so this exists to keep that from happening.

The question it was written to answer (2026-09-23): `Cs` (soil permittivity) is documented as
NOT identifiable below 4 MHz in moist soil, so should the firmware stop fitting it and report
conductance only? The trap is that an unidentifiable free parameter can still be doing useful
work -- soaking up model error that would otherwise land on `Rsoil`, the number that matters.
Removing it is only safe if `Rsoil` does not get worse.

Two stages, because the repo rule is to self-test an estimator on synthetic input before
trusting it:

  `lumped`  (instant)  -- truth generated from the same lumped model the fit assumes, so the
                          fit SHOULD recover the parameters exactly. Verifies the replica, then
                          asks what forcing Cs=0 does to Rsoil when the truth really has a Cs.
  `field`   (~20 min)  -- truth generated from the 2D field solve, i.e. distributed physics the
                          lumped model cannot represent. This is the realistic case: it carries
                          the ~0.2-1 % of drive model error that makes Cs unidentifiable in the
                          first place. Needs 104 field solves up to 132 MHz (the aliasing
                          harmonics), so it is slow and runs on demand.

Run: python MSV4/tests/test_msv4_spectrum_fit.py [lumped|field|both]
"""
import sys
from pathlib import Path

import numpy as np

RESEARCH = Path(__file__).resolve().parents[1] / "research"
sys.path[:0] = [str(RESEARCH / "common"), str(RESEARCH / "impedance")]
from msv4_spectrum_fit import (CP_DEFAULT, L_PLATE_M, SPEC_N, SPEC_RS, aliased_from_callable, fit,  # noqa: E402
                               gen_lumped, identifiable, model_h, spec_phases)


def stage_identifiability():
    """The evidence for the 2026-09-23 change. Prints PASS/FAIL on each claim."""
    ns = SPEC_N
    ms = [spec_phases(n) for n in ns]
    cp = CP_DEFAULT
    p_true = np.array([671e-12, 1 / 355.0, 14.9e-12, 5e-12])
    h = gen_lumped(ns, ms, p_true, cp)

    print("=== claim 1: the 4-parameter model is degenerate ===")
    p4, r4 = fit(ns, ms, h, cp, [True] * 4, [None] * 4)
    dmag = max(abs(abs(model_h(n, m, p4, cp)) / abs(model_h(n, m, p_true, cp)) - 1)
               for n, m in zip(ns, ms))
    inv_t, inv_f = identifiable(p_true), identifiable(p4)
    dinv = max(abs(inv_f / inv_t - 1))
    print(f"  truth  Rsoil {1/p_true[1]:7.1f}  Cm {p_true[0]*1e12:6.1f} pF  "
          f"Cs {p_true[2]*1e12:7.4f} pF  Cd {p_true[3]*1e12:6.2f} pF")
    print(f"  fitted Rsoil {1/p4[1]:7.1f}  Cm {p4[0]*1e12:6.1f} pF  "
          f"Cs {p4[2]*1e12:7.4f} pF  Cd {p4[3]*1e12:6.2f} pF   (fit rms {r4:.1e})")
    print(f"  worst per-frequency |H| mismatch : {dmag*1e6:.2f} ppm")
    print(f"  worst identifiable-combo mismatch: {dinv*100:.6f} %")
    ok1 = dmag < 1e-6 and abs(1 / p4[1] - 355.0) / 355.0 > 0.01
    print(f"  -> {'PASS' if ok1 else 'FAIL'}: different parameters, indistinguishable data, "
          f"Rsoil off by {(1/p4[1])/355*100-100:+.1f}%\n")

    print("=== claim 2: dropping Cs makes Rsoil seed-stable ===")
    seeds = [(500, 1e-3, 20, 5), (300, 1e-3, 5, 2), (900, 1e-3, 40, 30), (700, 1e-2, 10, 8)]
    r4s, r3s = [], []
    for cm0, g0, cs0, cd0 in seeds:
        a, _ = fit(ns, ms, h, cp, [True] * 4, [cm0 * 1e-12, g0, cs0 * 1e-12, cd0 * 1e-12])
        b, _ = fit(ns, ms, h, cp, [True, True, False, True], [cm0 * 1e-12, g0, 0.0, cd0 * 1e-12])
        r4s.append(1 / a[1])
        r3s.append(1 / b[1])
    sp4 = (max(r4s) - min(r4s)) / np.mean(r4s) * 100
    sp3 = (max(r3s) - min(r3s)) / np.mean(r3s) * 100
    print(f"  4-param Rsoil across seeds: {' '.join(f'{v:7.1f}' for v in r4s)}  spread {sp4:.3f}%")
    print(f"  3-param Rsoil across seeds: {' '.join(f'{v:7.1f}' for v in r3s)}  spread {sp3:.3f}%")
    ok2 = sp3 < 0.01 and sp3 < sp4
    print(f"  -> {'PASS' if ok2 else 'FAIL'}: shipped 3-param fit is reproducible\n")
    return ok1 and ok2


def report(tag, p, rms, base=None):
    cm, gs, cs, cd = p
    line = (f"  {tag:22s} Rsoil {1/gs:8.1f} ohm  Cm {cm*1e12:7.1f} pF  "
            f"Cs {cs*1e12:6.2f} pF  Cd {cd*1e12:5.2f} pF  rms {rms:.2e}")
    if base is not None:
        line += f"   dRsoil {(1/gs)/(1/base[1])*100-100:+6.2f}%"
    print(line)


# --- stage 1: lumped truth ----------------------------------------------------------------
def stage_lumped():
    ns = SPEC_N
    ms = [spec_phases(n) for n in ns]
    cp = CP_DEFAULT
    # Truth taken from the 2026-09-19 field-solve validation, moist soil (er 15, 0.02 S/m).
    p_true = np.array([671e-12, 1.0 / 355.0, 14.9e-12, 5e-12])

    print("=== stage 1: truth generated from the lumped model itself ===")
    print(f"  truth                  Rsoil {355:8.1f} ohm  Cm {671:7.1f} pF  Cs {14.9:6.2f} pF")
    h = gen_lumped(ns, ms, p_true, cp)

    p4, r4 = fit(ns, ms, h, cp, [True, True, True, True], [None] * 4)
    report("4-param (current)", p4, r4)
    p3, r3 = fit(ns, ms, h, cp, [True, True, False, True], [None, None, 0.0, None])
    report("3-param (Cs=0)", p3, r3, base=p_true)
    print("  ^ no noise: the 4-param fit must recover truth. The 3-param row is the BIAS that")
    print("    forcing Cs=0 introduces when the soil really does have a permittivity term.\n")

    # Now with realistic model error. The field solve measured lumped-model error at
    # ~0.2-1 % of drive; emulate the low end as correlated (not white) error so it cannot
    # simply average out, which is the pessimistic and realistic case.
    print("=== stage 1b: same, plus 0.2% of drive correlated model error ===")
    rng = np.random.default_rng(7)
    for trial_err in (0.002, 0.005, 0.01):
        d4, d3 = [], []
        for _ in range(12):
            drift = rng.normal(0, trial_err) + 1j * rng.normal(0, trial_err)
            tilt = rng.normal(0, trial_err)
            hn = [hv + drift + tilt * (i / len(h)) for i, hv in enumerate(h)]
            a, _ = fit(ns, ms, hn, cp, [True, True, True, True], [None] * 4)
            b, _ = fit(ns, ms, hn, cp, [True, True, False, True], [None, None, 0.0, None])
            if a is not None:
                d4.append((1 / a[1]) / 355.0 * 100 - 100)
            if b is not None:
                d3.append((1 / b[1]) / 355.0 * 100 - 100)
        print(f"  err {trial_err*100:4.1f}% of drive | Rsoil error, 4-param: "
              f"{np.mean(d4):+6.2f}% +/- {np.std(d4):4.2f}   "
              f"3-param: {np.mean(d3):+6.2f}% +/- {np.std(d3):4.2f}")
    print("  ^ if the 3-param spread is no worse, Cs is not protecting Rsoil and can go.\n")


# --- stage 2: field-solve truth ------------------------------------------------------------
def stage_field():
    from msv4_electrode_fieldsolve import solve

    MSV4 = dict(conductors=[(-7.087, -2.3625, 1.0), (2.3625, 7.087, 0.0),
                            (-8.745, -8.123, 0.0), (8.123, 8.745, 0.0)],
                half_width=9.0, faces='both')
    ns = SPEC_N
    ms = [spec_phases(n) for n in ns]
    cp = CP_DEFAULT

    cache = {}

    def h_of_w(w, soil, gap):
        key = (round(w, 3), soil, gap)
        if key not in cache:
            y = solve(t=1.6, tm=0.02, f=w / (2 * np.pi), soil=soil, air_gap=gap, **MSV4)[0]
            ye = y * L_PLATE_M
            cache[key] = 1.0 / (1.0 + SPEC_RS * (ye + 1j * w * cp))
        return cache[key]

    conditions = [
        ("baseline  (er 15, 0.020)", (15.0, 0.020), 0.0),
        ("er +10%   (er 16.5)     ", (16.5, 0.020), 0.0),
        ("sigma +10% (0.022)      ", (15.0, 0.022), 0.0),
        ("5 um air gap            ", (15.0, 0.020), 0.005),
    ]
    print("=== stage 2: truth generated from the 2D field solve (distributed physics) ===")
    base4 = base3 = None
    for label, soil, gap in conditions:
        h = [aliased_from_callable(n, m, lambda w, s=soil, g=gap: h_of_w(w, s, g))
             for n, m in zip(ns, ms)]
        p4, r4 = fit(ns, ms, h, cp, [True, True, True, True], [None] * 4)
        p3, r3 = fit(ns, ms, h, cp, [True, True, False, True], [None, None, 0.0, None])
        print(f"\n{label}")
        report("4-param (current)", p4, r4, base=base4)
        report("3-param (Cs=0)", p3, r3, base=base3)
        if base4 is None:
            base4, base3 = p4, p3
    print("\n  Read the dRsoil column: Rsoil MUST move with sigma and MUST NOT move with er.")
    print("  Cm must collapse on the gap row. Whichever fit does that is the one to ship.")


if __name__ == '__main__':
    which = sys.argv[1] if len(sys.argv) > 1 else 'ident'
    if which in ('ident', 'lumped', 'both'):
        ok = stage_identifiability()
    if which in ('lumped', 'both'):
        stage_lumped()
    if which in ('field', 'both'):
        stage_field()
    if which in ('ident', 'lumped', 'both') and not ok:
        sys.exit(1)
