#!/usr/bin/env python3
"""Animated GIFs for the MSV4 lock-in slides: window -> readings -> arrows -> the whole sweep.

Three animations, in the order a talk needs them, built the way the "Sweep to Circuit" explainer
built them (one idea per step, nothing on screen rescales between steps):

  window   The half-cycle chopper window slides across the 1 MHz DRIVE square wave while the
           filter average it produces traces out the DRV_OUT triangle underneath. Timing model
           for an ideal 0-3.3 V drive (same convention as msv4_chopper_figure.py: at phase theta
           the filter listens during [theta + 180, theta + 360) degrees).
  iq       Board 4's measured open-reference `sweep 16` at 1 MHz (11-22 02:18 UTC,
           data/sensor_logs/msv4_board4_final_2026-11-21/board4_final.txt): the 16 readings per
           channel, the firmware's fitted sine (P + I cos theta + Q sin theta), the two arrows
           (I - jQ, the firmware's sum X = sum V e^-j theta), then both turned so DRIVE points
           right. Gain 604.17 / 664.58 = 0.909, SENSE 17.7 degrees behind.
  sweep    The same measurement repeated at all eight frequencies, for sensor 11's sweep of
           2026-10-27 19:27 UTC (12:27 PDT, data/sensor_logs/cache/sensor11_sweep_fits.csv),
           each frequency dropping one gain and one phase point onto the Bode plots, then the
           lumped circuit fitted to that sweep. The gain/phase points and arrows are MEASURED.
           The per-window readings shown at each frequency are MODELLED from the fitted circuit
           (the probe does not send its window readings), and the slide says so.

    python MSV4/research/figures/msv4_slide_animations.py --out-dir MSV4/docs/figures
"""
from __future__ import annotations

import argparse
import csv
import io
import math
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker
import numpy as np
from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_raw_sweep_models as models

REPO = Path(__file__).resolve().parents[3]

# Deck palette (MSV4 Soil Moisture Sensing - Fall 2026 deck): navy titles, teal subheads.
NAVY = "#0D3150"
BODY = "#23394A"
MUTED = "#496171"
GRID = "#E2E7ED"
DRIVE = "#B07A00"       # gold = DRIVE, as slide 8 says
SENSE = "#007A8A"       # teal = SENSE
FIT = "#2A6FB8"         # the fitted circuit is blue on the next slides
WINDOW = "#0D3150"
plt.rcParams.update({"font.family": "Arial", "axes.unicode_minus": True})

# ---- data -------------------------------------------------------------------------------------
# Board 4, swap open, `sweep 16` at 1 MHz (board4_final.txt lines 440-471).
B4_SENSE = [108.11, 144.14, 283.89, 462.30, 653.91, 849.90, 1047.66, 1246.29,
            1423.83, 1386.04, 1240.14, 1061.72, 871.00, 675.88, 478.12, 279.49]
B4_DRIVE = [45.70, 249.61, 454.39, 660.94, 867.48, 1070.51, 1276.17, 1482.71,
            1578.52, 1374.61, 1168.95, 963.28, 757.62, 552.83, 346.29, 140.62]
B4_FIT = {"sense": (763.28, -591.39, -123.60), "drive": (811.89, -661.09, 68.02)}   # P, I, Q mV

FE_CLOCK = 16e6
PROBE_N = (64, 48, 32, 24, 16, 12, 8, 6)
PHASES = (16, 16, 16, 12, 16, 12, 8, 6)
FREQ = tuple(FE_CLOCK / n for n in PROBE_N)
SWEEP_TIME = "2026-10-27 19:27:00.472+00"   # before the Begonia was watered
WET_TIME = "2026-10-28 21:27:02.392+00"     # the next day, drying
RS, CP = 3300.0, 8.75e-12                  # sensor 11 / board 2 (msv4_cloud_sweeps.py command line)
CD0 = 13.71e-12                            # board 2's air Cd, the --cd0 those fits were run with


