# Starting the WATER NOW ratio sooner than 84 h (2026-12-17)

The maintainer asked whether the wait after a watering can be shortened. Script:
`MSV4/research/watering/msv4_ref_window_sweep.py` (`--no-hold` scores the slope trigger without the water-left hold).

## Where the wait comes from

After each watering, the drying-speed ratio on the History drying chart and the WATER NOW trigger only exist from
**SETTLE + GAP + WIN = 12 + 48 + 24 = 84 h**:

- rate = (24 h median of soil C ending 48 h ago) − (24 h median ending now)
- the reference is the first positive rate at 84 h

The card's water-left number (R/C against the wet floor) has no such wait: it carries on through the watering. The
**earliest possible start is WIN + GAP**, because the rate needs two windows. SETTLE only adds to that.

## Method

The same rule runs causally, hour by hour, on the same inputs:

- spliced soil C
- the depth-step clock
- the water-left hold (25 %)

It runs on the two weighed pots, sensor 11 (Begonia) and sensor 10 (Alocasia), up to SOIL_END (2026-11-20). That
is 9 cycles.

Each config is scored on four things:

- **Track:** the median |probe ratio − scale ratio| from 84 h onward. The scale ratio uses the same windows and
  reference, with weights interpolated between weighings.
- **Jitter:** the median change of the ratio over 24 h.
- **Matched level:** the line whose alerts land closest to the live rule's alerts.
- **Shift:** how far the alerts move at that level, and at 0.20.

## Results

Without the hold, the live rule alerts in only 4 of the 9 cycles: Begonia 10-18, 10-27 and 11-05, and Alocasia
10-30. With the hold, it alerts in 3, because the Alocasia is blocked. The Alocasia ratio flattens out at
0.35-0.45. Alert matching therefore rests on 3-4 events, and the matched level is fitted to those same events
(in-sample).

Slope trigger alone (`--no-hold`):

| WIN/GAP/SETTLE | Starts | Track ≥84 h | Jitter | Matched level | Shift at matched level (median, worst) | At 0.20 (median shift) |
|---|---|---|---|---|---|---|
| **24/48/12 (live)** | **84 h (3.5 d)** | 0.18 | 0.096 | 0.20 | 0, 0 | 0 |
| 24/48/0 | 72 h (3.0 d) | 0.20 | 0.102 | 0.18 | 0 h, 10 h | −6 h |
| 24/36/12 | 72 h | 0.20 | 0.123 | 0.17 | −8 h, 12 h | −15 h |
| 24/36/0 | 60 h (2.5 d) | 0.19 | 0.128 | 0.16 | −2 h, 13 h | −17 h |
| 24/24/12 | 60 h | 0.20 | 0.135 | 0.15 | −18 h, 21 h, 1 alert lost | −36 h |
| 24/24/6 | 54 h | 0.23 | 0.132 | 0.14 | −6 h, 17 h, 1 lost | −40 h |
| 24/24/0 | 48 h (2.0 d) | 0.22 | 0.120 | 0.13 | −14 h, 89 h | −40 h |
| 12/24/12 | 48 h | 0.23 | 0.127 | 0.13 | −6 h, 21 h, 1 lost | −46 h |
| 12/24/6 | 42 h | 0.21 | 0.115 | 0.13 | −20 h, 95 h | −46 h |
| 12/12/6 | 30 h (1.2 d) | 0.27 | 0.138 | 0.14 | −10 h, 106 h, 1 added | −44 h |

With the hold (live), the matched levels come out about 0.01-0.02 lower. The ordering is the same. 24/48/0 has a worst
shift of 5 h at level 0.17.

Findings:

- **Dropping the 12 h settle (24/48/0)** starts the ratio 12 h sooner, at 3.0 days. It is almost free:
  - jitter rises from 0.096 to 0.102;
  - track goes from 0.18 to 0.20;
  - at level 0.18 every alert lands within 10 h of the live rule.

  The first 24 h window is a median, so the few draining hours at its start barely move it.
- **GAP 36 h with no settle (24/36/0)** starts at 2.5 days. Jitter is 33 % higher. At level 0.16 the alerts stay
  within 13 h of the live rule.
- **At 2 days or less** (GAP 24 h, or 12 h windows), the line has to drop to 0.12-0.14 to keep the same alerts,
  and the worst case still moves by 36-106 h. On the Alocasia 10-30 cycle, 24/24/0 fires 89-93 h early.
  - A shorter gap moves the reference into the fast phase just after watering (the gain knee). That makes the
    reference rate bigger, so the ratio falls faster.
  - A shorter gap also makes the difference between the two medians smaller compared with their noise.
- **At an unchanged 0.20, every shorter config fires earlier.** So the default line (the card's `waterLine` 20 %)
  would have to move with the windows.
- The early-hours track numbers the script prints (before 84 h) are trivially small. Just after the reference,
  both ratios sit near 1, so they are **not** evidence of accuracy.

## What the 84 h wait has actually cost

- On the record, it never delayed a WATER NOW. The earliest live alert came at 153 h.
- The shortest cycle (Alocasia, from 11-15) was 110 h and never alerted under any config.
- The wait delays only two things: when the drying chart's line appears, and the first hour at which the rule
  could fire.

## A preliminary 42 h line on the chart, handing off at 84 h (checked the same day)

The second-opinion sweep (`msv4_window_sweep.py`, 21eacdd) proposed a split:

- a preliminary drying speed from 42 h, using WIN 6, GAP 24 and SETTLE 12;
- the 84 h reference kept for WATER NOW.

This section measures what the preliminary ratio reads at the hour the established one takes over. The
established ratio is 100 % by definition at that hour.

| Cycle | Preliminary at 84 h | Hours at ≤ 50 % before the handoff |
|---|---|---|
| Begonia 10-18 | 58 % | 0 |
| Begonia 10-27 | 46 % | 3 |
| Begonia 11-05 | **22 %** | 15 |
| Begonia 11-14 | 76 % | 0 |
| Alocasia 10-10 | 109 % | 0 |
| Alocasia 10-19 | 45 % | 3 |
| Alocasia 10-30 | 57 % | 0 |
| Alocasia 11-10 | 63 % | 0 |
| Alocasia 11-15 | 47 % | 1 |

- The line would jump up by a median of 43 points at 84 h.
- On the Begonia 11-05 cycle, it sat 2 points above the 20 % line before jumping to 100 %.
- This is the mismatch removed earlier the same day (bb3d35a): a chart rate that is not the alert's own rate.

The R/C half of that proposal changes only the first insertion into a pot:

- FLOOR_MIN 3 gives the first value about 9 h sooner after insertion, not after a watering.
- After a watering, water left is already continuous.
