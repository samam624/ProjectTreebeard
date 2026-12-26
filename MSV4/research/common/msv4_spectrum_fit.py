"""The firmware's `spectrum` fit in Python: `specPhases`, `specNodeH`, `specModel` and `specFit` from
`MSV4_Probe_Bringup_BLE.ino`. Imported by the sweep and figure scripts; MSV4/tests/test_msv4_spectrum_fit.py
checks it and holds the evidence for fitting without Cs. Change the firmware's fit, change this file.
"""
import numpy as np
from scipy.optimize import least_squares

# --- constants mirrored from the firmware -------------------------------------------------
FE_CLOCK_HZ = 16_000_000
SPEC_RS = 1000.0                                  # R15
SPEC_N = [64, 48, 32, 24, 16, 12, 8, 6, 4]        # 250 kHz .. 4 MHz
CP_DEFAULT = 12e-12
L_PLATE_M = 0.0811


def spec_phases(n):
    """Firmware `specPhases`: largest usable phase count that divides n."""
    for m in (16, 12, 8, 6, 4):
        if m <= n and n % m == 0:
            return m
    return 0


def harmonics(n, m):
    """The (h, weight) pairs the firmware's `specModel` sums over. h<0 means conjugated."""
    out = []
    for k in range(-8, 9):
        h = 1 + k * m
        if h % 2 == 0 or h == 0 or h > 63 or h < -63:
            continue
        out.append((h, 1.0 / (h * h)))
    return out


def node_h(w, p, cp):
    """Firmware `specNodeH`. p = [Cm, Gs, Cs, Cd]. Divider transfer at the SENSE node."""
    cm, gs, cs, cd = p
    zm = 1.0 / (1j * w * cm)
    ys = gs + 1j * w * cs
    ye = 1j * w * cd + 1.0 / (zm + 1.0 / ys)
    return 1.0 / (1.0 + SPEC_RS * (ye + 1j * w * cp))


def model_h(n, m, p, cp):
    """Firmware `specModel`: aliased bin-1 for a square-wave drive sampled at m phases."""
    w1 = 2.0 * np.pi * FE_CLOCK_HZ / n
    num, den = 0j, 0.0
    for h, wt in harmonics(n, m):
        hv = node_h(w1 * abs(h), p, cp)
        if h < 0:
            hv = np.conj(hv)
        num += wt * hv
        den += wt
    return num / den


def aliased_from_callable(n, m, h_of_w):
    """Same aliasing sum, but H(w) comes from an arbitrary source (e.g. the field solve)."""
    w1 = 2.0 * np.pi * FE_CLOCK_HZ / n
    num, den = 0j, 0.0
    for h, wt in harmonics(n, m):
        hv = h_of_w(w1 * abs(h))
        if h < 0:
            hv = np.conj(hv)
        num += wt * hv
        den += wt
    return num / den


# --- the fit ------------------------------------------------------------------------------
# Mirrors the firmware: log-space parameters (keeps them positive, makes decades comparable)
# and a multi-start over Gs across four decades, keeping the best residual. The optimiser is
# scipy's trust-region LM rather than the firmware's hand-rolled one; for an A/B between two
# parameter sets that is the fairer comparison, since both sides get the same solver.
G_STARTS = (1e-5, 1e-4, 1e-3, 1e-2)

# Bounds exist because an unbounded log-space search walks a parameter to zero and the model
# divides by it. Wide enough to never bind on a real solution.
P_LO = np.array([1e-15, 1e-9, 1e-18, 1e-15])
P_HI = np.array([1e-6, 1e1, 1e-6, 1e-6])


def _unpack(lx, p0, free_idx):
    p = p0.copy()
    p[free_idx] = np.clip(np.exp(np.clip(lx, -60.0, 10.0)), P_LO[free_idx], P_HI[free_idx])
    return p


def fit(ns, ms, hmeas, cp, free_mask, p_fixed):
    """Returns (params, rms). free_mask selects which of [Cm, Gs, Cs, Cd] are fitted."""
    free_idx = [i for i, f in enumerate(free_mask) if f]
    best, best_rms = None, np.inf
    for g0 in G_STARTS:
        p0 = np.array([500e-12, g0, 20e-12, 5e-12])
        for i, v in enumerate(p_fixed):
            if v is not None:
                p0[i] = max(v, P_LO[i])

        def resid(lx, p0=p0):
            p = _unpack(lx, p0, free_idx)
            r = []
            for n, m, hm in zip(ns, ms, hmeas):
                d = model_h(n, m, p, cp) - hm
                r += [d.real, d.imag]
            return np.array(r)

        try:
            x0 = np.log(np.clip(p0[free_idx], P_LO[free_idx], P_HI[free_idx]))
            sol = least_squares(resid, x0, method='lm', max_nfev=8000)
        except Exception:
            continue
        rms = float(np.sqrt(np.mean(sol.fun ** 2)))
        if rms < best_rms:
            best, best_rms = _unpack(sol.x, p0, free_idx), rms
    return best, best_rms


def gen_lumped(ns, ms, p_true, cp):
    return [model_h(n, m, p_true, cp) for n, m in zip(ns, ms)]


def identifiable(p):
    """The three combinations a sweep can actually observe.

    Ye(s) = s*[Gs(Cd+Cm) + s(CdCs+CdCm+CmCs)] / [Gs + s(Cs+Cm)], s = jw. Dividing numerator
    and denominator by Gs leaves three coefficients, so a 4-parameter fit is one degree of
    freedom short of determined and a 3-parameter one (Cs=0) is exactly determined.
    """
    cm, gs, cs, cd = p
    return np.array([cd + cm, (cd * cs + cd * cm + cm * cs) / gs, (cs + cm) / gs])