def load_sweep(path: Path, when: str = SWEEP_TIME):
    """Measured H and the lumped fit. The CSV's lumped_mask_pf is msv4_raw_sweep_models.derived()'s
    "mask C" = Cm + Cd - Cd0, not Cm, so Cm is recovered here (10-28: 253.6 -> 227.9 pF, which
    reproduces the stored 1.87 % residual exactly)."""
    with path.open(newline="") as fh:
        for row in csv.DictReader(fh):
            if row["observed_at"] == when:
                h = np.array([complex(float(row[f"re{k}"]), float(row[f"im{k}"])) for k in range(8)])
                cd = float(row["lumped_cd_pf"]) * 1e-12
                lump = {"Cm": float(row["lumped_mask_pf"]) * 1e-12 - cd + CD0, "R": float(row["lumped_r_ohm"]),
                        "Cd": cd, "rms": float(row["lumped_rms"])}
                return h, lump
    raise SystemExit(f"sweep {when} not in {path}")


def lumped_prediction(lump):
    """The fitted circuit as the probe measures it: H at the 8 sweep points, harmonics folded."""
    ye = lambda w: 1j * w * lump["Cd"] + 1.0 / (lump["R"] + 1.0 / (1j * w * lump["Cm"]))  # noqa: E731
    pred = models.predict(np.array(PROBE_N), np.array(PHASES), ye, RS, CP)
    return pred


def h_model(f, p):
    w = 2 * np.pi * np.asarray(f, dtype=float)
    y = 1j * w * (p["Cd"] + CP) + 1.0 / (p["R"] + 1.0 / (1j * w * p["Cm"]))
    return 1.0 / (1.0 + RS * y)


