# Water left with the R/C span learned at each watering (2026-12-17)

The maintainer's concern: water left depends on the fixed R/C span of 4.25, which only a scale can check. This
tests a span learned from each pot's own waterings instead. In the Dugtrio pot, 4.25 read 12-16 points wetter
than the scale (`MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md`).

Script: `MSV4/research/watering/msv4_per_watering_span.py`. Plot: `data/sensor_logs/latest/per_watering_span_vs_scale.png`.

## Definition (the same for probe and scale)

- **0 %** is where the previous watering happened. On the probe, that is the temperature-corrected ln(R/C) at the
  last hour before the probe saw the watering. On the scale, it is the last weighing before that watering.
- **100 %** is this cycle's wettest point. On the probe, that is the lowest settled value since this watering. On the
  scale, it is the heaviest weighing within 36 h after it.
- Every value is causal and needs no user input. The first watering in a record teaches nothing, because it only
  ends the insertion transient.

## Measured, through SOIL_END (2026-11-20)

The learned span is the probe's rise above that cycle's floor when the next watering came. The water used comes
from the scale.

| Pot | Cycle | Learned span | Water used | Span per 100 g |
|---|---|---|---|---|
| Begonia (s11) | 10-18 → 10-27 | 4.39 | not weighed | – |
| | 10-27 → 11-05 | 4.01 | 281 g | 1.43 |
| | 11-05 → 11-14 | 4.03 | 283 g | 1.42 |
| Alocasia (s10) | 10-10 → 10-19 | 2.10 | 500 g | 0.42 |
| | 10-19 → 10-30 | 2.46 | 448 g | 0.55 |
| | 10-30 → 11-10 | 1.72 | 288 g | 0.60 |
| | 11-10 → 11-15 | 1.69 | 158 g | 1.07 |

Probe minus scale, in percentage points, at every weighing in the cycles with both anchors weighed (all Alocasia):

| Cycle | Weighings | Learned span: median, worst | Fixed 4.25: median, worst |
|---|---|---|---|
| 10-19 (294 g range) | 18 | +13, +24 | +42, +83 |
| 10-30 (107 g range) | 6 | +44, +149 | +51, +202 |
| 11-10 (124 g range) | 4 | +24, +28 | +31, +43 |
| 11-15 (398 g range) | 1 | −8 | +10 |

- **Begonia:** the routine was steady at 281 and 283 g, and so was the learned span, at 4.0-4.4. That is
  where 4.25 came from, so learning changes little there.
- **Alocasia:** the learned span was 1.7-2.5, not 4.25. In the one long weighed cycle (10-19), the learned curve
  reached 0 % about 1.8 days after the scale. The fixed curve never got below 47 %.
- **The learned span depends on how much water went in.** On the Alocasia, span per 100 g went from 0.42 to 1.07
  as waterings shrank from 500 to 158 g. The rise did not shrink with the watering. After a small watering, the
  span carried over from the last cycle reads too wet (the 10-30 cycle).
- On the scale, the 10-30 cycle's range is only 107 g, so every gram is about 1 percentage point. Its percentages are
  fragile.
