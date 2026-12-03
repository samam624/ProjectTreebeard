# Probe 4: raising VBAT_OV to ~4.1 V from stock parts (2026-12-02)

Sensor 4 = MSV3 probe 4. Its battery chart on 2026-12-02 (latest 3773 mV at 12:55:10 PST) matches
the stored row exactly. Physical state assumed from `MSV3/fleet.json` (verified 2026-10-08) and the
maintainer's statement today that the battery is "set to 3.9 V": **R11 = 4.42 MΩ (VRDIV side),
R14 = 4.12 MΩ (GND side), SP+ shunt zener fitted.**

## PLAN (maintainer chose 2026-12-02, not yet done)

Goal: at least 2 weeks of stormy-weather ride-through before the probe is sealed.

1. **R11: 4.42 MΩ → 4.99 MΩ** (C2091880, marking 4994, on BQ25504 pin 7 / VRDIV). R14 stays 4.12 MΩ.
   Cap ~4122 mV telemetry (4099-4144), ~4.08 V true. Section 2.
2. **3 identical 150 mAh LiPo cells in parallel** on VBAT, each with its own protection board. Match
   them within ~20 mV before joining, either by charging each to full separately or by joining them
   through 10-100 Ω for an hour. Wire them in parallel at the tabs with equal leads and run one pair
   to the board. Plug the pack in with the panel in light.
3. Verify: compare a DMM reading on the cell with `raw_battery_mv`, then check the plateau flattens at
   ~4.12 V on the dashboard in strong light. Stop if it climbs past ~4.16 V.

