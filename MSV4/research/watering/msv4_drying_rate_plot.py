"""Is a probe drying down the way it should? Its drying RATE against past cycles (2026-12-14).

    python cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor 14 --raw --cache
    python MSV4/research/watering/msv4_drying_rate_plot.py --sensor 14 [--name "Board 5, Begonia"] [--compare 11]

Writes data/sensor_logs/latest/sensor<N>_drying_rate.png. The moisture chart hides a slowdown under the
day/night wobble and any knock; here a healthy drydown is simply a line that goes DOWN.

Top: soil capacitance lost over the last 24 h (6 h median now against the 6 h median 24 h earlier, the same
clock hours, so the day/night wobble cancels). Available from 30 h after the watering.
Bottom: the live rule's own number (msv4_slope_rule.py), the speed as a share of the cycle's fastest so far. It
starts about 2 days after the watering; WATER NOW after 3 days in a row at or under 25 %, if little water is left.
Both run on the watering model's record, with knocks removed (dotted line). Grey: past cycles of --compare.
"""
import argparse
import json
import sys
from datetime import timedelta
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

INK, INK2, GRID = "#1f1f1f", "#6b6b6b", "#e7e7e7"
NOW, PAST, ALERT = "#257de0", "#b4b4b4", "#d97a00"
BLOCK_H = 6
OUT = wm.ROOT / "data" / "sensor_logs" / "latest"


def current_hours(sensor):
    """The live record: for sensors 10 and 11 only what came after the 2026-11-20 pull (wm.SOIL_END). The air
    value is the rule's: from the probe's own air hours, else the global default (slope.ts)."""
    end = wm.SOIL_END.get(sensor)
    rows = [r for r in wm.cloud_hour_rows(sensor) if end is None or r["hour"] * 3600 >= end.timestamp()]
    return wm.hours_from_cloud_rows(rows, wm.auto_air_cd(rows) or 23.7825)


def cycles(sensor, past=False):
    """Every watering cycle: per hour since the watering, the 24 h rate and the rule's ratio."""
    end = wm.SOIL_END.get(sensor)
    hours = wm.load_hours(sensor, end=end) if past and end is not None else current_hours(sensor)
    m = wm.run(hours)
    rule = sr.slope_hourly(m)
    starts = [w.i for seg in m["segments"] for w in seg.waterings]
    edges = sorted(set(starts) | {seg.start for seg in m["segments"]} | {len(hours)})
    out = []
    for w in starts:
        stop = next(e for e in edges if e > w)

        def block(i):
            v = [m["cs"][j] for j in range(i - BLOCK_H + 1, i + 1) if m["ctx"][j] == "soil" and m["cs"][j] is not None]
            return median(v) if len(v) >= 4 else None

        rate = []
        for i in range(w + 24 + BLOCK_H, stop):
            a, b = block(i), block(i - 24)
            if a is not None and b is not None:
                rate.append(((i - w) / 24, b - a))
        fired = next((i for i in range(w, stop) if rule["state"][i] == "water now"), None)
        out.append({
            "start": wm.local(hours[w]["t"]), "end": wm.local(hours[stop - 1]["t"]), "age": (stop - 1 - w) / 24,
            "rate": rate,
            "ratio": [((i - w) / 24, rule["ratio"][i]) for i in range(w, stop) if rule["ratio"][i] is not None],
            "fired": None if fired is None else ((fired - w) / 24, rule["ratio"][fired]),
            "knocks": [(e["i"] - w) / 24 for e in m["events"] if e["kind"] == "shift" and w <= e["i"] < stop],
        })
    return out


def verdict(rate):
    """Plain words for the latest rate against the one a day earlier."""
    if not rate or rate[-1][0] - rate[0][0] < 0.95:
        return "too early to tell (needs about 2 days)", None
    day, now = rate[-1]
    before = min(rate, key=lambda p: abs(p[0] - (day - 1)))[1]
    if before <= 0:
        return "not drying a day ago, so no comparison", None
    change = (now / before - 1) * 100
    word = "slowing down" if change < -10 else "speeding up" if change > 10 else "holding steady"
    return f"{word} ({before:.1f} to {now:.1f} pF per day, {change:+.0f} % in a day)", change


