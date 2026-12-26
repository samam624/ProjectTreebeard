"""What the history tab could show instead of today's moisture percent: a "water left" curve (2026-12-15)

    python MSV4/research/watering/msv4_new_history_curve_plot.py

Writes data/sensor_logs/latest/new_history_curve.png. A PROPOSAL picture: nothing here is live.
Design and the R*C correction: MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md, "Correction (December 15)".

The value (per probe, hourly):
  y          ln(Rsoil / soil C) + TEMP_K x (tip - 20 C). R/C keeps the most drying per unit of wobble (season-wide:
             Begonia 125 raw, 172 temperature-corrected, against R*C's 41). TEMP_K = 0.012 per C is the season-wide
             fit on these two pots (-1.17 and -1.22 %/C); one value for every probe here.
  wet floor  the lowest 24 h median of y so far, learned from the first watering (or insertion) on; causal.
  water left 100 x (1 - (y6 - floor) / DRY_SPAN), y6 = 6 h median of y. DRY_SPAN is the span at which the healthy
             Begonia was watered (median of its full cycles, computed here): the per-plant setting.
R*C is used only for events. A step starts where ln R/C moves >= ONSET in one hour; it is judged over 2 h:
  dy <= -STEP and d ln(R*C) <= -RC_STEADY     wetter soil (a watering, or a move into wetter soil): kept, real
  |dy| >= STEP and |d ln(R*C)| < RC_STEADY    depth changed (R*C steady): spliced out, tagged
  d ln(R*C) >= RC_GAP and dy >= GAP_DY        contact disturbed (an air gap): spliced out, tagged
Splicing moves the floor by the step, so the curve continues from where it was (an hour of drying is ignored).
Grey: today's card percent (live slope rule), WATER NOW and OVERDUE drawn as 0 %; grey triangles: today's WATER NOW.
Sensor 14 comes from the cloud-path hourly rows with the live default air Cd 23.7825 pF.
"""
import math
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
NEW_C, OLD_C, RC_OLD_C = "#257de0", "#9c9c9c", "#84b9f3"
DEPTH_C = {10: "#257de0", 11: "#f47230", 12: "#00b894"}     # categorical slots 1-3, validated (light)
TEMP_K = 0.012
ONSET = 0.10         # ln R/C moved this much in one hour (drying is under 0.03/h; hourly wobble sd ~0.02-0.03)
STEP = 0.30          # a geometry step or a watering moves ln R/C at least this much over two hours
RC_STEADY = 0.04     # R*C moved less than this: geometry only
RC_GAP = 0.06        # R*C jumped this much toward dry: contact disturbed
GAP_DY = 0.05
CD_AIR_S14 = 23.7825
OUT = wm.ROOT / "data" / "sensor_logs" / "latest" / "new_history_curve.png"
PST = datetime.now().astimezone().tzinfo


def good(h):
    return h.get("rsoil") and h.get("cs") and h["cs"] > 0 and (h["open"] or 0) < 0.5 and h.get("tip") is not None


def series(hours):
    y = [math.log(h["rsoil"] / h["cs"]) + TEMP_K * (h["tip"] - 20) if good(h) else None for h in hours]
    lrc = [math.log(h["rsoil"] * h["cs"]) if good(h) else None for h in hours]
    return y, lrc


def events(y, lrc, start):
    """[(index, kind, step in y)]. A step starts at hour i when y moves >= ONSET in one hour; it is judged over
    hours i-1 -> i+1, because a watering or a knock can take two hours of mixed readings to land. At most one
    event per 6 h; a candidate that matches no kind (noise, a fast drying hour) is ignored."""
    out, last = [], -99
    for i in range(max(start, 1), len(y) - 1):
        if i - last < 6 or None in (y[i], y[i - 1], y[i + 1], lrc[i - 1], lrc[i + 1]):
            continue
        if abs(y[i] - y[i - 1]) < ONSET:
            continue
        dy, drc = y[i + 1] - y[i - 1], lrc[i + 1] - lrc[i - 1]
        if dy <= -STEP and drc <= -RC_STEADY:
            kind = "wetter"
        elif abs(dy) >= STEP and abs(drc) < RC_STEADY:
            kind = "depth"
        elif drc >= RC_GAP and dy >= GAP_DY:
            kind = "contact"
        else:
            continue
        out.append((i, kind, dy))
        last = i
    return out