Expected: ~38 days of full darkness from full (section 5, inferred). USB charging puts in only ~300 mAh
per plug-in (30 mA x the BQ25170's 10 h timer), so replug to finish. Applies to **MSV3 probe 4 only**.
MSV4's divider is different (R11 5.36 M / R13 4.99 M): there, the equivalent single swap is R13 →
4.42 M, never R11 → 4.99 M.

Data: `cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor 4 --raw --cache`,
110 059 rows, 2026-08-23 to 2026-12-02. Times PST.

## 1. Calibration: this board's real ceiling, measured

From 2026-09-22 to about 2026-11-12 the cell capped every day in sun. Hourly medians sit flat for
3-4 h at the top, e.g. 10-12: 3863 / 3866 / 3864 / 3863 / 3864 mV over 13:00-17:00; 10-27: 3862 /
3863 / 3860. Daily max 3873-3882 mV on more than 30 days. **Ceiling = 3864 mV telemetry** (hourly
median).

```
VBAT_OV = K · (1 + R11/R14)       K = 1.5 · VBIAS
K (telemetry units) = 3864 / (1 + 4.42/4.12) = 1864 mV
```

If this ADC reads +1.0 % high, as the probe 6 DMM check did (4.25 V DMM vs 4293 mV), the true ceiling
is ~3.826 V and VBIAS ≈ 1.231 V. That is inside the datasheet's 1.21-1.27 V range. **Probe 4's own ADC
has never been checked against a DMM.**

This replaces the VBIAS = 1.2532 V figure in `MSV3_VBAT_OV_STORAGE_REWORK_2026-09-14.md`. That figure
came from the 09-13 peak of ~4.31 V on the as-built divider, but the cell was still climbing every day
then (09-06 to 09-13, see `MSV3_SOLAR_CHARGING_STATE_2026-09-19.md`). It was the body-diode path, not
a cap. Check with the new K: the as-built 5.62/4.42 divider predicts **4234 mV**, and the cell
reached 4301-4321 mV. **The old overcharge had two causes: a divider set above 4.2 V, and
the panel driving the cell through the body diode past even that.** The zener has since removed the
second cause, so a new ceiling is set by the divider alone. This holds only while SP+ stays clamped
below the cell voltage. A 3.3 V-class zener does that at a 4.1 V cell.

## 2. Options from stock

Stocked 0805 1 % megohm values: 1.00, 3.48, 4.12, 4.42, 4.99, 5.36, 5.6, 5.62, 5.9, 10 MΩ. Predictions
below use K = 1864 mV. When R14 is left in place, its actual value is already part of K, so only the
new part's ±1 % adds spread. Swapping both parts gives ±2 % on the ratio.

| R11 | R14 | parts changed | sum | telemetry ceiling | ±1 % spread | true if ADC +1 % high |
|---|---|---:|---:|---:|---:|---:|
| 4.42 M | 4.12 M | 0 (now) | 8.54 M | 3864 | measured | ~3826 |
| **4.99 M** | **4.12 M** | **1** | **9.11 M** | **4122** | **4099-4144** | **~4081 (max ~4103)** |
| 5.36 M | 4.12 M | 1 | 9.48 M | 4289 | 4265-4314 | ~4247: over 4.2 V, no |
| 5.9 M | 4.99 M | 2 | 10.89 M | 4068 | 4024-4112 | ~4028 (max ~4072) |
| 5.36 M | 4.42 M | 2 | 9.78 M | 4125 | 4079-4170 | ~4084 |
| 4.12 M | 3.48 M | 2 | 7.60 M | 4071 | 4027-4115 | sum below 9 MΩ min, no |

No single change to R14 lands in range. 3.48 M gives 4245 mV, and a resistor stacked in parallel on
R14 needs about 37 MΩ, which is not in stock.

**Choice: replace R11 only, 4.42 MΩ → 4.99 MΩ (LCSC C2091880, 50 bought for MSV4, 5 used).** It is one
part and two joints. It also moves the string sum from 8.54 MΩ (below the datasheet's 9 MΩ minimum)
to 9.11 MΩ (inside 9-11 MΩ). The dashboard should cap at about **4.10-4.14 V**. The cell itself should
sit near 4.08 V if the ADC is +1 % high, or 4.12 V if the ADC is exact. Either way it stays under
the cell's 4.20 V limit.

If the dashboard must never show more than 4.10 V, the two-part 5.9 M / 4.99 M swap is the safe
option (≤4112 telemetry at the corner). Only about 5 parts of 5.9 MΩ remain after the MSV4 builds.

**Closer to 4.2 V (searched every stocked single part and every parallel pair on each leg):**

| R11 | R14 | parts | telemetry | corner | true if ADC +1 % high |
|---|---|---:|---:|---:|---:|
| 4.42 M (keep) | 5.6 M ‖ 10 M stacked | 2 | 4159 | ≤4183 | ~4118 (≤4141) |
| 4.42 M (keep) | 5.62 M ‖ 10 M stacked | 2 | 4154 | ≤4177 | ~4113 (≤4136) |
| 4.42 M (keep) | 3.48 M | 1 | 4232 | ≤4254 | ~4190 (≤4212): over 4.2 V at corner, no |
| 5.11 M (not in stock, E96) | 4.12 M (keep) | 1 | 4176 | ≤4199 | ~4135 |

No single stocked part lands between 4122 and 4232. The stacked pair gains only about 35 mV over
4.99 M. That is smaller than the ±1 % ADC uncertainty (about 40 mV). It also needs the stacked
0805s that the 09-14 rework rejected for leakage on a high-impedance node.

Rework: R11 is the leg on BQ25504 pin 7 (VRDIV). Marking 4994 vs the old 4424. Meter the new part
before fitting. Clean the flux under R11 and R14, because leakage across R14 raises VBAT_OV.

## 3. Verify

1. Compare a DMM reading on the cell with `raw_battery_mv` at the same moment. This pins the ±1 %
   ADC question, which is the largest remaining uncertainty.
2. Put it in strong light until it caps. The plateau (hourly median) should flatten at ~4.12 V on
   the dashboard. Anything still climbing past ~4.16 V means R11 is wrong or the body-diode path is
   conducting again. Check SP+.

USB charging (BQ25170, R8 = 27 kΩ) still tops the cell to 4.20 V. It is a separate path that this
change does not touch.

## 4. Why this week's chart looks the way it does (not the divider)

**The cell has not reached its ceiling since about 2026-11-12.** Daily p95 fell from 3866 (October)
to 3825 (11-15), 3768 (11-22) and 3715 (11-30). The cell hit the BQ25504 undervoltage cutoff twice:
3081 mV at 11-25 08:32 and 3082 mV at 12-01 07:05, the same cutoff as 3075 mV on 10-07. The "stops at
3.78 V, then creeps toward 3.8 V" behaviour is the harvest running out, not a ceiling. Raising VBAT_OV
stores the surplus on days like October's, when the cell sat at the cap for 3-4 h a day. It does not
add energy in December light.

Night-only discharge (18:00-06:00, hourly medians, 09-18 onward), median slope by voltage band:

| band (mV) | hours | slope |
|---|---:|---:|
| 3700-3850 | 667 | −0.5 to −1 mV/h |
| 3550-3650 | 21 | −10 to −15 mV/h |
| 3300-3500 | 15 | −30 to −50 mV/h |
| 3150-3250 | 4 | −55 to −80 mV/h |

The load stays the same at every voltage: the same 70 s wake every time. The cell's charge per
millivolt collapses below ~3.65 V, which is the knee of a Li-ion open-circuit curve. On the plateau a
millivolt is worth roughly 20-50 times more charge than it is near 3.4 V. That is also why the 12-01
recovery ran 3230 → ~3740 mV within hours and then appeared to stop: it had re-entered the plateau.
These magnitudes are measured. Attributing them to the open-circuit curve is inferred, not tested.

## 5. Dark ride-through: ceiling and cell count (added the same day)

Measured anchor: from the cap (~3.85 V, 2026-09-30), the probe lasted about **7.1 days** to the
10-07 cutoff. Lighting during 10-01 to 10-05 is NOT STATED. Board temperature was 17-25 °C in every
run-down, so these are room-temperature figures.

The rest of this section is INFERRED from a generic LiPo open-circuit table, scaled to that anchor.
The cap of ~3.83 V true is about 47 % state of charge, so the load is about 6.6 % of a 150 mAh cell
a day, roughly 10 mAh/day. The 09-15 budget was 3 mAh/day. A 4.08 V cap is about 85 %. The cutoff
(~3.08 V telemetry) is about 0 %.

| configuration | charge usable from full | full darkness |
|---|---:|---:|
| now: 1 cell, 4.42 M | 0.47 x 150 = 70 mAh | ~7 days (measured) |
| 1 cell, R11 4.99 M | 0.85 x 150 = 128 mAh | ~13 days |
| 2 cells, R11 4.99 M | 255 mAh | ~25 days |
| 3 cells, R11 4.42 M | 211 mAh | ~21 days |
| 3 cells, R11 4.99 M | 383 mAh | ~38 days |

Late November had a net deficit of about 3.6 %/day of one cell, roughly 5.4 mAh/day: 11-12 at the
cap to the 11-25 cutoff, with some light. Starting full, 3 cells at 4.99 M would cover about 70 days
of that deficit. A larger pack also takes proportionally longer to refill after a storm.

The "only a few days" seen on the 12-01 chart is a run-down that STARTED at ~3.75 V, about 25 % state
of charge, not from full. 3.70 V to cutoff took about a day in both November runs: 11-24 09:00 to
11-25 08:32, and 11-30 06:00 to 12-01 07:05.
