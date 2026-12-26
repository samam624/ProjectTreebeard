# 24-hour log R/C replay (2026-12-17)

Run python MSV4/research/watering/msv4_log_rate_replay.py with the archived 10 and 11 histories through SOIL_END.
All nine detected cycles gave positive references from completed hourly buckets 6 through 23.
Fit ln(R/C) against time and tip temperature together using depth-adjusted C. Freeze that slope at 24 h.
Refit the current slope on up to the trailing 24, 36 or 48 h after settling.
Keep the 12 consecutive hours, 25% water-left gate and 14-day backstop. Compare with the default 20% rule.

Use the first pair of weighings at least 20 h apart starting 6-36 h after detection for initial grams/hour.
Compare later nonoverlapping intervals of at least 20 h with that rate. Use median hourly probe ratios
over intervals with at least half coverage. Six cycles supplied 24 intervals including Alocasia Oct 10.
The early scale interval can end well after hour 24. Long intervals hide crossing times, especially
Begonia Nov 5 (94-218 h). Half the initial mass loss rate is a test target, not a proven watering need.
Fit 5-100% in one-point steps maximizing balanced classification accuracy (lower median of ties).
Refit without each cycle for held-out counts. Alert hours use the full fit.

| Window | Line | Held-out slow detected | Other correctly rejected | Median absolute error on 16 paired intervals | Begonia Oct 18 / Oct 27 / Nov 5 alert hours |
|---|---|---|---|---|---|
| Live | 20% | - | - | 17.0 pp | 157 / 158 / 153 |
| 24 h | 53% | 7/12 | 11/12 | 11.2 pp | none / 155 / 103 |
| 36 h | 59% | 9/12 | 10/12 | 12.2 pp | none / 121 / 103 |
| 48 h | 64% | 8/12 | 10/12 | 13.1 pp | none / 127 / 103 |

For paired errors continue the live ratio after its alert by disabling latching only for scoring.
The scale reference differs from both probe references. These are repeated observations in two pots.
No other gated alerts. Without the gate all three variants flag four Alocasia cycles. For the 24 h
window the held-out line on Oct 27 is 54%, firing at 130 h. Oct 18 has no matching scale series and
requires a 105% line to trigger. Changing the scale target to 40% or 60% still misses Oct 18 and fires
at 103 h on Nov 5. Keep the experiment offline pending further weighed cycles.
