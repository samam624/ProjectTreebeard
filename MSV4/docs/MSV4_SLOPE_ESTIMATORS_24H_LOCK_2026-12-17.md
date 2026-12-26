# Other slope estimators, and can the reference lock at 24 h? (2026-12-17)

The question: the shorter-window sweeps (`MSV4_REF_WINDOW_SWEEP_2026-12-17.md`) only compressed the two-median rate.
Would a different slope estimator let the reference lock in about 24 h?

Script: `MSV4/research/watering/msv4_slope_estimator_test.py`.

- `--day` uses whole-day weighing intervals.
- `--channel C|lnC|lnRC|lnR` picks the signal.
- `--compare` prints section 4.

Data: sensor 11 (Begonia) and sensor 10 (Alocasia) up to SOIL_END, with their weighings.

## What a ratio needs

The ratio is rate now / rate at the reference. For it to mean the same as the plant's water use, the probe's
**gain** must be the same at the reference as later. Gain here is the probe's drying rate per gram lost
(probe rate / scale rate). If the reference-period gain is X times the late gain, every later ratio reads X times too
low. That holds whatever estimator produced the rates.

## Estimators

All of them run on the spliced in-soil soil C the live rule uses:

- **med2:** the live two-median arithmetic.
- **ols:** least squares.
- **theil:** Theil-Sen, the robust one.
- **ols_T:** time and tip temperature fitted together.
- **ols_Tk:** a fixed temperature coefficient from the scale, then least squares.
- **ols_d:** least squares plus a 24 h sine and cosine.
- **Adaptive lock:** grow the window from 6 h, and lock at the first hour (at least 18 h) where the AR(1)-inflated
  relative SE is ≤ Q.

Sign check: soil C **rises** with tip temperature. In-window fits give +0.5 to +1.7 %/°C. That matches the scale's
+1.43 %/°C for ln C.

## 1. Noise is not what needs three days (measured, all 8 cycles, no scale needed)

How much the reference moves if the lock shifts ±3 h, plus the regressions' relative SE:

| Estimator | Lock 24 h | Lock 36 h | Lock 84 h |
|---|---|---|---|
| med2 | ±25 % | ±5 % | ±4 % |
| ols | ±9 %, SE 20 % | ±2 % | ±2 % |
| theil | ±10 % | ±3 % | ±2 % |
| ols_T | **±7 %, SE 8 %** | ±4 % | ±2 % |
| ols_Tk | ±11 %, SE 16 % | ±4 % | ±2 % |
| ols_d | ±24 %, SE 13 % | ±5 % | ±2 % |

- The adaptive lock with ols_T at Q 0.10 locks at 18-28 h in 7 of 8 cycles. The eighth, Alocasia 11-15, locks at
  44 h.
- ols_d is unstable at 24 h. With one day of data, the daily sine and the drying slope cannot be separated.

## 2. The probe's gain is not constant after a watering (measured against the scale)

The plant's own water use swings 2-4x between day and night: Alocasia intervals of 10-14 h read 169, 48, 106 and
34 g/day. So only weighing intervals of at least 20 h are used.

Gain relative to the cycle's gain from 84 h on, median, ols_T:

| Signal | 6-30 h | 30-54 h | 54-84 h | 84-120 h |
|---|---|---|---|---|
| soil C, pF (live) | **2.86** | 2.00 | 1.83 | 1.14 |
| ln C | 1.37 | 1.05 | 1.13 | 1.00 |
| ln(R/C) | 1.34 | 1.04 | 1.02 | 1.02 |
| ln R | 1.33 | 1.04 | 0.96 | 1.05 |

- The other estimators show the same profile on each signal.
  - On C, the first day reads 1.8-2.9x.
  - On the log signals, it reads 1.1-1.4x.

  The bias does not come from the estimator.
- On linear C, the same grams lost move C by more pF while C is still high after a watering. That is most of the
  "knee".
- Taking logs removes most of it.

First-day gain per cycle (ols_T, the first whole-day interval, / gain from 84 h on):

| Cycle | C | ln C | ln(R/C) | ln R |
|---|---|---|---|---|
| Begonia 10-27 (27-58 h) | 2.49 | 1.05 | 1.04 | 1.04 |
| Begonia 11-05 (7-44 h) | 6.07 | 1.61 | 1.54 | 1.49 |
| Alocasia 10-10 (16-39 h)* | 0.80 | 0.50 | 0.45 | 0.42 |
| Alocasia 10-19 (10-32 h) | 2.13 | 1.14 | 1.14 | 1.16 |
| Alocasia 10-30 (19-53 h) | 2.00 | 1.44 | 1.25 | 1.14 |
| Alocasia 11-10 (17-38 h) | 3.59 | 1.85 | 1.90 | 1.94 |
| Spread (max/min) without * | 3.0x | 1.8x | 1.8x | 1.9x |