def water_left(y, ev, start, span):
    """Causal floor in spliced coordinates; returns (left, spliced y)."""
    shift = 0.0
    steps = {i: dy for i, kind, dy in ev if kind != "wetter"}
    skip = {j for i, kind, dy in ev for j in (i, i + 1)}
    ys, left, floor, day = [], [], None, []
    for i, v in enumerate(y):
        if i in steps:
            shift += steps[i]
        if v is None or i < start or i in skip:
            ys.append(None)
            left.append(None)
            continue
        z = v - shift
        ys.append(z)
        day = (day + [z])[-24:]
        if len(day) >= 12:
            m = median(day)
            floor = m if floor is None else min(floor, m)
        w = [q for q in ys[max(0, i - 5):i + 1] if q is not None]
        left.append(None if floor is None or not w else 100 * (1 - (median(w) - floor) / span))
    return left, ys


def rc_left(lrc, start):
    """The superseded R*C curve, for comparison (water left with ln 1.6 as its span)."""
    out, floor, day = [], None, []
    for i, v in enumerate(lrc):
        if v is None or i < start:
            out.append(None)
            continue
        day = (day + [v])[-24:]
        if len(day) >= 12:
            m = median(day)
            floor = m if floor is None else min(floor, m)
        w = [q for q in lrc[max(0, i - 5):i + 1] if q is not None]
        out.append(None if floor is None else 100 * (1 - (median(w) - floor) / math.log(1.6)))
    return out


def card(hours):
    m = wm.run(hours)
    res = sr.slope_hourly(m, use_left=False)   # the card as it was before 2026-12-15
    pct = [0.0 if st in ("water now", "overdue") else p for st, p in zip(res["state"], res["percent"])]
    fires = [i for i in range(1, len(hours)) if res["state"][i] == "water now" and res["state"][i - 1] != "water now"]
    return pct, fires, sorted(x.i for g in m["segments"] for x in g.waterings)


def begonia_span():
    """DRY_SPAN: median over the Begonia's full cycles of (y just before its watering - the floor so far)."""
    hours = wm.load_hours(11, end=wm.SOIL_END[11])
    _, _, wat = card(hours)
    y, lrc = series(hours)
    start = wat[0] + 6
    ev = events(y, lrc, start)
    _, ys = water_left(y, ev, start, 1.0)
    out = []
    for k in range(1, len(wat)):
        a, prev = wat[k], wat[k - 1]
        if (a - prev) / 24 < 8:
            continue
        seen = [q for q in ys[start:a] if q is not None]
        floor = min(median(seen[j:j + 24]) for j in range(0, len(seen) - 24, 6))
        end = [q for q in ys[a - 7:a - 1] if q is not None]
        out.append(median(end) - floor)
    return median(out)


def style(ax):
    ax.grid(True, color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=9)
    ax.set_ylim(-22, 126)
    ax.set_yticks([0, 25, 50, 75, 100])
    ax.set_yticklabels(["0 %", "25 %", "50 %", "75 %", "100 %"])
    ax.xaxis.set_major_formatter(mdates.DateFormatter("%b %d", tz=PST))
    ax.axhline(0, color=INK, lw=1, zorder=1)


def before(left, i):
    """The curve's value just before hour i (event hours themselves are skipped)."""
    return next((left[j] for j in range(i - 1, max(-1, i - 8), -1) if left[j] is not None), None)


def clip(v):
    return math.nan if v is None else min(max(v, -20), 118)


def tag(ax, t, ev, y_of):
    for i, kind, dy in ev:
        if kind == "wetter":
            continue
        ax.scatter([t[i]], [y_of(i)], marker="o", s=50, facecolor="white", edgecolor=INK, lw=1.5, zorder=6)


