# Water left: the R/C temperature coefficient, fitted against the scale (2026-12-16)

The card's water left is `ln(Rsoil / soil C) + TEMP_K × (tip − 20 °C)`. Until 2026-12-16, `TEMP_K` was 0.012
(1.2 %/°C). On sunny days the uncorrected part made a multi-hour bump every afternoon: the tip warms about 5 °C
from about 9:00 to 14:00, and the curve flattens or rises 0.7–1.1 points until about 18:00. The bump is shown in
`data/sensor_logs/studies/temperature/water_left_thermal_replay.png`.

## Why 0.012 was low

0.012 came from the 12-15 season fit: the hourly residual from a 24 h median, regressed on the tip residual.
That is a within-day fit, and the sun warms the tip and dries the pot in the same hours, which pulls it low.
The same fit gave ln R only 0.71–0.78 %/°C, where the scale gives about 1.9. The 2026-10-27 check
(`MSV4_SENSOR10_TEMPCO_CHECK_2026-10-27.md`) showed this bias for resistance.

## Against the scale

`MSV4/research/moisture/msv4_rc_tempco_scale.py` uses the same interval regression as `msv4_tempco_check.py`.
It only uses pairs of weighings in the same drydown that start 30 h or more after a watering.
Miss is the rms grams over those intervals.

| Pot | Intervals | ln R | −ln C | ln(R/C) | R/C miss at 0.012 → 0.033 |
|---|---|---|---|---|---|
| Alocasia, cycles 1–2 | 32 | 1.89 ± 0.17 | 1.43 ± 0.13 | **3.29 ± 0.29** | 12.4 → 7.2 g |
| Alocasia, all cycles | 39 | 2.21 ± 0.24 | 1.69 ± 0.21 | 3.88 ± 0.44 | 17.1 → 12.2 g |
| Begonia, to the 11-20 pull | 8 | 3.06 ± 1.27 | 2.22 ± 0.84 | 5.43 ± 2.08 | 8.6 → 7.0 g |

- Resistance falls and capacitance rises with warmth, and both make R/C read wetter, so their coefficients add.
- The Begonia has few intervals, and most span under 1 °C, so it only bounds the value. It rules out 1.2 %/°C.

## Change

`TEMP_K` = 0.033 in `slope.ts`, `msv4_slope_rule.py` and `SlopeRule.h`.

- **Alert timing:** replayed on every MSV4 record (sensors 10, 11, 12, 14), every hourly state is identical at
  0.012 and 0.033. The Begonia's WATER NOW times stay 10-25 03:00, 11-03 02:00 and 11-12 00:00. Only the shown
  water-left curve changes.
- **Tests:** parity fixtures regenerated. Cloud tests pass 137/137. `verify_slope_rule_cpp.mjs` and
  `verify_slope_local.mjs` pass.
- **Deployed 2026-12-16:** receiver-snapshot, dashboard app v27, and both receivers on `tempk-033-v1`. `plant-dashboard`, which draws the History water-left chart, was redeployed later the same night. It bundles its own copy of `slope.ts`, so every slope.ts change needs both functions deployed.

## Limits and open points

- One pot pins the value. The Dugtrio test pot (bare soil) has only one weighed interval.
- Within-day fits in the bare-soil Dugtrio pot gave 0.029–0.031. Bare soil has no midday transpiration, so
  these are the least biased within-day fits, and they agree.
- Probe 5 (sensor 14) is in a live Begonia. Its corrected curve keeps a sharp drop at about 12:00–13:00, which
  is probably the plant drinking (inferred). A weighing at about 11:00 and about 15:00 on a sunny day would test it.
- Die-minus-tip is a candidate, not adopted. It was measured in a separate session the same day and not
  reproduced here. On the Alocasia, each model was fitted on one cycle and scored on the other, in rms grams:

  | Model | Cycle 1 → cycle 2 | Cycle 2 → cycle 1 |
  |---|---|---|
  | Capacitance + tip | 9.94 g | 7.99 g |
  | Capacitance + tip, with die−tip | 8.85 g | 6.85 g |
  | R/C + tip | 9.83 g | 7.75 g |
  | R/C + tip, with die−tip | 8.19 g | 6.13 g |

  - The gain is 1–1.6 g. The scale repeats to about 8 g, and there are 13–17 intervals each way, so the gain
    is not yet significant.
  - Only 3 intervals were entirely daytime and 1 entirely overnight.
- Learned per-day coefficients, and night-only fits, are not calibration. The night fit gave resistance
  0.76 %/°C on the Alocasia, against the scale's 1.9.
