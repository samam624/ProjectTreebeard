"""The depth-step clock fix on every real MSV4 record (2026-12-15)

    python MSV4/research/watering/msv4_depth_clock_real_test.py

For each sensor's raw cache (refresh first: cloud/scripts/fetch_supabase_history.py --raw --cache) and for the
cloud-style hourly rows: every step the water-left classifier labels, every watering the fix drops, and every
hour whose card state or percent differs between water-left-v1 (depth_clock=False) and the fix. Real records
only, nothing simulated. The simulated pushes are msv4_depth_reset_replay.py.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402

SENSORS = (10, 11, 12, 14)
CD_AIR_DEFAULT = 23.7825


def report(name, hours):
    m = wm.run(hours)
    wl = rule.water_left_hourly(m)
    old = rule.slope_hourly(m, depth_clock=False)
    new = rule.slope_hourly(m)
    _, kept = rule.keep_clock_through_depth(m, wl["events"])
    all_w = sorted(w.i for seg in m["segments"] for w in seg.waterings)
    dropped = [i for i in all_w if i not in kept]
    t = lambda i: f"{wm.local(hours[i]['t']):%m-%d %H:%M}"
    diff = [i for i in range(len(hours)) if old["state"][i] != new["state"][i] or old["percent"][i] != new["percent"][i]]
    print(f"\n{name}: {len(hours)} h, {wm.local(hours[0]['t']):%m-%d} to {t(len(hours) - 1)}, "
          f"{len(m['segments'])} segment(s), {len(all_w)} watering(s)")
    print("  steps: " + (", ".join(f"{t(k)} {kind} {dy:+.2f}" for k, kind, dy in wl["events"]) or "none"))
    print("  waterings dropped by the fix: " + (", ".join(t(i) for i in dropped) or "none"))
    print(f"  card hours changed: {len(diff)}" + (f" ({t(diff[0])} to {t(diff[-1])})" if diff else ""))
    for i in diff[:6]:
        print(f"    {t(i)}  v1 {old['state'][i]} {old['percent'][i]}  ->  fix {new['state'][i]} {new['percent'][i]}")
    return len(dropped), len(diff)


def main():
    totals = [0, 0]
    for s in SENSORS:
        for name, hours in ((f"sensor {s}, raw cache", wm.load_hours(s)),
                            (f"sensor {s}, cloud-style rows",
                             wm.hours_from_cloud_rows(wm.cloud_hour_rows(s), CD_AIR_DEFAULT if s == 14 else None))):
            d, c = report(name, hours)
            totals[0] += d
            totals[1] += c
    print(f"\nTotal: {totals[0]} watering(s) dropped, {totals[1]} card hour(s) changed")


if __name__ == "__main__":
    main()