def season_row(ax, s, name, note, span):
    hours = wm.load_hours(s, end=wm.SOIL_END[s])
    t = [h["t"] for h in hours]
    pct, fires, wat = card(hours)
    y, lrc = series(hours)
    start = wat[0] + 6
    ev = events(y, lrc, start)
    left, _ = water_left(y, ev, start, span)
    old = rc_left(lrc, start)
    style(ax)
    for i in wat:
        ax.axvline(t[i], color="#d9d9d9", lw=1, zorder=0)
    ax.plot(t, [clip(v) for v in old], color=RC_OLD_C, lw=1, ls=(0, (3, 2)), zorder=2)
    ax.plot(t, [math.nan if p is None else p for p in pct], color=OLD_C, lw=1.5, zorder=2)
    ax.plot(t, [clip(v) for v in left], color=NEW_C, lw=2.2, zorder=3)
    ax.scatter([t[i] for i in fires], [-12] * len(fires), marker="^", s=55, color=OLD_C, zorder=4)
    tag(ax, t, ev, lambda i: clip(before(left, i)))
    for i in wat[1:]:
        v = next((left[j] for j in range(i - 1, i - 8, -1) if left[j] is not None), None)
        if v is not None:
            ax.text(t[i], 123, f"watered\n{v:.0f} % left", ha="center", va="top", fontsize=8, color=INK)
    ax.set_title(f"{name}: {note}", loc="left", fontsize=11, color=INK, pad=14)
    ax.set_xlim(t[0], t[-1] + timedelta(hours=6))
    x = t[-1] + timedelta(hours=14)
    ax.text(x, 64, "water left\n(new)", color=INK, fontsize=9, va="center")
    ax.text(x, 22, "R×C curve\n(before,\ndashed)", color=INK2, fontsize=8.5, va="center")
    ax.text(x, -4, "today's\ncard %", color=INK2, fontsize=9, va="center")
    print(name, "events:", [(f"{wm.local(t[i]):%m-%d %H:%M}", k, round(d, 2)) for i, k, d in ev])
    return t, ev, left