def window_readings(f, p, m, vdd=3.3, samples=1440, harmonics=255):
    """Filter averages (mV) at m window positions for DRIVE and SENSE, square-wave drive."""
    t = np.arange(samples) / samples
    drv = np.where(t < 0.5, vdd, 0.0)
    node = np.full(samples, vdd / 2)
    for h in range(1, harmonics + 1, 2):
        hh = h_model(f * h, p)
        node += (2 * vdd / (np.pi * h)) * abs(hh) * np.sin(2 * np.pi * h * t + np.angle(hh))
    out_d, out_s = [], []
    for k in range(m):
        start = int(round((k / m + 0.5) * samples))           # listens on [theta+180, theta+360)
        idx = (start + np.arange(samples // 2)) % samples
        out_d.append(1000 * drv[idx].sum() / samples)
        out_s.append(1000 * node[idx].sum() / samples)
    return np.array(out_d), np.array(out_s)


# ---- frame plumbing ---------------------------------------------------------------------------
class Reel:
    def __init__(self, size_px, dpi=100):
        # A higher dpi at the same pixel size makes every font, line and marker larger relative to the
        # picture: the GIFs sit on a 4:3 slide at ~200 px per inch, so 100 dpi text came out at 5-7 pt.
        self.size = size_px
        self.dpi = dpi
        self.frames: list[tuple[Image.Image, int]] = []

    def fig(self):
        return plt.figure(figsize=(self.size[0] / self.dpi, self.size[1] / self.dpi), dpi=self.dpi,
                          facecolor="white")

    def add(self, fig, ms):
        buf = io.BytesIO()
        fig.savefig(buf, format="png", dpi=self.dpi, facecolor="white")
        plt.close(fig)
        im = Image.open(buf).convert("RGB")
        if im.size != self.size:
            im = im.resize(self.size, Image.LANCZOS)
        if self.frames and ImageChops.difference(im, self.frames[-1][0]).getbbox() is None:
            self.frames[-1] = (self.frames[-1][0], self.frames[-1][1] + ms)
        else:
            self.frames.append((im, ms))

    def save(self, path: Path):
        # The finished picture opens the loop too, so a PDF/print shows the result and the loop
        # goes final-hold -> rebuild without a flash.
        frames = [self.frames[-1]] + self.frames[:-1]
        pal = [im.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
               for im, _ in frames]
        pal[0].save(path, save_all=True, append_images=pal[1:], duration=[d for _, d in frames],
                    loop=0, optimize=True, disposal=1)
        total = sum(d for _, d in frames)
        print(f"{path}  {len(frames)} frames  {total / 1000:.1f} s  {path.stat().st_size / 1e6:.2f} MB")


def _upright(deg):
    """Text angle along an arrow, flipped so it never reads upside down."""
    deg = (deg + 180) % 360 - 180
    return deg - 180 if deg > 90 else deg + 180 if deg < -90 else deg


def ease(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def style(ax, size=12):
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color("#9AA7B4")
    ax.tick_params(colors=MUTED, labelsize=size, length=4)
    ax.grid(True, color=GRID, lw=1)
    ax.set_axisbelow(True)


# ---- 1: the window sliding across DRIVE -------------------------------------------------------
def drive_average(theta_deg, vdd=3.3):
    """Ideal filter average (mV) for window position theta: the triangle 0 -> 1650 -> 0."""
    th = theta_deg % 360
    return 1000 * vdd * 0.5 * (th / 180 if th <= 180 else (360 - th) / 180)


def window_frame(reel, theta, trace_to, keep, marker=True):
    fig = reel.fig()
    top = fig.add_axes([0.075, 0.575, 0.895, 0.33])
    bot = fig.add_axes([0.075, 0.115, 0.895, 0.315])
    for ax in (top, bot):
        style(ax)
    # top: two cycles of DRIVE with the window
    t = np.linspace(0, 2, 2001)
    v = np.where((t % 1) < 0.5, 3.3, 0.0)
    s0 = ((theta % 360) / 360 + 0.5) % 1.0
    inwin = ((t - s0) % 1.0) < 0.5
    top.fill_between(t, -0.15, 3.65, where=inwin, color=WINDOW, alpha=0.08, lw=0, step="mid")
    top.fill_between(t, 0, v, where=inwin & (v > 0), color=DRIVE, alpha=0.55, lw=0, step="mid")
    top.plot(t, v, color=DRIVE, lw=2.0, drawstyle="steps-mid")
    top.set_xlim(0, 2)
    top.set_ylim(-0.15, 3.65)
    top.set_yticks([0, 3.3])
    top.set_yticklabels(["0", "3.3"])
    top.set_xticks([0, 0.5, 1, 1.5, 2])
    top.set_xticklabels(["0", "0.5", "1.0", "1.5", "2.0"])
    fig.text(0.02, 0.955, "DRIVE (V) over two cycles at 1 MHz (µs)", color=NAVY, fontsize=14, fontweight="bold",
             va="center")
    fig.text(0.97, 0.955, f"window at {theta % 360:.0f}°" if theta < 360 else "window at 0°",
             color=NAVY, fontsize=14, fontweight="bold", ha="right", va="center")
    fig.text(0.52, 0.505, "shaded: the half cycle the switch passes to the filter", color=MUTED,
             fontsize=11, ha="center", va="center")
    # bottom: average vs window position
    fig.text(0.02, 0.462, "Filter output the ADC reads (mV)", color=NAVY, fontsize=14, fontweight="bold", va="center")
    bot.set_xlim(0, 360)
    bot.set_ylim(-60, 1850)
    bot.set_xticks([0, 90, 180, 270, 360])
    bot.set_xticklabels(["0°", "90°", "180°", "270°", "360°"])
    bot.set_yticks([0, 825, 1650])
    bot.set_yticklabels(["0", "825", "1,650"])
    bot.set_xlabel("window position", color=MUTED, fontsize=11)
    if trace_to > 0:
        xs = np.linspace(0, trace_to, max(2, int(trace_to) + 1))
        bot.plot(xs, [drive_average(x) for x in xs], color=DRIVE, lw=2.4, solid_capstyle="round")
    for k in keep:
        bot.plot([k], [drive_average(k)], "o", ms=7, color=DRIVE, mec="white", mew=1.2)
    if marker:
        y = drive_average(theta)
        bot.plot([theta], [y], "o", ms=12, color=DRIVE, mec="white", mew=2, zorder=5)
        label = f"{y:,.0f} mV"
        ha = "left" if theta < 300 else "right"
        bot.annotate(label, (theta, y), xytext=(14 if ha == "left" else -14, 12), textcoords="offset points",
                     ha=ha, va="bottom", fontsize=14, fontweight="bold", color=NAVY,
                     bbox=dict(boxstyle="round,pad=0.25", fc="white", ec="none", alpha=0.9))
    return fig


def make_window(path: Path):
    reel = Reel((1175, 870), dpi=150)
    pauses = {0: 1500, 90: 1500, 180: 1500, 270: 800}
    keep: list[int] = []
    for theta in range(0, 361, 5):
        if theta in pauses or theta == 360:
            keep.append(theta % 360 if theta < 360 else 360)
        reel.add(window_frame(reel, theta, theta, keep), pauses.get(theta, 70))
    reel.add(window_frame(reel, 360, 360, keep, marker=False), 2600)
    reel.save(path)


# ---- 2: 16 readings -> two sines -> two arrows -> gain and phase ------------------------------
def iq_frame(reel, n_dots, sine_frac, arrow_frac, rot_frac, show_ratio, caption):
    fig = reel.fig()
    left = fig.add_axes([0.07, 0.12, 0.475, 0.70])
    right = fig.add_axes([0.575, 0.12, 0.415, 0.76])
    style(left)
    fig.text(0.03, 0.945, caption[0], color="white", fontsize=13, fontweight="bold", ha="center", va="center",
             bbox=dict(boxstyle="circle,pad=0.3", fc=NAVY, ec="none"))
    fig.text(0.052, 0.945, caption[1], color=NAVY, fontsize=15, fontweight="bold", va="center")
    fig.text(0.02, 0.865, "mV", color=MUTED, fontsize=11, va="center")
    th = np.arange(16) * 22.5
    left.set_xlim(-8, 368)
    left.set_ylim(0, 1800)
    left.set_xticks([0, 90, 180, 270, 360])
    left.set_xticklabels(["0°", "90°", "180°", "270°", "360°"])
    left.set_yticks([0, 450, 900, 1350, 1800])
    left.set_yticklabels(["0", "450", "900", "1,350", "1,800"])
    left.set_xlabel("window position", color=MUTED, fontsize=11)
    if 0 < n_dots < 16:
        left.axvline(th[n_dots - 1], color=MUTED, lw=1.2, ls=":")
    for vals, col in ((B4_DRIVE, DRIVE), (B4_SENSE, SENSE)):
        left.plot(th[:n_dots], vals[:n_dots], "o", ms=8, color=col, mec="white", mew=1.1, zorder=4)
    if sine_frac > 0:
        x = np.linspace(0, 360 * sine_frac, 300)
        for key, col in (("drive", DRIVE), ("sense", SENSE)):
            p, i, q = B4_FIT[key]
            left.plot(x, p + i * np.cos(np.radians(x)) + q * np.sin(np.radians(x)), color=col, lw=2.6, ls="--")
    if n_dots >= 16:
        left.text(22, 1050, "DRIVE", color=DRIVE, fontsize=13, fontweight="bold")
        left.text(132, 560, "SENSE", color=SENSE, fontsize=13, fontweight="bold")
    # arrow plane: z = I - jQ (the firmware's sum), fixed 800 mV scale throughout
    right.set_xlim(-800, 800)
    right.set_ylim(-800, 800)
    right.set_aspect("equal")
    right.axis("off")
    ring = np.linspace(0, 2 * np.pi, 361)
    right.plot(700 * np.cos(ring), 700 * np.sin(ring), color=GRID, lw=1.4)
    right.plot([-780, 780], [0, 0], color="#B8C2CC", lw=1.2)
    right.plot([0, 0], [-780, 780], color="#B8C2CC", lw=1.2)
    right.text(790, 30, "Re", color=MUTED, fontsize=11, ha="right")
    right.text(25, 740, "Im", color=MUTED, fontsize=11)
    zd = complex(B4_FIT["drive"][1], -B4_FIT["drive"][2])
    zs = complex(B4_FIT["sense"][1], -B4_FIT["sense"][2])
    turn = np.exp(-1j * np.angle(zd) * ease(rot_frac))
    if arrow_frac > 0:
        a = ease(arrow_frac)
        for z, col, name in ((zd, DRIVE, "DRIVE"), (zs, SENSE, "SENSE")):
            zz = z * a * turn
            right.annotate("", xy=(zz.real, zz.imag), xytext=(0, 0),
                           arrowprops=dict(arrowstyle="-|>,head_width=0.5,head_length=1.0", color=col, lw=2.8,
                                           shrinkA=0, shrinkB=0))
            if a > 0.98:
                u = zz / abs(zz)
                side = 1j if name == "DRIVE" else -1j        # DRIVE sits counter-clockwise of SENSE
                at = 0.58 * zz + side * u * 62
                right.text(at.real, at.imag, f"{name}  {abs(z):.0f} mV", color=col, fontsize=12,
                           fontweight="bold", ha="center", va="center",
                           rotation=_upright(np.degrees(np.angle(zz))), rotation_mode="anchor",
                           bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="none", alpha=0.85))
    if show_ratio:
        ang = np.degrees(np.angle(zs / zd))
        arc = np.radians(np.linspace(0, ang, 40))
        right.plot(230 * np.cos(arc), 230 * np.sin(arc), color=NAVY, lw=2)
        fig.text(0.78, 0.075, f"gain {abs(zs):.2f} / {abs(zd):.2f} = {abs(zs) / abs(zd):.3f}     "
                 f"SENSE {abs(ang):.1f}° behind", color=NAVY, fontsize=13, fontweight="bold", ha="center",
                 va="center")
    return fig


def make_iq(path: Path):
    reel = Reel((1440, 845), dpi=145)
    c1 = ("1", "Read both channels at 16 window positions")
    c2 = ("2", "Fit one sine to each channel's 16 readings")
    c3 = ("3", "Each sine is an arrow: length = size, angle = timing")
    c4 = ("4", "Turn both together until DRIVE points right")
    c5 = ("5", "SENSE ÷ DRIVE: one gain and one phase at 1 MHz")
    reel.add(iq_frame(reel, 0, 0, 0, 0, False, c1), 700)
    for n in range(1, 17):
        reel.add(iq_frame(reel, n, 0, 0, 0, False, c1), 260 if n < 16 else 1100)
    for k in range(1, 13):
        reel.add(iq_frame(reel, 16, k / 12, 0, 0, False, c2), 70 if k < 12 else 1400)
    for k in range(1, 11):
        reel.add(iq_frame(reel, 16, 1, k / 10, 0, False, c3), 60 if k < 10 else 1800)
    for k in range(1, 23):
        reel.add(iq_frame(reel, 16, 1, 1, k / 22, False, c4), 60 if k < 22 else 900)
    reel.add(iq_frame(reel, 16, 1, 1, 1, True, c5), 3800)
    reel.save(path)


# ---- 3: the same measurement at every frequency -----------------------------------------------
def _partial(z, frac):
    """The first `frac` of the polyline through the points z, cut part-way along a segment."""
    z = np.asarray(z, dtype=complex)
    x = frac * (len(z) - 1)
    k = int(math.floor(x))
    if k >= len(z) - 1:
        return z
    return np.append(z[: k + 1], z[k] + (z[k + 1] - z[k]) * (x - k))


def fmt_f(f):
    return f"{f / 1e6:.2f} MHz".replace(".00 ", " ") if f >= 1e6 else f"{f / 1e3:.0f} kHz"


def sweep_frame(reel, h, pred, model_reads, k_now, n_dots, arrow_frac, done_pts, fit_frac, caption,
                highlight=True):
    fig = reel.fig()
    W, H = reel.size
    rd = fig.add_axes([0.06, 0.555, 0.36, 0.285])
    ph = fig.add_axes([0.03, 0.02, 0.42, 0.40])
    g_ax = fig.add_axes([0.555, 0.555, 0.425, 0.285])
    p_ax = fig.add_axes([0.555, 0.09, 0.425, 0.33])
    for ax in (rd, g_ax, p_ax):
        style(ax, 10)
    fig.text(0.012, 0.955, caption, color=NAVY, fontsize=14, fontweight="bold", va="center")
    # window readings at this frequency (modelled)
    if k_now is not None:
        fig.text(0.012, 0.88, f"Window readings at {fmt_f(FREQ[k_now])} (mV)", color=NAVY, fontsize=11.5,
                 fontweight="bold", va="center")
    rd.set_xlim(-8, 368)
    rd.set_ylim(0, 1800)
    rd.set_xticks([0, 90, 180, 270, 360])
    rd.set_xticklabels(["0°", "90°", "180°", "270°", "360°"])
    rd.set_yticks([0, 900, 1800])
    rd.set_yticklabels(["0", "900", "1,800"])
    if k_now is not None:
        m = PHASES[k_now]
        d, s = model_reads[k_now]
        th = np.arange(m) * 360 / m
        rd.plot(th[:n_dots], d[:n_dots], "o", ms=6.5, color=DRIVE, mec="white", mew=1)
        rd.plot(th[:n_dots], s[:n_dots], "o", ms=6.5, color=SENSE, mec="white", mew=1)
    # SENSE / DRIVE arrow, DRIVE turned to point right (as at the end of the last slide)
    fig.text(0.012, 0.455, "SENSE ÷ DRIVE, with DRIVE turned to point right", color=NAVY, fontsize=11.5,
             fontweight="bold", va="center")
    ph.set_xlim(-0.08, 1.12)
    ph.set_ylim(-0.62, 0.12)
    ph.set_aspect("equal")
    ph.axis("off")
    ring = np.linspace(-np.pi / 2.6, 0.12, 100)
    ph.plot(np.cos(ring), np.sin(ring), color=GRID, lw=1.4)
    ph.plot([-0.05, 1.1], [0, 0], color="#B8C2CC", lw=1.1)
    ph.annotate("", xy=(1, 0), xytext=(0, 0), arrowprops=dict(arrowstyle="-|>,head_width=0.45,head_length=0.9",
                                                             color=DRIVE, lw=2.4, shrinkA=0, shrinkB=0))
    ph.text(1.0, 0.04, "DRIVE = 1", color=DRIVE, fontsize=10.5, fontweight="bold", ha="right")
    for j in done_pts:
        ph.plot([h[j].real], [h[j].imag], "o", ms=4.5, color=SENSE, alpha=0.45)
    if fit_frac > 0:
        mm = _partial(pred, fit_frac)
        ph.plot(mm.real, mm.imag, color=FIT, lw=2)
    if k_now is not None and arrow_frac > 0:
        prev = h[k_now - 1] if k_now > 0 else complex(1, 0)
        z = prev + (h[k_now] - prev) * ease(arrow_frac)
        ph.annotate("", xy=(z.real, z.imag), xytext=(0, 0),
                    arrowprops=dict(arrowstyle="-|>,head_width=0.45,head_length=0.9", color=SENSE, lw=2.6,
                                    shrinkA=0, shrinkB=0))
    # Bode plots build point by point
    for ax in (g_ax, p_ax):
        ax.set_xscale("log")
        ax.set_xlim(200e3, 3.3e6)
        ax.set_xticks([250e3, 500e3, 1e6, 2e6])
        ax.set_xticklabels(["250 kHz", "500 kHz", "1 MHz", "2 MHz"])
        ax.minorticks_off()
    g_ax.set_ylim(0.4, 1.0)
    g_ax.set_yticks([0.4, 0.6, 0.8, 1.0])
    fig.text(0.51, 0.88, "Gain  (SENSE ÷ DRIVE)", color=NAVY, fontsize=11.5, fontweight="bold", va="center")
    p_ax.set_ylim(-60, 0)
    p_ax.set_yticks([-60, -40, -20, 0])
    p_ax.set_yticklabels(["−60°", "−40°", "−20°", "0°"])
    fig.text(0.51, 0.455, "Phase  (SENSE behind DRIVE)", color=NAVY, fontsize=11.5, fontweight="bold", va="center")
    if fit_frac > 0:
        # The fitted circuit as the probe sees it: its prediction at the 8 sweep frequencies,
        # square-wave harmonics folded in, joined point to point (as msv4_single_rc_fit.py draws it).
        lf = _partial(np.log(np.array(FREQ)) + 0j, fit_frac).real
        mm = _partial(pred, fit_frac)
        g_ax.plot(np.exp(lf), np.abs(mm), color=FIT, lw=2.2)
        p_ax.plot(np.exp(lf), np.degrees(np.angle(mm)), color=FIT, lw=2.2)
    fs = [FREQ[j] for j in done_pts]
    g_ax.plot(fs, [abs(h[j]) for j in done_pts], "o", ms=8, color="#14181E", mec="white", mew=1.2, zorder=5)
    p_ax.plot(fs, [np.degrees(np.angle(h[j])) for j in done_pts], "o", ms=8, color="#14181E", mec="white",
              mew=1.2, zorder=5)
    if highlight and done_pts and k_now is not None and done_pts[-1] == k_now:
        j = k_now
        g_ax.plot([FREQ[j]], [abs(h[j])], "o", ms=16, mfc="none", mec=SENSE, mew=2, zorder=6)
        p_ax.plot([FREQ[j]], [np.degrees(np.angle(h[j]))], "o", ms=16, mfc="none", mec=SENSE, mew=2, zorder=6)
    if fit_frac >= 1:
        g_ax.text(3.2e6, 0.98, "fitted circuit", color=FIT, fontsize=11, fontweight="bold", ha="right", va="top")
        g_ax.text(3.2e6, 0.91, "● measured", color="#14181E", fontsize=11, ha="right", va="top")
    return fig


def make_sweep(path: Path, csv_path: Path):
    h, lump = load_sweep(csv_path)
    model_reads = [window_readings(FREQ[k], lump, PHASES[k]) for k in range(8)]
    pred = lumped_prediction(lump)
    rms = math.sqrt(np.mean(np.concatenate([(pred - h).real, (pred - h).imag]) ** 2))
    print(f"sweep {SWEEP_TIME}: 1 MHz measured |H| {abs(h[4]):.3f} {np.degrees(np.angle(h[4])):.1f} deg; "
          f"fitted circuit as measured {abs(pred[4]):.3f} {np.degrees(np.angle(pred[4])):.1f} deg; "
          f"rms {100 * rms:.2f} % (csv {100 * lump['rms']:.2f} %)")
    reel = Reel((1740, 860), dpi=165)
    done: list[int] = []
    for k in range(8):
        m = PHASES[k]
        cap = (f"{fmt_f(FREQ[k])}   ·   {m} window positions   ·   "
               f"gain {abs(h[k]):.3f}   phase {np.degrees(np.angle(h[k])):.1f}°").replace("-", "−")
        steps = 6
        for s in range(1, steps + 1):
            n = int(math.ceil(m * s / steps))
            reel.add(sweep_frame(reel, h, pred, model_reads, k, n, 0, done, 0, cap), 90)
        for s in range(1, 7):
            reel.add(sweep_frame(reel, h, pred, model_reads, k, m, s / 6, done, 0, cap), 55)
        done.append(k)
        reel.add(sweep_frame(reel, h, pred, model_reads, k, m, 1, done, 0, cap), 1100 if k in (0, 4) else 750)
    cap = f"Eight gains and eight phases; the probe fits its circuit to them ({100 * lump['rms']:.2f} % rms)"
    for s in range(1, 13):
        reel.add(sweep_frame(reel, h, pred, model_reads, 7, PHASES[7], 1, done, s / 12, cap, highlight=False), 70)
    reel.add(sweep_frame(reel, h, pred, model_reads, 7, PHASES[7], 1, done, 1, cap, highlight=False), 4200)
    reel.save(path)


# ---- 4: one sweep and the one circuit the probe fits (static) --------------------------------
def make_single_fit(path: Path, csv_path: Path, when: str, size_px, dpi):
    h, lump = load_sweep(csv_path, when)
    pred = lumped_prediction(lump)
    d = pred - h
    rms = math.sqrt(np.mean(np.concatenate([d.real, d.imag]) ** 2))
    fig = plt.figure(figsize=(size_px[0] / dpi, size_px[1] / dpi), dpi=dpi, facecolor="white")
    tall = size_px[1] > size_px[0]
    if tall:
        g_ax = fig.add_axes([0.20, 0.585, 0.76, 0.33])
        p_ax = fig.add_axes([0.20, 0.115, 0.76, 0.33])
        tops = (0.955, 0.49)
    else:
        g_ax = fig.add_axes([0.13, 0.565, 0.84, 0.33])
        p_ax = fig.add_axes([0.13, 0.095, 0.84, 0.33])
        tops = (0.95, 0.475)
    gain, phase = np.abs(h), np.degrees(np.angle(h))
    for ax, meas, fit, title, unit in ((g_ax, gain, np.abs(pred), "Gain  (SENSE ÷ DRIVE)", ""),
                                       (p_ax, phase, np.degrees(np.angle(pred)), "Phase  (SENSE behind DRIVE)", "°")):
        style(ax, 10)
        ax.set_xscale("log")
        ax.set_xlim(200e3, 3.3e6)
        ax.set_xticks([250e3, 500e3, 1e6, 2e6])
        ax.set_xticklabels(["250k", "500k", "1M", "2M"] if tall else ["250 kHz", "500 kHz", "1 MHz", "2 MHz"])
        ax.minorticks_off()
        ax.plot(FREQ, fit, color=FIT, lw=2.2, zorder=3)
        ax.plot(FREQ, meas, "o", ms=7, color="#14181E", mec="white", mew=1.1, zorder=5)
        lo, hi = min(meas.min(), fit.min()), max(meas.max(), fit.max())
        pad = 0.12 * (hi - lo)
        ax.set_ylim(lo - pad, hi + pad)
        if unit:
            ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _: f"{v:.0f}°".replace("-", "−")))
    fig.text(0.03, tops[0], "Gain  (SENSE ÷ DRIVE)", color=NAVY, fontsize=11.5, fontweight="bold", va="center")
    fig.text(0.03, tops[1], "Phase  (SENSE behind DRIVE)", color=NAVY, fontsize=11.5, fontweight="bold", va="center")
    g_ax.text(0.98, 0.95, "fitted circuit", transform=g_ax.transAxes, color=FIT, fontsize=10.5, fontweight="bold",
              ha="right", va="top")
    g_ax.text(0.98, 0.80, "● measured", transform=g_ax.transAxes, color="#14181E", fontsize=10.5, ha="right", va="top")
    fig.savefig(path, dpi=dpi, facecolor="white")
    plt.close(fig)
    print(f"{path}  {when}: Rsoil {lump['R']:.0f} ohm, Cm {lump['Cm'] * 1e12:.1f} pF, Cd {lump['Cd'] * 1e12:.2f} pF, "
          f"rms {100 * rms:.2f} % (stored {100 * lump['rms']:.2f} %); 1 MHz {gain[4]:.3f} {phase[4]:.1f} deg")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out-dir", type=Path, default=REPO / "MSV4" / "docs" / "figures")
    ap.add_argument("--csv", type=Path, default=REPO / "data" / "sensor_logs" / "cache" / "sensor11_sweep_fits.csv")
    ap.add_argument("--only", choices=("window", "iq", "sweep", "fits"))
    a = ap.parse_args()
    a.out_dir.mkdir(parents=True, exist_ok=True)
    if a.only in (None, "window"):
        make_window(a.out_dir / "MSV4_SLIDE_CHOPPER_WINDOW_2026-12-07.gif")
    if a.only in (None, "iq"):
        make_iq(a.out_dir / "MSV4_SLIDE_IQ_ARROWS_2026-12-07.gif")
    if a.only in (None, "sweep"):
        make_sweep(a.out_dir / "MSV4_SLIDE_SWEEP_BUILD_2026-12-07.gif", a.csv)
    if a.only in (None, "fits"):
        make_single_fit(a.out_dir / "MSV4_SLIDE_SINGLE_FIT_DRY_2026-10-27.png", a.csv, SWEEP_TIME, (772, 1112), 150)
        make_single_fit(a.out_dir / "MSV4_SLIDE_SINGLE_FIT_WET_2026-10-28.png", a.csv, WET_TIME, (958, 692), 150)


if __name__ == "__main__":
    main()