\* Alocasia 10-10 is the first watering after that probe's insertion, about 21 h earlier, so it is still in the
insertion transient. It is low in every channel.

## Answer

- **Locking the reference statistically in about 24 h is achievable.** The temperature-aware regression (ols_T) does it
  with about 8 % SE. The two-median method does not; it gives ±25 %.
- **On soil C in pF, a 24 h reference is biased.** It inflates later ratios 2-6x, varying by cycle. No estimator
  fixes that, because the probe's pF per gram is not yet constant.
- **On a log signal, a first-day reference is biased by only 1.0-1.9x** (spread 1.8x), close to the late-cycle
  gain. ln(R/C) is the same signal the water-left card uses.

Not done yet: an end-to-end alert replay with a log-signal rule locked at 24 h. That replay has three things to
handle:

- **The line has to be re-set.** The R/C rate ratio levels off at about 0.35-0.45, like the plant's own use
  (`MSV4_POT_MEMORY_PLAN_2026-12-14.md`, "The rate on R/C"), so a 0.2 line on it would rarely fire.
- **The log signals drift late in the cycle.** Begonia 10-27 at days 7-9 reads 1.3-1.5x, so the ratio stays higher
  late.
- **The evidence is thin.** It rests on 5-6 cycles with early weighings, in two pots.

## Later the same day: the "Oct 18" miss, and a running-peak reference

A second-opinion replay (local commit da51a07, `msv4_log_rate_replay.py`) ran a frozen 24 h ln(R/C) reference
end to end. On the Begonia 10-18 cycle it needed a 105 % line.

That cycle is not special. On ln(R/C), the Begonia's first day dries **slower** than days 2-4 in 3 of 4 cycles. The
table shows the ols_T rate in ln units per day.

| Begonia cycle | Day 1 | Days 2-4 |
|---|---|---|
| 10-18 | 0.36 | 0.79 |
| 10-27 | 0.57 | 0.64 |
| 11-05 | 0.97 | 0.41 |
| 11-14 | 0.48 | 0.74 |

The Alocasia is fastest on day 1 in every cycle.

A frozen first-day reference is therefore too low in most Begonia cycles. Instead, take the reference as the
**fastest rate seen so far**, from 24 h to 84 h; this is the unstressed rate. The ratio is the current rate / that
peak. The current rate is a 36 h trailing ols_T on ln(R/C).

Ratio in the last 12 h before each real watering:

| Cycle | Frozen 24 h | Running peak (peak hour) |
|---|---|---|
| Begonia 10-18 | 106 % | 47 % (84 h) |
| Begonia 10-27 | 58 % | 42 % (77 h) |
| Begonia 11-05 | 22 % | 22 % (55 h) |
| Begonia 11-14 | 66 % | 37 % (81 h) |
| Alocasia 10-10 | 64 % | 64 % (24 h) |
| Alocasia 10-19 | 46 % | 45 % (26 h) |
| Alocasia 10-30 | 23 % | 23 % (24 h) |
| Alocasia 11-10 | 30 % | 30 % (24 h) |
| Alocasia 11-15 | 57 % | 56 % (26 h) |

- On the Begonia, the peak lands at 77-84 h, so the 84 h cap binds there. Its reference is provisional until about
  day 3.5.
- The ratio is shown from 24 h. It never exceeds 100 % and has no jump: when the peak rises, the ratio is at
  100 % at that moment.

Not yet replayed with the trigger, the hold or a held-out line.

## Full replay of the running-peak rule (same day)

Script: `MSV4/research/watering/msv4_peak_ref_replay.py`.

Plots:

- `data/sensor_logs/latest/peak_ref_replay_cycles.png`: one panel per cycle.
- `data/sensor_logs/latest/peak_ref_replay_season.png`: the whole season from insertion, with water left.

The rule, hour by hour:

- **Signal:** ln(R/C), with depth and contact steps spliced out.
- **Speed:** least squares on time and tip temperature over the trailing 36 h, growing from 6 h.
- **Reference:** the fastest speed from 24 h to 84 h.
- **Trigger:** the ratio stays at or below the line for 12 h, and water left is at or below 25 %. Water left is
  computed on the per-watering learned span, with the fixed 4.25 used until a span has been learned.
- **Backstop:** 14 days.

