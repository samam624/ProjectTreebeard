"""Analyse the MSV4 depth / condition test of the slope rule (plan: MSV4/docs/MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md).

    python MSV4/research/watering/msv4_depth_test.py            # the live test, from MSV3/fleet.json "slope_depth_test"
    python MSV4/research/watering/msv4_depth_test.py --self-test  # the same code on sensor 11's Begonia record

For every probe placement and every watering of its pot while it was placed, the slope rule's fire time
(msv4_slope_rule_replay.slope_states at each level, every rise restarts) and, at that hour: the pot
weight (interpolated between weighings within the cycle) and the skewer's dry-layer depth next to that
probe (interpolated between checks within the cycle). Raw caches must be fresh for each sensor:
    python cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor N --raw --cache

fleet.json "slope_depth_test" layout (the maintainer states each fact; it is recorded there first):
  pots:       {"<pot>": {"plant", "weighings": [{"at", "grams"}],
                         "waterings": [{"at", "grams_before", "grams_after", "pour"}],
                         "skewer": [{"at", "position", "dry_mm"}]}}
  placements: [{"sensor", "board", "pot", "position", "mark", "depth_mm", "from", "to"}]   (to: null = still in)
"""
from __future__ import annotations

import argparse
import json
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_replay as sr  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

UTC = timezone.utc
LEVELS = (0.5, 0.3, 0.2)


def ts(s: str | None) -> datetime | None:
    return None if s is None else datetime.fromisoformat(s).astimezone(UTC)


def interp(points: list[tuple[datetime, float]], t: datetime, lo: datetime, hi: datetime) -> float | None:
    """Linear between the two points around t, both inside [lo, hi) (one cycle); else None."""
    pts = sorted(p for p in points if lo <= p[0] < hi)
    for (ta, a), (tb, b) in zip(pts, pts[1:]):
        if ta <= t <= tb:
            span = (tb - ta).total_seconds()
            return a + (b - a) * ((t - ta).total_seconds() / span if span else 0.0)
    return None


def analyse(test: dict, now: datetime) -> list[dict]:
    rows = []
    for pl in test["placements"]:
        sensor, pot = pl["sensor"], test["pots"][pl["pot"]]
        start, stop = ts(pl["from"]), ts(pl.get("to")) or now
        hours = wm.load_hours(sensor, end=stop)
        m = wm.run(hours, stop)
        states = {lv: sr.slope_states(m, lv) for lv in LEVELS}
        waters = sorted(ts(w["at"]) for w in pot["waterings"])
        weigh = [(ts(w["at"]), float(w["grams"])) for w in pot["weighings"]]
        skew = [(ts(s["at"]), float(s["dry_mm"])) for s in pot.get("skewer", []) if s["position"] == pl["position"]]
        for k, w0 in enumerate(waters):
            if not (start <= w0 < stop):
                continue
            w1 = min(waters[k + 1] if k + 1 < len(waters) else stop, stop)
            row = {"sensor": sensor, "pot": pl["pot"], "position": pl["position"], "mark": pl["mark"],
                   "depth_mm": pl.get("depth_mm"), "watered": w0, "cycle_days": (w1 - w0).total_seconds() / 86400,
                   "ended_by_watering": k + 1 < len(waters) and waters[k + 1] <= stop}
            for lv in LEVELS:
                hit = sr.first_alerts(m, states[lv], [w0], w1)[0]
                row[lv] = None if hit is None else {
                    "day": (hit - w0).total_seconds() / 86400,
                    "grams": interp(weigh, hit, w0, w1),
                    "dry_mm": interp(skew, hit, w0, w1),
                }
            rows.append(row)
    return rows


def show(rows: list[dict]) -> None:
    for r in rows:
        cells = []
        for lv in LEVELS:
            v = r[lv]
            if v is None:
                cells.append(f"<={lv}: none")
            else:
                cells.append(f"<={lv}: d{v['day']:.1f}" + (f" {v['grams']:.0f} g" if v["grams"] is not None else "")
                             + (f" dry {v['dry_mm']:.0f} mm" if v["dry_mm"] is not None else ""))
        end = "watered" if r["ended_by_watering"] else "running"
        print(f"pot {r['pot']} pos {r['position']} s{r['sensor']} {r['mark']}"
              + (f" ({r['depth_mm']} mm)" if r["depth_mm"] is not None else "")
              + f" | watered {r['watered']:%m-%d %H:%M} UTC, {r['cycle_days']:.1f} d ({end}) | " + " | ".join(cells))


def self_test() -> None:
    """Sensor 11's Begonia record written in the test's layout: must reproduce the slope replay
    (2026-12-08: <=0.3 at d6.0 / 1131 g and d5.3 / 1127 g; <=0.2 at d6.6 / 1117 g and d6.4 / 1104 g).
    The skewer is synthetic (0 mm at each watering, +4 mm per day) to exercise its interpolation."""
    weighings, waterings = wm.pot_truth(11)
    skew = []
    for w in waterings:
        for d in range(0, 10):
            skew.append({"at": (w + timedelta(days=d)).isoformat(), "position": "1", "dry_mm": 4.0 * d})
    test = {"pots": {"B": {"plant": "Begonia",
                           "weighings": [{"at": w["time"].isoformat(), "grams": w["grams"]} for w in weighings],
                           "waterings": [{"at": w.isoformat()} for w in waterings],
                           "skewer": skew}},
            "placements": [{"sensor": 11, "board": 2, "pot": "B", "position": "1", "mark": "as found",
                            "depth_mm": None, "from": "2026-10-16T00:30:00+00:00", "to": wm.SOIL_END[11].isoformat()}]}
    rows = analyse(test, wm.SOIL_END[11].astimezone(UTC))
    show(rows)
    got = [(round(r[0.3]["day"], 1), round(r[0.3]["grams"])) for r in rows if r[0.3]]
    want = [(6.0, 1131), (5.3, 1127)]
    assert got == want, f"slope fire times {got} != {want}"
    for r in rows:
        for lv in LEVELS:
            v = r[lv]
            # None only past the cycle's last check (never extrapolated): the 11-14 cycle ends 11-20 11:14
            if v is not None and v["dry_mm"] is not None:
                assert abs(v["dry_mm"] - 4.0 * v["day"]) < 0.01, f"skewer interpolation {v}"
    assert all(r[0.3]["dry_mm"] is not None for r in rows if r[0.3]), "a 0.3 fire inside the checks lost its skewer value"
    print("self-test passed")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        return
    test = json.loads(wm.FLEET.read_text(encoding="utf-8")).get("slope_depth_test")
    if not test or not test.get("placements"):
        sys.exit("fleet.json has no slope_depth_test placements yet")
    show(analyse(test, datetime.now(UTC)))


if __name__ == "__main__":
    main()