def main():
    now = datetime.now(timezone.utc)
    span = begonia_span()
    fig, axes = plt.subplots(4, 1, figsize=(15, 17))
    fig.patch.set_facecolor("white")
    fig.subplots_adjust(left=0.06, right=0.89, top=0.895, bottom=0.04, hspace=0.48)

    t, ev, left = season_row(axes[0], 11, "Begonia (sensor 11), whole season", "healthy; watered about every 9 days",
                             span)
    for i, kind, dy in ev:
        if kind != "wetter":
            axes[0].annotate(f"{wm.local(t[i]):%m-%d %H:00}: board handled (R×C jumped:\ncontact disturbed); spliced out, curve continues",
                             (t[i], clip(before(left, i))), xytext=(t[i] - timedelta(days=4.6), 72), fontsize=8, color=INK,
                             arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8),
                             bbox=dict(boxstyle="square,pad=0.2", fc="white", ec="none"))
    season_row(axes[1], 10, "Alocasia (sensor 10), whole season", "overwatered; leaves weeping", span)

    # Sensor 14: the clean pull (12-07), the 12-11 rise and the knock (12-13)
    ax = axes[2]
    rows = wm.cloud_hour_rows(14, end=now)
    hours = [h for h in wm.hours_from_cloud_rows(rows, cd_air=CD_AIR_S14)
             if h["t"] >= datetime.fromisoformat("2026-12-05T00:00:00-08:00")]
    t = [h["t"] for h in hours]
    y, lrc = series(hours)
    ev = events(y, lrc, 0)
    left, _ = water_left(y, ev, 0, span)
    style(ax)
    ax.plot(t, [clip(v) for v in left], color=NEW_C, lw=2.2, zorder=3)
    names = {"depth": "depth changed (R×C steady):\nspliced out", "contact": "contact disturbed (R×C jumped):\n"
             "spliced out, tagged", "wetter": "wetter soil (R×C fell):\nkept as real"}
    for i, kind, dy in ev:
        ax.axvline(t[i], color="#d9d9d9", lw=1, zorder=0)
        ax.text(t[i] + timedelta(hours=3), 121, f"{wm.local(t[i]):%m-%d %H:00}\n{names[kind]}", fontsize=8,
                color=INK, va="top")
    tag(ax, t, ev, lambda i: clip(before(left, i)))
    ax.set_title("Board 5 (sensor 14): a clean half-pull (12-07), a rise (12-11, cause not stated), a knock (12-13)",
                 loc="left", fontsize=11, color=INK, pad=14)
    ax.set_xlim(t[0], t[-1] + timedelta(hours=6))
    print("sensor 14 events:", [(f"{wm.local(t[i]):%m-%d %H:%M}", k, round(d, 2)) for i, k, d in ev])

    # Dugtrio: three depths, one pot
    ax = axes[3]
    style(ax)
    start = datetime.fromisoformat("2026-12-13T21:00:00-08:00")   # after the 5 cm probe settled
    ends = {}
    for s, depth, r_k in ((10, "7 cm", "1.7"), (11, "5 cm", "3.0"), (12, "3 cm", "3.9")):
        hours = [h for h in wm.load_hours(s, end=now) if h["t"] >= start]
        t = [h["t"] for h in hours]
        y, lrc = series(hours)
        ev = events(y, lrc, 0)
        left, _ = water_left(y, ev, 0, span)
        ax.plot(t, [clip(v) for v in left], color=DEPTH_C[s], lw=2, zorder=3)
        ends[s] = (next((tt, v) for tt, v in zip(reversed(t), reversed(left)) if v is not None), depth, r_k)
        if ev:
            print(f"Dugtrio s{s} events:", [(f"{wm.local(t[i]):%m-%d %H:%M}", k, round(d, 2)) for i, k, d in ev])
    for k, (s, ((tt, v), depth, r_k)) in enumerate(sorted(ends.items(), key=lambda kv: kv[1][0][1])):
        ax.text(tt + timedelta(hours=1), v + (k - 1) * 9 - 6, f"{depth} (raw R {r_k} kΩ)", fontsize=9, color=INK,
                va="center")
    ax.xaxis.set_major_locator(mdates.HourLocator(byhour=(0, 6, 12, 18), tz=PST))
    ax.xaxis.set_major_formatter(mdates.DateFormatter("%b %d %H:00", tz=PST))
    ax.set_xlim(start, max(e[0][0] for e in ends.values()) + timedelta(hours=9))
    ax.set_title("Dugtrio pot: three depths; raw R/C differs about 5x between them, the curve does not (no watering yet)",
                 loc="left", fontsize=11, color=INK, pad=14)
    for a in axes:
        a.set_ylabel("water left", color=INK2, fontsize=10)

    fig.suptitle("A new history-tab curve: water left, from R÷C (temperature-corrected)", x=0.01, y=0.985, ha="left",
                 fontsize=16, color=INK)
    fig.text(0.01, 0.958,
             f"Blue: proposed. 100 % = as wet as this pot gets; 0 % = where the healthy Begonia was watered "
             f"(a rise of {span:.2f} in ln R÷C, the per-plant setting).\n"
             "R×C is used only to classify sudden steps: R×C steady = depth changed, R×C jumped = contact disturbed; "
             "both are spliced out (open circles).\n"
             "Grey: today's card percent; grey triangles: today's WATER NOW. Dashed light blue: the R×C curve from "
             "the first version. Grey vertical lines: your waterings.\n"
             "Measured probe data; the curve, its temperature correction (1.2 %/°C, fit on these pots) and the step "
             "rules are a proposal.",
             fontsize=9.5, color=INK2, va="top")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=105)
    print("span", round(span, 3))
    print(OUT)


if __name__ == "__main__":
    main()