The cycles ending 11-14 (Begonia) and 11-15 (Alocasia) end at the 11-20 pull, not at a watering.

Alert hours at a 45 % line, with the next real watering in brackets and the scale ratio at the alert in parentheses:

| Cycle | Proposed | Live (C, 84 h, 20 %) |
|---|---|---|
| Begonia 10-18 [215] | 142 | 157 |
| Begonia 10-27 [219] | 135 (45 %) | 158 (45 %) |
| Begonia 11-05 [218] | 105 (38 %) | 153 (38 %) |
| Begonia 11-14 [pulled 139] | – (blocked by the hold; ratio 35 % from day 5) | – |
| Alocasia 10-10 [198] | – (ratio stayed ≥ 60 %) | – |
| Alocasia 10-19 [279] | 226 (40 %) | – |
| Alocasia 10-30 [250] | 116 (54 %) | – |
| Alocasia 11-10 [141] | 117 (46 %) | – |
| Alocasia 11-15 [pulled 110] | – | – |

Summary:

- **Proposed:** 6 of the 7 cycles that ended in a watering get an alert, every one before the real watering, 1.0-5.6
  days ahead.
- **Live:** 3 of 7.
- **The line is not the deciding setting.** At 40-55 % the alerts are the same, except Begonia 10-27 at 40 % (165 h).
  The learned-span hold sets most alert times; it delays the ratio's own crossing by 4-28 h.
- **With the live fixed-span hold**, only the 3 Begonia alerts fire.
- **The scale cannot separate the two rules.** Its intervals are long, so the proposed and live Begonia alerts land
  in the same scale interval.

## Correction: the Alocasia was overwatered (maintainer, same evening)

The replay above counted "alert before the real watering" as a success, and that criterion was wrong for the Alocasia.
fleet.json (`watering_history_interpretation`, `plant_condition`) records three things:

- the overwatering was led by the display (10-21);
- smaller waterings were deliberate from 10-30;
- on 12-08: "it hadn't dried out yet when I was watering".

At each proposed Alocasia alert, the pot was still wet:

| Cycle | Alert | Pot | Water left, fixed span | Water left, learned span |
|---|---|---|---|---|
| 10-19 | 226 h | 4573 g | 49 % | −7 % |
| 10-30 | 116 h | 4561 g (110 g below that watering) | 48 % | 25 % |
| 11-10 | 117 h | 4503 g | 45 % | 24 % |

The driest weighing of the season was 4424 g.

- **A speed ratio cannot tell a dry pot from a plant using less water.** A plant stressed by overwatering slows its
  drying in wet soil. The water-left check is the only guard.
- **The learned span learns from the user's watering points.** Waterings while still wet give a short span, which
  opens the guard. That is habit learning, which was set aside on 12-08.
- **The fixed span (4.25, from the healthy Begonia) blocked every one of these alerts.**

**Conclusion:**

- Keep the fixed-span hold, not the learned span.
- With it, the proposed rule alerts on the Begonia at 142, 121 and 103 h (live: 157, 158 and 153 h) and makes no
  Alocasia alert.
- The Alocasia tests only "no WATER NOW while wet". The timing evidence is the 3 Begonia cycles.

The same objection applies to the Alocasia result in `MSV4_PER_WATERING_SPAN_2026-12-17.md`: its 0 % is the
user's watering point.

## Against the maintainer's Begonia interval (same evening)

The maintainer said the Begonia should be watered about once a week, and that under 6 days is most likely too early.
This is recorded in fleet.json under `watering_interval_judgment_2026_12_17`.

WATER NOW day on the Begonia, with the fixed-span hold:

| Line | 10-18 | 10-27 | 11-05 |
|---|---|---|---|
| 25 % | – | – | 5.6 |
| 30 % | – | – | 5.2 |
| 35 % | – | – | 4.8 |
| 40 % | 6.0 | 6.9 | 4.3 |
| 45-60 % | 5.9 | 5.0 | 4.3 |
| **Live (soil C, 84 h, 20 %)** | **6.5** | **6.6** | **6.4** |

**No single line on the proposed rule puts all three cycles at 6 days or more.** The ln(R/C) ratio levels off at
37-43 % on 10-18 and 10-27, and drops to 26 % by day 4.5 on 11-05.

The live soil-C ratio keeps falling to 20 % and lands all three at 6.4-6.6 days. Its tracking against the scale is
worse, yet that same late-cycle steepening makes its timing better.

**Conclusion: the live rule's timing stands.** The proposed rule is not a replacement for WATER NOW. The 24 h start is
a display question only, since no recorded alert came before day 6.4.