def style(ax, title):
    ax.set_title(title, loc="left", fontsize=11, color=INK, pad=8)
    ax.grid(True, axis="y", color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=9)
    ax.xaxis.label.set_color(INK2)
    ax.yaxis.label.set_color(INK2)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sensor", type=int, required=True)
    ap.add_argument("--name", help="title text for the probe; default: the sensor number")
    ap.add_argument("--compare", type=int, default=11, help="sensor whose past cycles are drawn in grey")
    ap.add_argument("--compare-name", default="Begonia, sensor 11")
    args = ap.parse_args()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    mine = cycles(args.sensor)
    if not mine:
        raise SystemExit(f"sensor {args.sensor}: no watering in its record yet")
    cur = mine[-1]
    past = [c for c in cycles(args.compare, past=True) if c["rate"]]
    words, _ = verdict(cur["rate"])
    name = args.name or f"Sensor {args.sensor}"

    fig, (top, low) = plt.subplots(2, 1, figsize=(10.5, 9), sharex=True, height_ratios=[1.15, 1])
    fig.patch.set_facecolor("white")
    fig.suptitle(f"{name}: drying is {words}", x=0.07, y=0.975, ha="left", fontsize=14, color=INK)
    fig.text(0.07, 0.935, f"Cycle from {cur['start']:%a %b} {cur['start'].day}, {cur['start']:%I %p}".replace(" 0", " ")
             + f"; data to {cur['end']:%a %b} {cur['end'].day}, {cur['end']:%I %p}".replace(" 0", " ")
             + ".  Going down = slowing, as a drying pot should.", fontsize=9.5, color=INK2)

    for k, c in enumerate(past):
        top.plot(*zip(*c["rate"]), color=PAST, lw=1.3, label=f"past cycles ({args.compare_name})" if k == 0 else None)
        if c["ratio"]:
            low.plot(*zip(*[(d, r * 100) for d, r in c["ratio"]]), color=PAST, lw=1.3)
        if c["fired"]:
            low.plot(c["fired"][0], c["fired"][1] * 100, "o", ms=8, color=ALERT, mec="white", mew=1.5, zorder=5)
    if cur["rate"]:
        top.plot(*zip(*cur["rate"]), color=NOW, lw=2.6, label="this cycle", zorder=6)
        top.plot(*cur["rate"][-1], "o", ms=9, color=NOW, mec="white", mew=2, zorder=7)
        top.annotate("now", cur["rate"][-1], xytext=(9, -3), textcoords="offset points", fontsize=10, color=INK)
    for d in cur["knocks"]:
        top.axvline(d, color=INK2, lw=0.9, ls=":")
        top.text(d - 0.05, 0.06, "knock (removed)", fontsize=9, color=INK2, va="bottom", ha="right",
                 transform=top.get_xaxis_transform())
    top.axhline(0, color=INK2, lw=0.8)
    top.set_ylabel("soil capacitance lost in 24 h (pF)")
    style(top, "Drying rate")
    top.legend(frameon=False, fontsize=9.5, labelcolor=INK, loc="upper right")

    # The first speed: two whole windows after the settling hours.
    first_h = sr.SLOPE["SETTLE_H"] + 2 * sr.SLOPE["WINDOW_H"]
    ref_d = first_h / 24
    if cur["ratio"]:
        low.plot(*zip(*[(d, r * 100) for d, r in cur["ratio"]]), color=NOW, lw=2.6, zorder=6)
        low.plot(cur["ratio"][-1][0], cur["ratio"][-1][1] * 100, "o", ms=9, color=NOW, mec="white", mew=2, zorder=7)
    else:
        at = cur["start"] + timedelta(hours=first_h)
        low.text(ref_d - 0.12, 60, f"This cycle's line\nstarts {at:%a %b} {at.day}, {at:%I %p}".replace(" 0", " "),
                 fontsize=10, color=INK, ha="right", va="center")
    if cur["fired"]:
        low.plot(cur["fired"][0], cur["fired"][1] * 100, "o", ms=9, color=ALERT, mec="white", mew=2, zorder=8)
    level = sr.SLOPE["LEVEL"] * 100
    low.axhline(level, color=ALERT, lw=1.4)
    low.text(0.995, level + 2.5, f"WATER NOW after {sr.SLOPE['SLOW_H'] // 24} days at or under {level:.0f} %, with little water left",
             fontsize=9.5, color=INK, ha="right", transform=low.get_yaxis_transform())
    if any(c["fired"] for c in past + [cur]):
        low.plot([], [], "o", ms=8, color=ALERT, mec="white", label="WATER NOW starts")
        low.legend(frameon=False, fontsize=9.5, labelcolor=INK, loc="upper right")
    low.set_ylim(0, 125)
    low.set_xlim(0, max([9.2, cur["age"] + 0.5]))
    low.set_ylabel("% of this cycle's fastest speed")
    low.set_xlabel("days since watering")
    style(low, "What the watering rule sees: speed as a share of the fastest so far this cycle")
    fig.subplots_adjust(left=0.07, right=0.97, top=0.885, bottom=0.065, hspace=0.18)
    path = OUT / f"sensor{args.sensor}_drying_rate.png"
    fig.savefig(path, dpi=130)
    print(json.dumps({"verdict": words, "age_days": round(cur["age"], 2), "png": str(path)}, indent=1))


if __name__ == "__main__":
    main()
