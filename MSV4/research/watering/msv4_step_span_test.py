"""Water left scaled by each watering's own step instead of the global SPAN 4.25 (offline, 2026-12-15)

    python MSV4/research/watering/msv4_step_span_test.py

Maintainer, 2026-12-15: "Can we just take the reference at the watering step? I feel like that makes way more sense
for R/C". Per watering (wetter step of water_left_hourly): y_pre = median of the 6 in-soil y values (temperature-
corrected ln R/C) before the step; the floor is the lowest 24-value median after it (causal, as built); span = y_pre -
floor. Step-scaled water left = 100 * (1 - (6 h median - floor) / span): 100 % = just watered, 0 % = back where it was
before the watering. Compared with the built curve (global 4.25) at the rule's alerts, at the next watering and now.
"""
import sys
from pathlib import Path
from statistics import median

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
import msv4_slope_rule_84h as rule  # noqa: E402
import msv4_watering_model as wm  # noqa: E402


def step_left(m, wl):
    y, n = wl["y"], len(wl["y"])
    out = [None] * n
    spans = {}
    waters = sorted(k for k, kind, _ in wl["events"] if kind == "wetter")
    for a, k in enumerate(waters):
        end = waters[a + 1] if a + 1 < len(waters) else n
        pre = [y[j] for j in range(k - 1, max(0, k - 30), -1) if y[j] is not None][:6]
        if len(pre) < 6:
            continue
        y_pre = median(pre)
        vals, floor = [], None
        for i in range(k + 2, end):
            if y[i] is None:
                continue
            vals = (vals + [y[i]])[-24:]
            if len(vals) >= 12:
                floor = median(vals) if floor is None else min(floor, median(vals))
            w6 = [y[j] for j in range(max(k + 2, i - 5), i + 1) if y[j] is not None]
            if floor is not None and y_pre - floor > 0.3:
                out[i] = 100 * (1 - (median(w6) - floor) / (y_pre - floor))
                spans[k] = (y_pre, floor)
    return out, spans, waters


def main():
    for s, name in ((11, "Begonia (sensor 11)"), (10, "Alocasia (sensor 10)"), (14, "sensor 14 (board 5)")):
        if s == 14:
            h = wm.hours_from_cloud_rows(wm.cloud_hour_rows(14), 23.7825)
        else:
            h = wm.hours_from_cloud_rows(wm.cloud_hour_rows(s, end=wm.SOIL_END[s]))
        m = wm.run(h)
        wl = rule.water_left_hourly(m)
        built = wl["left"]
        sl = rule.slope_hourly(m, use_left=False)
        alerts = {i + 1 for i, (a, b) in enumerate(zip(sl["state"], sl["state"][1:])) if a == "ok" and b == "water now"}
        sp, spans, waters = step_left(m, wl)
        t = lambda i: wm.local(h[i]["t"]).strftime("%m-%d %H:%M")
        last = lambda arr, i: next((arr[j] for j in range(i, max(0, i - 12), -1) if arr[j] is not None), None)
        f = lambda v: "  --" if v is None else f"{v:4.0f}"
        print(f"\n{name}")
        for a, k in enumerate(waters):
            end = waters[a + 1] if a + 1 < len(waters) else len(h)
            if k not in spans:
                print(f"  watered {t(k)}: no 6 in-soil hours before the step, no span")
                continue
            y_pre, fl = spans[k]
            al = [i for i in alerts if k < i < end]
            msg = f"  watered {t(k)}: step span {y_pre - fl:.2f} (global 4.25)"
            for i in al:
                msg += f" | C-rate alert {t(i)}: built {f(last(built, i))} %, step {f(last(sp, i))} %"
            j = end - 1 if a + 1 < len(waters) else len(h) - 1
            msg += f" | {'before next watering' if a + 1 < len(waters) else 'now'} {t(j)}: built {f(last(built, j))} %, step {f(last(sp, j))} %"
            print(msg)


if __name__ == "__main__":
    main()
