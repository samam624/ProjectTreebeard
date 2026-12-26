# Multi-signal watering model: first offline test (2026-12-07)

An offline test of the "when to water" model discussed on 2026-12-07, run on the real records of
sensors 10 (Alocasia) and 11 (a Begonia) and scored against the scale. Nothing here runs on the
receiver or in the cloud; `region.ts` is unchanged.

**Alocasia interpretation, clarified by the maintainer on December 7.** Following the scale led
to overwatering. The maintainer deliberately gave the plant less water and watered less often
to allow it to recover. Use these cycles to test watering detection, retained water, and
drydown forecasts. The healthy watering window for this plant is unknown. Throughout this
study, “early” and “late” for the Alocasia describe timing against a historical weight crossing.
Neither period supplies a target for a plant-care recommendation.

## Refill-aware replay, December 7

The revised offline model detected all nine previously identified waterings. After the two
small top-ups, its first watering alerts fell 11 hours before and 24 hours after the
interpolated scale crossing. The full-watering Alocasia result stayed within one hour.

| Record and watering | Region replay | Original fusion, rescored | Refill-aware | Estimated weight at revised alert |
|---|---:|---:|---:|---:|
| Alocasia, Oct 19, full watering | 74 h late | 1 h late | 1 h late | 4638 g |
| Alocasia, Oct 30, 192 g retained | 105 h late | 70 h late | 11 h early | 4659 g |
| Alocasia, Nov 10, 219.5 g retained | 139 h late | 133 h late | 24 h late | 4587 g |
| Begonia, Nov 5 | 24 h early | 28 h early | 28 h early | 1083 g |

**How the decision works.** The first two settled waterings teach the dry and wet capacitance
levels for that installation. When a watering settles in the lower half of that range, the model
estimates the refill from the capacitance rise. It also carries forward how far the pot had
already dried before watering, using the capacitance loss over the last 48 hours of the teaching
drydown to convert that deficit into hours. A deeper starting deficit brings the next alert
forward. For other fills, or when the capacitance history is insufficient, it uses the average
of the fixed-line and timer estimates. The cycle-relative and drying-rate estimates remain
available for comparison. The scale and the watering amounts enter only the scoring.

The half-range cutoff is a design choice made during this retrospective analysis. The two top-ups
settled at 24% and 34% of the learned capacitance range. The next Alocasia watering settled at
68%, and the Nov 5 Begonia watering at 66%. Nearby cutoffs from 40% through 60% would classify
these examples the same way. There are only two measured top-ups, both from one pot.

**Handling.** A confirmed watering also requires contact capacitance to rise above the preceding
window and derived soil capacitance to clear a minimum rise. After teaching, that minimum is
the larger of 0.5 pF and 10% of the taught capacitance span. A positive moisture step with
conflicting capacitance evidence can now produce “check pot” until the next confirmed watering.
In the synthetic test a +1700-unit knock with a +3 pF capacitance step left the timer and
teaching intact and produced “check pot.” A disturbance that reproduces all three watering
signals can still be counted as a watering.

On return from a pull, the model compares the change in tip temperature to the same clock hours
in the previous three days of that drydown. Both the moisture and capacitance records resume
after the return settles. The original injected +600-unit pull was estimated at +594 (previously
+310). The −700-unit sun trip was estimated at −737. Across all four original disturbances the
first revised alerts moved by 0, 0 and 2 hours in the three scored Alocasia cycles. Across
12 additional synthetic five-hour pulls starting at 06:00, 12:00 and 18:00 PDT on Oct 22–25,
the worst absolute splice error fell from 340 to 234 units. Median error rose from 70 to 73 units.
These are simulations of handling on a real drydown.

**What the scale establishes.** The replay timestamps an alert at the end of the hour that
supplied its readings. Each scale crossing is interpolated between above-target and below-target
weighings from the same watering cycle. The Nov 10 crossing was already bracketed between
00:35 and 17:59 PST, before the model could use its 12–24 h settling window. The previous
scorer lost that first weighing and assigned the crossing to 17:59. Estimators with missing
readings now abstain, and alerts remain paused through the return from a pull.

The Alocasia benchmark of 4639.5 g is the mean of two historical pre-watering weights.
The later waterings were part of a recovery intervention. The Begonia target of 1059 g was chosen in hindsight, and the
weighings bracketing its Nov 5 cycle crossing were over five days apart. In its earlier Oct 27
cycle, the model alerted at about 1092 g and the last pre-watering weighing was 1068 g. Neither
pot's final cycle had a measured crossing or a revised alert. New cycles with recorded waterings
and weights are needed to assess transfer to other pots, altered watering preferences, real
handling, fertilizer and rain.

The current script and plots reproduce this revised replay. Run
`python MSV4/research/common/msv4_watering_model.py --self-test` for synthetic regression checks and
`python MSV4/research/common/msv4_watering_model.py` for the historical replay with the local raw caches,
Node and Matplotlib. The original experiment follows for comparison.

## Original experiment

- Script: [`MSV4/research/common/msv4_watering_model.py`](../research/common/msv4_watering_model.py) (`--self-test` passes)
- Plots: [`data/sensor_logs/studies/watering-model/`](../../data/sensor_logs/studies/watering-model/)
- Inputs: the local raw caches (sensor 10 through 2026-11-20 11:43, sensor 11 through 11:43), cut at
  the end of the soil test (2026-11-20 11:14 PST); weighings and waterings from `MSV3/fleet.json`.

## What the model does

1. **Context gates.** Each hour is in soil, in air, hot, or a gap; RSSI shifts are flagged.
2. **Events.** Steps are classified as insertion, heat, watering (the number and the derived soil
   capacitance both rise) or shift. Shifts and returns to soil are spliced out.
3. **Teaching.** The first two waterings teach the line, the settled level, the step and the interval.
4. **Four estimators.**
   - E1: fixed line
   - E2: line relative to this cycle's settled level
   - E3: timer scaled by this watering's step
   - E4: drying rate relative to just after settling

   FUSED is their median. FUSED E1+E3 is the mean of those two only.

**Truth.** A cycle's true water-now moment is when the weighed pot crosses the water-now weight:
- **Sensor 10: 4640 g,** the mean of 4674 and 4605 g, its two teaching waterings.
- **Sensor 11: 1059 g,** the mean of 11-05 and 11-14. That is hindsight: its teaching waterings were not weighed.

**Baseline.** `region.ts` replayed hour by hour from each production reset.

## Results, hours late (+) or early (−) vs the scale, with the weight at the first "water now"

| Record | Cycle | region.ts | FUSED | E1 | E2 | E3 | E4 |
|---|---|---|---|---|---|---|---|
| s10 real | 2 (10-19, 463 g) | +73 h, 4551 g | **+0 h, 4639 g** | +54 h | +74 h | −31 h | −119 h |
| s10 real | 3 (10-30, 192 g) | +104 h, 4536 g | +69 h, 4572 g | +83 h | never | +63 h | +16 h |
| s10 real | 4 (11-10, 219.5 g) | +127 h, 4487 g | +121 h, 4491 g | +104 h | never | +127 h | +39 h |
| s10 real | 5 (11-15) | pot never reached 4640 g; all silent (correct) except E4 | | | | | |
| s11 real | 2 (11-05) | −25 h, 1080 g | −29 h, 1083 g | −44 h | +6 h | −18 h | −133 h |
| s10 stress | 2 | **never** | +6 h, 4630 g | +77 h | +99 h | −31 h | −119 h |
| s10 stress | 3 | +32 h | +76 h | +111 h | never | +63 h | +14 h |
| s10 stress | 4 | +119 h | never | never | never | +127 h | +39 h |

- FUSED E1+E3 gave the same hour as FUSED in every cycle, so the median was already discounting E2 and E4.
- Sensor 10, cycles 2-4: mean lateness was 101 h for `region.ts` and 63 h for FUSED.

**The stress test.** Four disturbances were written into sensor 10's real record; the scale is untouched:
- pulled 5 h, back at +600 units
- knocked to −900
- out in the sun 4 h, back at −700
- knocked to +900 with capacitance +0.6 pF

The disturbance signatures are my assumptions, not measurements.

## What works (measured on these records)

- **Waterings.** All 9 real waterings were found within the hour (5 on sensor 10, 4 on sensor 11),
  with no false ones once the drying trend was taken out of the step test.
- **Sensor 11's handling history.** The night outdoors (10-13, RSSI −87 dBm, tip 11 °C) read as air.
  The cup test, with water, salt and the hot bath, became a segment that was never taught. Its soil
  insertion (10-15) started a new segment. No hand reset was needed; production needed a backdated reset.
- **Full-watering cycles.** On the one test cycle after a full watering (sensor 10, cycle 2), FUSED hit
  the scale crossing within the hour. `region.ts` was 73 h late.
- **Stress test.** All four injected disturbances were classified as intended. The FUSED verdict for
  cycle 2 moved only 6 h, while `region.ts` never said water now in that cycle once the pull was in.
- **The pull.** On sensor 11 at 11-20 11:00 (the pull), `region.ts` said WATER NOW; the model paused.

## What does not work

1. **Small waterings, the main failure.** The probe reports a top-up as far more water than it is:

   | Watering | Units per gram of step |
   |---|---|
   | 10-10 (461 g) | 16.1 |
   | 10-19 (363 g retained) | 14.7 |
   | 11-15 (337 g) | 15.6 |
   | 10-30 (192 g) | **22.6** |
   | 11-10 (219.5 g) | **27.4** |

   The 192 g top-up filled about 40 % of the pot's range but read as 80 % of a full step. Every
   level method was therefore 3-5 days late in cycles 3 and 4, and E3's step-scaled timer was
   fooled the same way. This is the blade seeing the top of the pot (the 11-16 "re-wets around the
   blade" inference). It is not drift a splice can remove.
2. **E2 (cycle-relative) never fires after a small watering.** Its line drops with the lower
   settled level, as predicted. Drop it.
3. **E4 (drying rate) is unusable as a trigger.**
   - Sensor 10's taught rate ratio is 0.95, because the log-resistance number dries at a nearly
     constant rate, so E4 flips on noise.
   - It fired 5 days early on both sensors' full cycles, and falsely in sensor 10's cycle 5.
   - It was the least late after the small waterings (+16 h and +39 h), so a rate signal may still
     help as a vote. In grams or capacitance units it may behave differently; that is untested.
4. **Splice accuracy.**
   - Comparing against the same clock hours one day earlier fixed the sun trip (−737 measured for −700).
   - The pull across a dark day (10-22) into a sunny one (10-23) came out +310 for +600, about 20 g.
5. **A knock that also raises capacitance looks like a watering.** The injected +0.6 pF measured
   +0.18 pF against a 0.5 pF threshold, so it passed only narrowly.
6. **Ground truth is thin.**
   - Sensor 10's cycle 5 and sensor 11's cycle 3 ended before the pot reached the target.
   - Sensor 11's target is hindsight.
   - In cycles 3-5 the maintainer deliberately watered drier (4520, 4424 and 4485 g) to stop
     overwatering. Against that later practice, `region.ts`'s late verdicts land close to the
     waterings by accident.

## Not tested here

- Fertilized waterings: none is recorded on MSV4.
- Outdoor rain on MSV4.
- A real (not injected) pull, knock or sun trip during a soil cycle.
- Plant profiles other than "let the top dry".

## Follow-up the same day: where the water lands, and a sign that needs no input

**The maintainer's explanation.** Indoors, where in the pot the water goes matters. A small
watering next to the probe reads like a large one, while the far side of the pot stays dry.
Rain wets a pot evenly. Product constraint (maintainer): **no user input of any kind**; the
display is the only interface.

**How much wetter the probe reads than the scale, in grams of water.** Each weighing is compared
against the reading-vs-weight line of cycles 1-2 (13.35 units/g):

| Cycle | Watering | Excess over the first days | Later |
|---|---|---|---|
| 2 | 463 g | +27 g -> +5 g by day 3.6 | about 0 |
| 3 | 192 g | +60 -> +44 -> +16 to +36 g (day 0.8-4.0) | +40 g on day 10.4 |
| 4 | 219.5 g | +134 -> +108 -> +89 g (day 1.6-3.4) | (watered again on day 5.9) |
| 5 | 337 g | +92 g on day 4.0 | |

- **Measured:** after the top-ups the excess shrinks over several days but does not go to zero,
  and it carries from one cycle into the next.
- **Measured:** over days 1.3-3.4 the reading fell about 600 units a day in both cycle 2 and
  cycle 4, while the pot lost 44 g a day in cycle 2 and 21 g a day in cycle 4.
- **Not separable here:** the pour location for 10-30, 11-10 and 11-15 is not recorded. Water
  staying on one side of the pot (the maintainer's explanation) and water staying near the
  surface around the blade predict the same numbers.

**A sign that needs no input: how fast the reading falls in the first day.** Each figure is the
share of the watering's step lost in that window. The step is from the level before the watering
to the peak.

| Sensor | Watering | 0-24 h | 24-48 h | 48-72 h |
|---|---|---|---|---|
| 10 | 10-10, 461 g | 15 % | 8 % | 11 % |
| 10 | 10-19, 463 g | 24 % | 14 % | 7 % |
| 10 | **10-30, 192 g** | **43 %** | 16 % | 9 % |
| 10 | **11-10, 219.5 g** | **39 %** | 13 % | 12 % |
| 10 | 11-15, 337 g | 20 % | 14 % | 11 % |
| 11 | 10-18, 10-27, 11-05, 11-14 (all 280-340 g in a small pot) | 6-22 % | 12-23 % | 13-20 % |

- **The first-day fall separates the two top-ups (39-43 %) from all 7 full waterings (6-24 %).**
  That is 2 top-ups against 7 full waterings: enough to see the effect, not enough to calibrate
  a correction.
- **Reading the step 24 h after the watering, instead of at its peak,** tightens units per
  weighed gram from 15.0-29.2 to 11.4-17.8. The 11-10 top-up still reads high (17.8).

## Measuring each watering by its level 24 h later (tested the same day)

`msv4_watering_model.py --compare-step` measures each watering by the median 22-26 h after it,
instead of 12-24 h, and scores both versions on the same records. Plot:
[`watering_model_step24h_compare.png`](../../data/sensor_logs/studies/watering-model/watering_model_step24h_compare.png).

**Units per weighed gram (sensor 10):**

| Watering | 12-24 h median | 24 h level |
|---|---|---|
| 10-10, 461 g | 14.3 | 13.8 |
| 10-19, 363 g | 11.6 | 11.3 |
| 10-30, 192 g | 15.2 | 13.8 |
| 11-10, 219.5 g | 18.7 | 18.0 |
| 11-15, 337 g | 13.4 | 12.7 |

The model already measured waterings at 12-24 h, not at the peak. The 15.0-29.2 spread quoted
earlier was peak-based, so most of the gain from waiting had already been taken.

**Verdict changes, hours late vs the scale, sensor 10 real record:**

| Method | Cycle 2 | Cycle 3 | Cycle 4 |
|---|---|---|---|
| FUSED | +1 -> +3 | +70 -> +64 | +133 -> +132 |
| Timer | -30 -> -29 | +64 -> +58 | +139 -> +138 |
| Refill-aware | +1 -> +3 | -11 -> -9 | +24 -> +26 |

Sensor 11 and the stress test moved by 4 h or less.

**It does not fix the late verdicts.** The fixed line, the main vote, does not use the step at
all. The level itself stays high for days after a top-up, and 11-10 still overreads at 18 units
per gram. The verdicts that did move on the top-up cycles come from the refill-aware estimator,
which was added to the script after the first run. That estimator is tuned on the same two top-ups.

## Iteration, evening of 2026-12-07

Constraint from the maintainer: no user input, and the display is the only interface. "Check
pot" was therefore removed. A rise without a contact-capacitance rise is now taken as a watering
(the plant-safe guess: it can only make the verdict late). It starts a cycle and never teaches.
On the real records nothing changes, because that case never occurred.

**A new score, hour by hour against the scale.** Every hour after teaching (and more than 12 h
after a watering) where the weighings fix the pot's state is counted. When both bracketing
weighings of a stretch are below the target, or both above it, the whole stretch is too; a
stretch that crosses the target is interpolated only across gaps of 36 h or less. Late = the
scale says water and the method says ok; early = the reverse.

| Method | Sensor 10 late / early (of ~704 h) | Sensor 11 late / early (of ~292 h) | Stress late / early |
|---|---|---|---|
| region.ts (production) | 306 / 0 | 0 / 26 | 152 / 0 (of 533) |
| Fixed line + timer | 191 / 0 | 0 / 31 | 193 / 0 |
| Refill-aware (current) | **13 / 12** | 0 / 31 | 15 / 12 |

**Variants tried (refill-aware, sensor 10 crossings for cycles 2 / 3 / 4, then hour score):**

| Variant | s10 cycles | s10 late / early | s11 |
|---|---|---|---|
| As built: derived soil capacitance, partial below 50 % | +1 / -11 / +24 | 13 / 12 | -28 h |
| Partial threshold 35 %, 45 %, 55 % or 65 % | identical | identical | identical |
| Refill rule always on (no threshold) | +2 / -11 / +24 | 14 / 12 | **-87 h** (67 h early) |
| Refill measured on Cm + Cd - air (salt-flat) | +1 / +34 / +133 | 155 / 0 | -28 h |
| Refill measured on the stored number | +1 / +37 / +133 | 158 / 0 | -28 h |
| Refill measured 6-12 h after the watering | +5 / -8 / +39 | 32 / 9 | -20 h |
| Refill measured 12-18 h after | +0 / -17 / +31 | 19 / 18 | -27 h |
| Refill measured 22-26 h after | +3 / -9 / +26 | 17 / 10 | -31 h |
| Learned dry-end slope x0.5 | identical | 13 / 12 | |
| Learned dry-end slope x2 | +1 / +4 / +62 | 54 / 0 | |
| No dryness carried over from before the watering | +1 / +27 / +100 | 115 / 0 | |

**What this establishes (measured on these records):**
- **The salt-flat reading cannot replace derived soil capacitance.** Measured on it, or on the
  stored number, the top-ups read as full waterings. Only derived soil capacitance sees them as
  partial, so the fertilizer risk cannot be engineered away by a channel swap (see below).
- **The capacitance refill agrees with the scale.** Refill as a share of the taught step, against
  the scale's gain as a share of the mean full gain (412 g):

  | Watering | Capacitance | Scale | Stored number |
  |---|---|---|---|
  | 10-10 | 1.08 | 1.12 | 1.22 |
  | 10-19 | 0.92 | 0.88 | 0.78 |
  | 10-30 | 0.39 | 0.47 | 0.54 |
  | 11-10 | 0.58 | 0.53 | 0.76 |
  | 11-15 | 0.87 | 0.82 | 0.84 |

  The RMS error is 0.055 for capacitance and about 0.12 for the stored number. This is
  independent of the crossing scores.
- **Most of the gain on the top-ups comes from the dryness carried over from before the watering.**
  The pot was 47 h and 76 h past the line when it was topped up. That term relies on a dry-end
  slope learned at teaching: halving the slope changes nothing, doubling it costs +15 h and +38 h.
  The per-watering slopes (0.014-0.035 pF/h) fall inside that safe range.
- **The 219.5 g cycle's +24 h comes from waiting 24 h for the refill measurement;** measuring
  earlier does not help. The pot crossed its target 1.5 h after that watering.

**Inferred from the direction of the 10-14 cup test, not tested:** salt raises derived soil
capacitance. So a fertilized full watering still reads as full, and a fertilized top-up may read
as full, which brings back the old lateness. Neither produces an early, overwatering verdict.
Dryness at the dry end would also be under-read, which is late-biased too.

**A cost of the assumed-watering rule** (synthetic rises of +1700 or +3000 units and +3 or +5 pF
with no contact-capacitance rise, written into sensor 10):

| When the rise happened | Effect |
|---|---|
| During the 11-12 cycle | crossings unchanged; hour score 44-80 h late (from 13) |
| During the 10-23 cycle | cycle 3 is +96 to +115 h late and cycle 4 never fires |

Because the rise is accepted as water, it is never spliced out, and the fixed line reads it as
water for good. Every error is late, never early. This is the next thing to fix: for example,
re-teach the line from the next two confirmed waterings after an unconfirmed rise.

## The watering window, late on 2026-12-07

The maintainer's assessment: the detection is solid and the window is not. Everything below is
offline, scored against the scale on the same records. The default verdict is now `WINDOW = "hybrid"`
in the script. Its final form and the full test are under "Making the window solid" below.

**1. The pot dries in proportion to the water it still holds (measured, scale only).** A drydown
toward a dry asymptote, `m(t) = m_dry + A_c·exp(−k t)`, was fitted to every weighing taken at least
12 h after a watering. It used one `m_dry` and one `k` per pot, and one amplitude per cycle:

| Pot | Weighings | Exponential fit | One linear rate |
|---|---|---|---|
| Sensor 10 (Alocasia) | 49 in 4 cycles | m_dry 4295 g, k 0.098/day (half-life 7.1 d), **16.5 g RMS** | 39.7 g/day, 32.3 g RMS |
| Sensor 11 (Begonia) | 14 in 2 cycles | m_dry 992 g, k ≥ 0.20/day (the grid's upper edge), **4.5 g RMS** | 32.2 g/day, 22.6 g RMS |

The fit explains the slowdown that was read earlier as a change in the pot or the season:
sensor 10 dried at 56, 39, 16 and 21 g/day in cycles 1-4 because each cycle started drier.
The timer in every window so far debits a fixed amount per hour. A pot left past the line
therefore ran up a deficit of 1.35-1.48 steps, where the scale shows 0.29-0.52 steps.

**2. No channel holds its absolute level against the scale across cycles.** Each channel was fitted
to the weight (with tip temperature), and the residuals were then averaged within each cycle. The
figures are grams of water:

| Channel | S10 cycle 1 | S10 cycle 2 | S10 cycle 3 | S10 cycle 4 | S11 cycle 1 | S11 cycle 2 |
|---|---|---|---|---|---|---|
| Stored number | −22 | −12 | −43 | **+169** | −52 | **+113** |
| Derived soil capacitance | −26 | 0 | −25 | **+137** | −73 | **+138** |
| Cm + Cd − air | −46 | +5 | −42 | **+201** | −60 | **+122** |

A fixed line will therefore drift by days after any event that shifts the level. Differences are
not affected by the shift: the refill agrees with the scale at 0.055 RMS (see above).

**3. The probe does not yet recover the drydown constant.** The same exponential was fitted to
daily medians within each cycle. Derived soil capacitance decays about 2× fast on both pots:
0.11-0.21/day on sensor 10 and 0.45-0.55/day on sensor 11. The stored number decays about 2× slow on
sensor 10 (0.054-0.059/day) but matches the scale on sensor 11 (0.18-0.25/day). The blade
sees the top of the pot dry faster than the pot as a whole.

**4. A level-free water balance.** After teaching, this window never reads the absolute level. Each
watering adds its measured refill (a difference) to the balance carried into it, capped at full.
Between waterings the balance follows the exponential drydown. The decay constant comes from the
taught interval and the line's height above the dry asymptote, `a`, in steps:
`(1 + a)·e^(−kT) = a`. The scale gives `a` of about 0.84 for sensor 10 (345 g above m_dry ÷ 412 g
per full step) and about 0.26 for sensor 11. With 0.84, the formula reproduces sensor 10's 0.095/day.

Each cell gives the hours late (+) or early (−) for each scored cycle, then late / early hours.
The knock rows are the synthetic rises with no contact-capacitance rise described above:

| Window | S10 real | S11 real | Knock 10-23 +1700/+3 pF | Knock 10-23 +3000/+5 pF | Knock 11-12 +1700/+3 pF | Knock 11-12 +3000/+5 pF |
|---|---|---|---|---|---|---|
| Refill-aware (previous default) | +1/−11/+24, 13 L / 12 E | −28, 0 / 31 | −8/+96/**never**, 224 / 8 | +61/+115/**never**, 304 / 0 | 44 / 12 | 80 / 12 |
| Balance, linear debit | −4/−11/+24, 12 / 88 | −113, 0 / 52 | +25/−11/+24, 37 / 84 | 72 / 76 | 24 / 88 | 24 / 88 |
| Balance, exponential, a = 1.0 | −6/−11/+24, 12 / 18 | **−85**, 0 / 50 | +24/−4/+24, 36 / 5 | 85 / 0 | 24 / 18 | 31 / 18 |
| Hybrid, a = 1.0, first version (superseded below) | +1/−11/+24, 13 / 12 | −28, 0 / 31 | +24/−4/+21, 33 / 5 | +56/+18/+24, 85 / 0 | 13 / 12 | 32 / 12 |

- **The balance is not a replacement.** On its own it fires 71-113 h early on sensor 11's one
  scored cycle at any `a` from 0.25 to 3. That record wants `a` of about 0.25 where sensor 10 wants
  about 0.84, so `a` is a property of the pot. One scored cycle, against a hindsight target, is
  not enough to learn it.
- **The hybrid.** Until an unconfirmed rise occurs, the hybrid is the refill-aware window. From an
  unconfirmed rise onward in that segment, the verdict comes from the balance, which runs from
  teaching as a shadow and carries its own state. That is exactly when the absolute level can no
  longer be trusted. On the real records it changes nothing. In every knock test it fires every
  cycle, where the refill-aware window never fired in cycle 4 after a 10-23 knock. Across `a` from
  0.5 to 1.5 every knock cycle still fires. At 0.5 the 10-23 knocks are 74 and 126 h late; at 1.5
  they are 24 and 73 h late, with up to 38 early hours.
- **Still assumed:** the knock signatures are synthetic. A real knock has not been recorded.
- **Not fixed:** sensor 11's −28 h, where the target is hindsight. Sensor 10's cycle 4 at +24 h: the
  pot was already at the target 1.5 h after that top-up, and the refill is measured at 24 h.

**Confirmation run (same evening, at the maintainer's request):**
- **The real records are unchanged.** The hybrid's states and values are identical to the
  refill-aware window, hour by hour, on sensor 10, sensor 11 and the four-disturbance stress record.
  None of them contains an unconfirmed rise, so the fallback never engages on real data.
- **Knock sweep.** Knocks of +900/+1.5 pF, +1700/+3 pF and +3000/+5 pF were injected into sensor
  10 every 61 h from 10-21 to 11-15: 33 cases. In late plus early hours against the scale, the
  hybrid was better in 21, the same in 10 and worse in 2. The 11-10 08:00 knock lands 7 h after the
  small 11-10 watering, so the knock is the watering-shaped rise there. In those 2 cases (+900 and
  +1700) the hybrid went from 41-45 late / 12 early to **1 late / 84 early**: early, which is the
  overwatering direction. That has not been traced yet. In the 10 unchanged cases the knock passed as a
  confirmed watering, which no window can catch. Two of those still never fire in cycle 4.
  The knock signature remains an assumption.
- **The drydown out of sample.** A curve fitted on sensor 10's cycles 1-2 only (m_dry 4345 g,
  k 0.110/day) predicted cycles 3 and 4 from each cycle's first weighing. The errors were
  **17.9 and 7.6 g RMS** (+35 and +4 g at the end). One linear rate from the same cycles gave
  82.3 and 62.0 g RMS (−171 and −111 g at the end).

### Making the window solid (night of 2026-12-07)

The maintainer asked for this to be "super solid". The 33-case sweep above was too small. The
script now carries the full test as `python MSV4/research/common/msv4_watering_model.py --sweep`. It covers
501 records: the real and stress records, knocks of five sizes (+600 to +5000 units, +1 to +8 pF)
every 13 h through both soil tests, and a watering-like rise (with contact capacitance) 2-16 h after
every real watering. Each is scored against the scale. That sweep found four defects. Each is
fixed, and each fix has a self-test that fails when the fix is removed (mutation-checked):

1. **A rise during a watering's first 24 h ended that watering before its refill was measured.**
   This was the cause of the two early cases above. A rise 7 h after the 11-10 top-up was booked as
   a new watering, the real watering's refill was never measured, and the rise's own refill came
   out negative and was floored to zero. A second pour does the same. Now any rise within 24 h of
   the last pour is merged into that watering (`pour merged`), and its refill is measured after the
   last pour.
2. **A watering with no balance before it was taken as already dry.** A knock in the very hour
   teaching finished fired 137 h early. It is now taken as leaving the pot full.
3. **The two pots disagree on which channel reads a refill.** On sensor 10, derived soil
   capacitance matches the scale (0.055 RMS) and the stored number over-reads top-ups. On sensor 11
   it is the other way round: the 11-05 and 11-14 waterings added similar weight but read 19.6
   against 28.9 pF of capacitance refill, while the stored-number steps were 10,760 and 10,628.
   With capacitance alone, the fallback fired 62-84 h early on sensor 11 knocks. The balance now
   credits the larger of the two refills. A disagreement can then only delay the verdict, in line
   with this record's rule that errors go late, never early.
4. **A step whose jump hour is hot was booked as a watering, even a fall.** This could not be
   reached in practice: a hot hour is already a pause, and the return splice measured an injected
   −1500 as −1500. The class is removed, and the docstring now says how hot hours are handled.

**Result (`--sweep`, hours against the scale):**

| | S10 refill-aware | S10 hybrid | S11 refill-aware | S11 hybrid |
|---|---|---|---|---|
| Worst early alert | −83 h | **−23 h** | −121 h | **−31 h** |
| 5th percentile | −11 | −11 | −64 | −28 |
| Median | +1 | +7 | −28 | −22 |
| 95th percentile | +115 | +104 | −2 | −3 |
| Worst late alert | +210 | +210 | +11 | +11 |
| Cycles alerted > 30 h early | 13 | **0** | 22 | **2** |
| Cycles never alerted | 151 | **51** | 45 | **27** |
| Late hours / early hours | 40,136 / 2966 | 32,782 / 2103 | 0 / 6136 | 0 / 4986 |

- **On the real and stress records the hybrid is identical, hour by hour, to the refill-aware
  window:** sensor 10 +1/−11/+24 h, sensor 11 −28 h.
- **The 4 knocks first reported above, now:**

  | Knock | Refill-aware | Hybrid, final |
  |---|---|---|
  | 10-23, +1700/+3 pF | −8/+96/never, 224 late h | +46/+43/+65, 141 late h, 0 early h |
  | 10-23, +3000/+5 pF | +61/+115/never, 304 late h | +86/+69/+77, 219 late h, 0 early h |
  | 11-12, +1700/+3 pF | 44 late h | 44 late h (unchanged) |
  | 11-12, +3000/+5 pF | 80 late h | 87 late h |

  Crediting the larger refill made these later than the capacitance-only figures in the table
  above, which it supersedes. That is the price of never being early.
- **Rejected on the same sweep:**
  - Never earlier than the taught interval after the last confirmed watering: 51,543 late hours,
    210 cycles never alerted.
  - A plain timer from the last rise: 59,605 late hours, 280 never alerted.
  - A fixed line on derived soil capacitance: on sensor 11, 63-74 h early on the real record,
    because its capacitance flattens toward its own floor at the dry end.
  - The balance alone, without the fallback structure: sensor 10's real cycle 4 goes to +55 h,
    and sensor 11's tail reaches −50 h.
- **What no window here can handle:** a disturbance with every watering signature, where the stored
  number, derived capacitance and contact capacitance all rise and stay up. It is taken as water
  and the fixed line keeps it. These cases are most of the remaining never-alerted cycles and the
  +210 h tail. Nothing in the signals separates them from a watering.
- **Still synthetic:** every knock and watering-like rise in the sweep. No real one has been
  recorded. The real-record verdicts rest on 4 scored cycles in 2 pots.

**Where the window sits, against where the maintainer watered (measured):** in sensor 10's cycles
2-4 the maintainer watered at 4520, 4424 and 4485 g. That was 2.9, 8.1 and 3.3 days after the window first
said overdue, and 120-216 g below the 4640 g it is scored against. The window's timing against
4640 g is now within a day in all three cycles. If the 4640 g point is itself too wet for the
plant, that is a choice of target, which this replay cannot make.

**Outdoor data for later (sensor 1, an MSV2;
[`MSV2/docs/MSV2_SENSOR1_VS_WEATHER_2026-12-07.md`](../../MSV2/docs/MSV2_SENSOR1_VS_WEATHER_2026-12-07.md)):**
- Every rain of about 3 mm or more since 10-21 caused a jump, and every jump came during rain.
- The jump size does not follow the amount of rain: peaks of 350-375 whether 3 mm or 70 mm.
- Temperature effect: -0.27 counts/°C.

This is a different readout, so none of its numbers transfer. Once the sealed MSV4s are outdoors,
the same weather-gauge comparison will test whether the capacitance refill can tell a light rain
from a soaking, which the MSV2 cannot.

### Review fixes (evening of 2026-12-07)

A read-only review of the model, the cloud and both displays found these. Each was reproduced
before it was changed; "measured" below means replayed on the real records.

**A watering during a receiver outage was subtracted (fixed).** With three hours of telemetry
hidden around each real watering, the old model spliced the rise away as handling and showed
WATER NOW or OVERDUE for the next day. Now an absence that nothing measured as air (only missing
hours or too-hot hours) is booked as a watering when the stored number rose more than a step, the
derived soil capacitance more than the taught floor, and the contact capacitance above the
highest of the hours before it. An absence measured as air is still spliced, because that is a
reseat. Measured:

| | Hidden waterings booked as waterings | Hours of WATER NOW in the 24 h after recovery | False across-gap waterings (3 h blanked away from waterings) |
|---|---|---|---|
| Sensor 10 | 5 of 5 | 0, 0, 1, 1, 0 | 0 of 104 |
| Sensor 11 | 4 of 4 | 0 in every case | 0 of 89 |

**Heat restarted calibration (fixed).** Board 5 (sensor 14) had four warm hours on 12-05, 16 h
after its 12-04 22:00 insertion. Any absence in the first 24 h started a new segment, so the
model recorded a second insertion. An absence of only hot or missing hours no longer starts a
segment. Sensor 14 now has one insertion (12-04 22:00), with the 12-05 hours spliced (+235).

**A knock merged into a teaching watering taught (fixed).** A rise without the contact
capacitance, inside a watering's 24 h settling window, was merged as a second pour and the
watering still taught. The merged watering is now marked unconfirmed: it does not teach, and
after teaching the window treats it as doubted. Self-test: a +1700 rise 10 h after the first
teaching watering, with Cm flat, leaves teaching to the next two confirmed waterings.

**A boot without an air value (partly fixed).** Without the boot's Cd in air, the soil
capacitance and refill channel are missing. Two changes:
- The contact capacitance alone now confirms a watering when there is no soil capacitance.
- A watering without the refill channel goes to the balance, which measures the refill on the
  stored number as a difference.

Measured, with the channel withheld:

| | Sensor 10 cycles 2 / 3 / 4 | Sensor 11 cycle 2 |
|---|---|---|
| Intact | +1 / −11 / +24 h | −28 h |
| Withheld after teaching, before | +1 / +70 / +133 h (review) | |
| Withheld after teaching, now | +1 / +19 / +55 h | −23 h |
| Withheld from the start, before | never taught | never taught |
| Withheld from the start, now | +5 / +19 / +55 h | −23 h |

The intact records are unchanged. 501-case sweep, before → after these fixes:
- Sensor 10 hybrid: never alerted 51 → 37; late hours 32,782 → 31,429; early hours 2,103 → 2,105;
  worst early −23 h both times.
- Sensor 11 hybrid: never alerted 27 → 22; early hours 4,986 both times.

**What the scores can and cannot say (measured, `trust_report()`).** Sensor 10, refill-aware
window, first alert against the bracket of weighings around the scale's crossing:

| Target | Cycle 2 | Cycle 3 | Cycle 4 | Hours the scale labels dry / above |
|---|---|---|---|---|
| 4640 g (mean before the two teaching waterings, scale-led overwatering) | inside (18 h bracket) | inside (34 h) | 8 h after (17 h) | 448 / 258 |
| 4580 g | 39 h before | 71 h before (153 h bracket) | inside (21 h) | 170 / 383 |
| 4520 g (a recovery watering) | 55 h before | 71 h before | 57 h before | 1 / 443 |

The target moves the verdict more than any tuning here did. The scale shows when the pot reached a
weight; whether that weight is the right time to water is a separate question the scale cannot
answer. Neither row is a healthy target. The maintainer stated on 12-07 that following the scale
overwatered this plant, and the later waterings were reduced to let it recover. Sensor 11 has 0 hours the scale can label dry, and its only crossing bracket is 124 h
wide (11-09 12:00 to 11-14 17:00). Its alert falls inside it, so the reported −28 h has no
knowable sign. Paused hours after teaching on the real records: 0 of 756 (sensor 10) and 0 of 552
(sensor 11).

**The pothos half-pull (real, sensor 14).** The maintainer pulled the blade about half-way out,
with no water, between the 17:16:55 reading and the 17:21 message.

| Reading | Stored number | Rsoil | Cm | Cd | Soil-coupled |
|---|---|---|---|---|---|
| 17:16:55 | 13,340 | 20.4 kohm | 27.9 pF | 30.56 pF | 34.5 pF |
| 17:26:58 | 11,392 | 31.9 kohm | 21.2 pF | 28.39 pF | 25.6 pF |
| 17:36:55 | 11,331 | 32.4 kohm | 20.0 pF | 28.16 pF | 24.2 pF |

Every channel fell together and in the ratio drying gives. Same clock hour, one day apart: the stored
number fell 709 and the derived soil capacitance 1.18 pF over the day before the pull; the pull took
1,876 and 2.9 pF (hourly means 16:00 -> 17:00: 13,238 -> 11,362, 8.21 -> 5.31 pF). That is about
2.5 days of this pot's drying on both channels at once, in one 10-minute reading. Direction and channel
ratio cannot tell less blade in the soil from drier soil; only the speed can.

After the step the number kept falling faster than drying: -125 in the next hour and -73 in the one after
(hourly means 17:00 -> 18:00 -> 19:00), against about -30/h for the day before. The soil is still
settling around the moved blade. The step test splices the jump; this tail is read as drying.

**The model missed it at first: a fix (2026-12-07 evening).** The 13:00 hour before the pull was paused for heat.
The model handled a heat-paused hour like an absence: it spliced the return after three in-soil hours
and shut the step test for four more. Its three settle hours were 14:00, 16:00 and 17:00, so the splice
took -1,014 of the pull into its offset and the step test never looked at it. The rest read as
drying. But a heat-paused hour is measured with the probe IN the soil: nothing was absent. Heat-only
pauses are no longer splices. The step test reaches back across them for its four before-hours (at most
12 h, never across a splice or a shift) and corrects the drying trend over the real distance between the
window centres. Now:

| | Before the fix | After |
|---|---|---|
| Event at 13:00-14:00 | return (spliced), -1,014 | none |
| Event at 17:00 | none | shift, dy -1,759, soil C -3.02 pF |
| Level 16:00 / 17:00 / 19:00 | 12,964 / 13,978 / 12,016 | 13,198 / 13,198 / 12,996 |

The fix changes nothing on the real records: the sensor 10 and 11 replay output is byte-for-byte
identical, and the sweep is unchanged (hybrid never alerted 37 and 22, late hours 31,429 and 0).
Two self-tests pin it: a -1,800 fall 4 h after a hot hour must be one shift within 150 of -1,800, and
a watering 4 h after a hot hour must still be booked. With the fix taken out, the first fails as the
real record did (the splice took -900 of the -1,800).
This was not specific to a pull: before the fix, a watering in the four to six hours after any
heat-paused hour was never seen as a step.

## One rule for every watering (late on 2026-12-07)

The maintainer's question: why should a top-up change the estimate at all? The model should treat
every watering the same way. Script: `MSV4/research/watering/msv4_watering_balance_compare.py`, which
patches `msv4_watering_model.py` in-process and does not change it.

**The probe measures how much a watering adds correctly, top-ups included (measured).** Refill =
the level 12-24 h after the watering minus the level before it, as a share of the taught step.
For sensor 10 the weighed share is grams retained / 412 g, the mean of the two teaching waterings.

| Sensor 10 watering | Weighed share | Soil capacitance | Stored number |
|---|---|---|---|
| 10-10, 461 g | 1.12 | 1.08 | 1.22 |
| 10-19, 363 g retained | 0.88 | 0.92 | 0.78 |
| 10-30, 192 g | 0.47 | 0.39 | 0.54 |
| 11-10, 219.5 g | 0.53 | 0.58 | 0.76 |
| 11-15, 337 g | 0.82 | 0.87 | 0.84 |

The soil capacitance refill is within 0.08 of the weighed share for all five waterings. The
stored number is within 0.10 except at 11-10, where it reads 0.23 high. What goes wrong after a
top-up is the absolute LEVEL, not the size of the rise. Before the 11-10 top-up the pot weighed
4424 g, 0.52 of a step below the 4640 g line. The stored number put it only 0.21 below and the
capacitance 0.24 below: the excess left by the 10-30 top-up was still in the reading. Every
level-reading rule inherits that.

**So the rule that needs no top-up case is a water balance:** the water left at the last watering
plus the refill this watering measured, dried down from there. The absolute level is never read
after teaching. This is the model's existing `WINDOW = "balance"`; only the refill channel differs.

| Window | Sensor 10 cycles 2 / 3 / 4 (h vs scale) | Sensor 11 cycle 2 |
|---|---|---|
| Live `region.ts` | +74 / +105 / +139 | −24 |
| Hybrid (current default, top-up branch at half range) | +1 / −11 / +24 | −28 |
| Balance, capacitance refill, exponential a = 1 | +5 / −12 / +19 | −70 |
| Balance, larger of the two refills (current balance setting) | +5 / −12 / +55 | −23 |
| Balance, mean of the two refills | +5 / −12 / +22 | −45 |

Sensor 10's cycle 4 cannot score below about +10 h: the pot crossed 4640 g 1.5 h after the
11-10 top-up, and no alert is given in the first 12 h after a watering.

Sweep, 271 disturbed copies of the records (knocks every 26 h, watering-like rises):

| | Sensor 10: never alerted / late h / early h / worst early | Sensor 11: never / early h / median / worst early |
|---|---|---|
| Hybrid | 24 / 16,874 / 1,143 / −23 h | 14 / 2,720 / −22 / −29 h |
| Balance, capacitance refill | 6 / 8,372 / 1,486 / −23 h | 0 / 2,329 / −69 / −89 h |
| Balance, larger refill | 20 / 19,829 / 144 / −23 h | 14 / 2,232 / −21 / −50 h |
| Balance, mean refill | 11 / 12,473 / 170 / −23 h | 4 / 2,271 / −44 / −69 h |

**Not settled (measured):**
- Sensor 11 credits less on capacitance. Its 11-05 watering (279 g) read 0.67, against 0.99 for the
  11-14 one (337 g): a ratio of 0.68 where the grams give 0.83 (stored number 0.89). Its teaching
  waterings were not weighed, so the absolute error is unknown. Its −70 h alert (11-11) lies inside
  the 11-09 12:00 to 11-14 17:00 bracket, so the scale cannot call it wrong.
- The drydown curve shape `a` changes the answers as much as the refill channel does. From the scale
  it is about 0.84 for sensor 10 and 0.26 for sensor 11, and no probe signal has been found that gives it.
- Two top-ups in one pot. A weighed top-up on any other pot tests the one measurement this rule
  rests on: whether the refill matches the grams. Where the water is poured does not need recording.

### Working in both pots: weight each refill by how well it measured teaching (late 2026-12-07)

The two pots disagree about which reading gets a watering's size right. On sensor 10 the
capacitance does: the stored number reads the 11-10 top-up 0.23 high. On sensor 11 the stored
number does: the capacitance credits the 279 g 11-05 watering 0.67, against 0.99 for 337 g on
11-14.

Each pot shows which one to trust in its own two teaching waterings. Both of those are full by
definition, so the reading that measured them most alike is the consistent one:

| | Capacitance teaching refills (spread) | Stored number (spread) | Capacitance weight, 1/spread² |
|---|---|---|---|
| Sensor 10 | 1.08, 0.92 (0.15) | 1.22, 0.78 (0.44) | 0.89 |
| Sensor 11 | 1.15, 0.85 (0.31) | 1.05, 0.95 (0.09) | 0.09 (held to 0.10) |

The weight comes from the probe alone, at teaching; no scale and no input. It is held to 0.1-0.9
(`WEIGHT_RANGE`), because two teaching refills are a thin basis. That limit changes no score.

**Now the default:** `WINDOW = "balance"`, `REFILL_COMBINE = "teach-weighted"`, `LINE_ABOVE_DRY = 1`.
Self-tests pass.

| Hours vs the scale | Sensor 10 cycles 2 / 3 / 4 | Sensor 11 cycle 2 |
|---|---|---|
| Live `region.ts` | +74 / +105 / +139 | −24 |
| Hybrid (previous default) | +1 / −11 / +24 | −28 |
| **Balance, teach-weighted (new default)** | **+5 / −12 / +20** | **−27** |

Sweep, 271 records:

| | Sensor 10: never alerted / late h / early h / worst early | Sensor 11: never / early h / median / worst early |
|---|---|---|
| Hybrid | 24 / 16,874 / 1,143 / −23 h | 14 / 2,720 / −22 / −29 h |
| Balance, teach-weighted | 7 / 9,112 / 1,426 / −23 h | 10 / 2,241 / −26 / −85 h |

The −85 h is one record of 113: a watering-like rise injected 2 h after sensor 11's second teaching
watering. It merges into that watering and skews the teaching pair (spreads 0.03 / 0.27), so the
weight goes to capacitance. This is the class already listed as unseparable: a disturbance with
every watering signature, here landing inside teaching. Every other sensor 11 record is −10 to −27 h.
A 0.25-0.75 limit only moves it to −79 h and costs the real record 7 h.

**Still open:**
- The rule fits 2 of 2 pots. It was found by looking at them, so it is a hypothesis until a third
  pot is taught and weighed (the pothos).
- The drydown shape: `a = 1` for both pots, where the scale says about 0.84 and 0.26. Sensor 11's
  cycle 2 hardly moves with `a` (−26 h at 1.0 and at 2.0).
- Sensor 11's crossing is not pinned: its weighings are 124 h apart. The drydown curve fitted to
  them puts the crossing at 11-13 23:00 instead of the interpolated 11-14 06:17; on that curve the
  new default is about 20 h early.

## Ported to the cloud (night of 2026-12-07, built, not deployed)

The default above now runs in the service, for MSV4 (moisture scale 4) probes only. Every other
probe keeps `region.ts`.

- **`cloud/supabase/functions/receiver-snapshot/water-balance.ts`:** a step-for-step port of
  `run()` in balance mode, with the teach-weighted refill and exponential `a = 1`.
- **Parity:** `water-balance.test.ts` replays 12 records exported by
  `msv4_watering_model.py --export-parity`: sensors 10, 11 and 14, the stress record, and 8 sweep
  copies with knocks and watering-like rises. State and balance match in every hour.
  - Mutation checks caught: `a` 1.0 -> 1.1 (11 of 16 fail), a fixed 0.5 weight (10 fail),
    air value +0.05 pF (3 fail), step floor 500 -> 1500 (1 fail).
  - Step floor 500 -> 520 changes no record: the noise term sets the threshold there.
- **Inputs (migration 046):** hourly medians of the open share, stored number, Cd, Cm, Rsoil and
  tip temperature, decoded from `msv2_sensor_history` as `parse()` does. `cloud_hour_rows()` in the
  script is the same aggregation from the raw cache, and the replay scores identically on it
  (sensor 10 +5 / −12 / +20 h, sensor 11 −27 h).
- **Air value:** taken from the air hours before the first insertion (`auto_air_cd()` /
  `autoAirCd()`), or from `msv4_sensor_air_reference` when stored there by hand. Found
  automatically: 12.97 pF (sensor 10; 13.72 entered by hand), 13.54 (sensor 11; 13.74) and
  23.78 (sensor 14; 23.97). Scores are identical with either value.
- **Display:** no receiver firmware change is needed. The service puts `dryBound`/`wetBound`
  around the latest reading, so the receiver's percent equals the balance's:
  - 0 % = water now (balance 0.075)
  - −21 % = overdue (−0.12)
  - between pulls the percent moves with the live reading
- **Soft failsafe:** `soonerThanUsual` is set when the verdict is water now or overdue within a
  third of the usual interval since the last watering. The advice is unchanged.
  - Dashboard v24: "Water now · only N days since watering".
  - Receiver build `water-balance-v1`: "Only Nd since water", with a steady colour and no blink
    or buzzer. It compiles; not flashed.
- **Measured, why it is not a block:** holding WATER NOW for 25 % of the usual interval moves
  sensor 10's top-up cycles from −12 / +20 h to +14 / +49 h, and 50 % to +64 / +99 h.
- **Limit:** the record is replayed from insertion, up to 400 days back. A probe left in one pot
  for longer than that re-learns.

## Levelling off: does the probe's own drydown flatten before the pot is dry? (2026-12-08)

The maintainer's proposal: the reading levels off as the soil around the blade dries (an exponential
approach), so the slowdown itself, not the absolute level, could say "dry at blade depth", the
same test as the guides' "dry 2-3 cm down". Tested with `MSV4/research/watering/msv4_drydown_slowdown.py`
on the same records. The rate is the fall per day between two 24 h medians 48 h apart, and each
cycle's reference is its first settled rate (12-84 h after the watering). The figures give the day
and the interpolated pot weight when the ratio first held at or below a level for 12 h, causally.
Insertion depth was not recorded for either pot, so "dry at 3 cm" cannot be checked directly.

| Pot | Cycle | Derived soil C ≤ 0.5 | ≤ 0.3 | ≤ 0.2 | Watered again at (last weighing) |
|---|---|---|---|---|---|
| Sensor 11 (Begonia) | 10-27 | day 5.2, 1150 g | day 6.0, 1132 g | day 6.6, 1118 g | 1091 g, day 9.1 |
| Sensor 11 | 11-05 | day 4.7, 1138 g | day 5.2, 1127 g | day 6.4, 1105 g | 1050 g, day 9.1 |
| Sensor 10 (Alocasia) | 10-10 | not reached | — | — | 4605 g, day 8.2 |
| Sensor 10 | 10-19 | day 9.6, 4568 g | not reached | — | 4520 g, day 11.6 |
| Sensor 10 | 10-30 (top-up) | day 5.5, 4546 g | day 8.4, 4474 g | day 9.5, 4446 g | 4424 g, day 10.4 |
| Sensor 10 | 11-10 (top-up) | day 5.5, 4492 g | not reached | — | 4485 g, day 5.9 |
| Sensor 10 | 11-15 | not reached | — | — | 4642 g, day 4.5 |

- **Measured, Begonia:** soil capacitance flattens, and at the same pot weight both times
  (≤ 0.3 at 1132 / 1127 g, ≤ 0.2 at 1118 / 1105 g). It flattens about 2.5-3 days and 40-60 g
  before the maintainer watered.
- **Measured, Alocasia:** in 4 of 5 cycles it does not flatten to 0.3 before the next watering.
  The big pot's half-life is about 7 days and the intervals were 4.5-11.6 days.
- **Measured:** the stored number never reaches 0.3 in either pot. Only the soil capacitance levels off.
- **Day to day the ratio is noisy** (±0.3 in single daily differences), so the 48 h smoothing and the
  12 h hold are needed. Together they add about a day of lag, which errs toward late.
- **Inference:** a slowdown threshold is the same signal as "dry at the blade". In a small pot
  that dries faster than the owner waters, it fires before the owner's own watering point, i.e.
  on the wetter side of the owner's routine. In a big pot it fires late or not at all within that routine.
  Two pots, five and two cycles: not enough to set a threshold.

## Slope rule replay (2026-12-08)

The maintainer prefers the slope approach to absolute levels or learned habits: it repeats, and
insertion depth (PCB markings) is the user's calibration. `MSV4/research/watering/msv4_slope_rule_replay.py`
runs it as a WATER NOW rule. It uses the model's own spliced soil capacitance, and every rise the
model takes as a watering restarts the clock. The reference rate is taken 84 h after the watering,
and the alert fires when rate / reference ≤ level holds for 12 h. No teaching, no level, no interval.
It is compared with the live balance model on the real records and on the model's disturbance sweep,
plus pulls (3/12/30 h with a reseat offset) and reinsertions at another depth (soil capacitance
×0.7 or ×1.4 after 3 h out). Each disturbed case is scored against the same method's undisturbed alert.

**Real records, first alert (day after watering, pot weight):**

| | S10 10-10 | 10-19 | 10-30 | 11-10 | 11-15 | S11 10-27 | 11-05 |
|---|---|---|---|---|---|---|---|
| Balance (live) | none | d7.4, 4633 g | d1.0, 4663 g | d0.9, 4594 g | d4.2 | d8.1, 1088 g | d7.5, 1083 g |
| Slope ≤ 0.3 | none | none | d8.4, 4473 g | none | none | d6.0, 1131 g | d5.3, 1127 g |
| Slope ≤ 0.2 | none | none | d9.5, 4446 g | none | none | d6.6, 1117 g | d6.4, 1104 g |

The live balance said water one day after both Alocasia top-ups, because it learned the
maintainer's habit (since stated to be overwatering). The slope rule stayed quiet there.

**Disturbances, slope ≤ 0.3** (cycles affected / moved > 12 h earlier, worst / alert lost):

| | S10 slope | S10 balance | S11 slope | S11 balance |
|---|---|---|---|---|
| Knocks | 277 / 1, −28 h / 67 | 1100 / 4, −90 h / 174 | 390 / 0, −7 h / 68 | 390 / 0, −7 h / 46 |
| Watering-like rises | 16 / 0 / 0 | 64 / 1, −35 h / 24 | 24 / 0 / 0 | 25 / 1, −58 h / 6 |
| Pulls | 61 / 2, −67 h / 3 | 228 / 4, −91 h / 3 | 80 / 1, −120 h / 3 | 81 / 3, −173 h / 1 |
| Reinsert at another depth | 44 / 4, −68 h / 0 | 152 / 17, −79 h / 19 | 52 / 0, −2 h / 0 | 52 / 5, −27 h / 0 |

- Sensor 10's slope rule alerts in only one real cycle, so it was exposed to fewer disturbed
  cycles than the balance. Its counts are not directly comparable to the balance's.
- **The ≤ 0.2 level** trades fewer early pulls (S10 1, worst −27 h) for more lost alerts (knocks 86 / 83).
- **The worst early case on both pots is a 30 h pull spanning a watering**: the return is spliced and the watering
  inside it disappears (S11 −120 h; the balance does the same, −173 h).
- **A mid-cycle reinsertion at another depth moves the alert.** At ×0.7, S10's alert came 26-68 h
  earlier: the rate drops with the gain, so the ratio does too. A depth change should be made at a
  watering, where the reference is retaken. The ratio itself does not depend on gain, so depth can
  only calibrate the rule through which layer of soil the blade averages. That is the maintainer's
  premise, and it is not measured yet.
- **Maintainer's decisions on both points (2026-12-08):**
  - A depth change moving the alert is expected and cannot be prevented. Pulling out moves it one
    way and pushing in moves it the other.
  - Ignoring signal size is intended. The size of the signal is the unreliable part of the whole
    system. The rule must stay signal-size agnostic, and depth calibrates it only through which
    soil the blade sees.
- **Tried and rejected:** restarting only on confirmed waterings (`--confirmed-only`). S10 knocks gave 55
  cycles > 12 h early (worst −195 h), because a skipped rise leaves the previous alert running.
- **"Alert lost"** is mostly an unconfirmed rise restarting the clock late in a cycle. That is the plant-safe
  direction, but the plant gets no alert in that cycle.

## Slope rule live (2026-12-08): deployed 17:53 Pacific (receiver-snapshot v42)

The maintainer chose the slope rule as the DisplayCenter's MSV4 model before running the depth test:
"I think this system will be much more useful". Decisions the same day:

- **Bar:** shows the slowdown as a percent.
- **Threshold:** "15-20 %", so 0.2. At 0.15 the rule fired once in seven weighed cycles.
- **Backstop:** WATER NOW at 14 days.
- **Overdue:** 48 h after WATER NOW.

**What was built:**

- **Reference:** `MSV4/research/common/msv4_slope_rule.py` (`slope_hourly`).
- **Cloud port:** `cloud/supabase/functions/receiver-snapshot/slope.ts`, served by `index.ts` for scale-4 sensors.
  It runs on `runBalance`'s record (context, waterings, splices, spliced soil capacitance). Every
  other probe keeps `region.ts`.
- **Parity:** `slope.test.ts` replays 12 fixtures hour by hour (`slope-*.json`, exported from the
  water-balance fixtures' rows). 20 tests pass, and all 8 receiver-snapshot test files pass.
- **Mutation checks:**
  - A display window off by one hour: 11 tests fail.
  - A 12 h hold shortened by one hour: 10 tests fail.
  - Every rate scaled by 1/1.00005: 0 fail. That is correct, because the ratio does not depend on scale.

**What the displays get:**

| Situation | Card |
|---|---|
| No detected watering since insertion | LEARNING |
| Out of the soil, returning (paused), or no air reference | UNCERTAIN |
| First 84 h after a watering | 100 % |
| Drying | 24 h median ratio mapped 1 → 100 %, 0.2 → 0 %; never rises within a cycle |
| Fired | WATER NOW (encoded −10 %), OVERDUE 48 h later (encoded −30 %) |

- No firmware change is needed. The bounds are placed around the latest reading, with the widest
  span the 16-bit range allows, so a reading that moves between 10-minute pulls barely moves the bar.
  The rows carry `soonerThanUsual: false` and `usualIntervalDays: null`.
- The no-air guard is status-level only (`slopeStatus`). Without an air Cd there is no soil
  capacitance, and the card would sit at 100 % until the backstop.
- The earliest possible WATER NOW is 96 h after a watering (84 h reference + 12 h hold).

**Replayed on the real records, Begonia:**

| Watering | Bar | WATER NOW |
|---|---|---|
| 10-18 | 100 % to 10-21, 75 / 43 / 6 % | 10-25 |
| 10-27 | 73 / 33 / 2 % | 11-03 02:00 (day 6.6) |
| 11-05 | 69 / 13 / 2 % | 11-12 00:00 (day 6.4) |

Overdue came 48 h after each WATER NOW.

**Replayed on the real records, Alocasia:** WATER NOW only on 11-09 03:00 (day 9.5 of the 10-30 cycle).

**Live check, 12-08** (`water_balance_live_check.mjs` prints the slope row as "SLOPE RULE, served"):

| Sensor | Card | Why |
|---|---|---|
| 10 | UNCERTAIN | out of the soil |
| 11 | UNCERTAIN | no air reference |
| 14 | LEARNING | no watering since insertion |

**Deployed 2026-12-08 17:53 Pacific** as `receiver-snapshot` v42 (all 8 test files passing at deploy).
The stored latest snapshots read right after: sensors 1, 4 and 7 kept their region ranges; sensor 14
not ready (LEARNING); sensors 10 and 11 are no longer reporting. A receiver in local-only WiFi mode
never pulls these bounds: an on-receiver port is needed for that mode.

## Slope threshold: literature and scale (2026-12-08)

The maintainer asked for empirical grounds for the 0.2 level rather than a guess. The water-stress
literature already measures stress as a rate ratio, so it compares directly once the probe's ratio
is related to the pot's water use. The scale measures that water use.

**Literature (all rate ratios: actual loss / unstressed loss):**

- **FAO-56, chapter 8** (https://www.fao.org/4/x0490e/x0490e0e.htm):
  - Transpiration reduction factor Ks = 1 until depletion passes RAW = p x TAW.
  - Ks then falls linearly to 0 at total depletion.
  - "A value of 0.50 for p is commonly used for many crops." The range is 0.30 (shallow roots,
    high ETc) to 0.70. The ETc adjustment is p + 0.04 (5 - ETc), limited to 0.1-0.8. A low-demand
    indoor pot sits toward the high end.
  - Irrigation scheduled by p waters BEFORE Ks drops: scale ratio ~1.
- **Sinclair and co-workers, pot dry-downs:**
  - Normalized transpiration (NTR) stays at 1 until the fraction of transpirable soil water (FTSW)
    falls to a breakpoint, then declines linearly to 0.
  - Field pea: breakpoint ~0.4 (Lecoeur & Sinclair).
  - Woody species: 0.23-0.32 (Sinclair, Holbrook & Zwieniecki 2005).
  - Transpirable water ends where daily transpiration falls below 10 % of control.
  - These numbers come from search abstracts. The Harvard page refused the fetch (403); the primary
    texts were not read.
- **Oregon State nursery scheduling** (https://horticulture.oregonstate.edu/nursery/nursery/scheduling):
  plant health is best when ET depletes "about 20% to 35%" of the storable water before irrigating.
- **Drydown physics** (McColl et al. 2017, GRL, doi:10.1002/2017GL072819): surface soil moisture
  decays exponentially toward a floor. This is why a slope ratio, and not a level, marks the end of a
  drydown.

**Measured: the probe's ratio against the scale's** (`MSV4/research/watering/msv4_slope_vs_scale.py`):

- Method: at the hour the probe's soil-capacitance ratio first holds at or below each level for 12 h,
  compute the scale's loss rate over the same windows. The rate is (grams at t-60 h - grams at t-12 h)
  / 2, divided by the same rate at the 84 h reference.
- What the scale ratio is: the pot's actual water use over its early water use. That is the
  literature's Ks / NTR, with evaporation from the soil surface included.

| Probe ratio | Begonia 10-27 | Begonia 11-05 | Alocasia 10-30 |
|---|---|---|---|
| 0.7 | 0.97 (day 4.6) | 0.93 (day 4.4) | 0.86 (day 5.1) |
| 0.5 | 0.85 (day 5.2) | 0.85 (day 4.7) | 0.95 (day 5.5) |
| 0.3 | 0.70 (day 6.0) | 0.70 (day 5.2) | 0.91 (day 8.4) |
| 0.2 | **0.53** (day 6.6, 1118 g) | **0.41** (day 6.4, 1105 g) | 0.91 (day 9.5) |

- **The probe's slope falls far faster than the pot's water use.** The probe reads the top layer at
  its insertion depth.
- **In the small Begonia pot**, probe 0.2 came where the plant's water use had dropped to 0.41-0.53
  of its early rate:
  - In FAO-56 terms, that is past the onset of stress (Ks about 0.5), well short of wilting.
  - In NTR/FTSW terms, it is about halfway down the linear decline, an FTSW of about half the
    breakpoint.
  - This is the "slight underwatering" point the maintainer asked for. An FAO-style "no stress"
    schedule would instead fire at probe ~0.5-0.7 (scale 0.85-0.97).
- **In the large, overwatered Alocasia pot**, the scale ratio never fell below 0.86 at any probe
  level. The top layer dried while the root ball stayed unstressed. Here the probe answers the
  care guides' "dry at 2-3 cm" question, not the plant-stress one. That matches the PCB depth
  marks as the user's calibration.
- **Where 0.2 stands:** 0.2 lands at moderate plant stress (Ks ~0.4-0.5) in a small, well-rooted pot,
  and at "top layer dry" in a large wet one. Only two Begonia cycles carry a scale ratio (11-14 has no
  weighings at the reference).
- **Next measurement:** the depth test's weighed pothos pot can give the same comparison at the
  shallow and deep marks.

## Probe gain per gram through a drydown (2026-12-09)

The maintainer asked why the probe's slope ratio does not match the pot's water loss (probe 0.2 at a scale
ratio of 0.41-0.53, above), and whether capacitance can be trusted as a moisture reading. Their expectation:
with the blade in only the top ~2 cm, the reading should STOP once that layer is dry, not slow down.
`MSV4/research/watering/msv4_probe_gain_vs_scale.py` splits the probe rate as
probe rate (pF/day) = pot loss (g/day) x gain (pF of soil capacitance per gram lost), so
probe ratio = scale ratio x gain ratio. Same windows as `msv4_slope_vs_scale.py`; windows with no
weighing inside them are flagged and left out of every figure below. Insertion depth was not recorded
for either pot, so "2 cm" is not what these records measured.
Figure: `data/sensor_logs/latest/probe_gain_vs_scale.png` (`--plot`).

**Measured, Begonia (sensor 11), both cycles:**

| | 10-27 | 11-05 |
|---|---|---|
| Gain at day 3-3.5 | (no window) 0.094 at day 4 | 0.155 / 0.124 |
| Gain from day 5 to the next watering | 0.0475 pF/g, spread 10 % | 0.0445 pF/g, spread 6 % |
| Pot loss over the same span | 50 -> 20 g/day | 39 -> 26 g/day (weighed part) |
| Probe vs scale ratio, reference day 3.5 | n/a | 0.19 vs 0.51 (to day 6.0) |
| Probe vs scale ratio, reference day 5.5 | 0.47 vs 0.46 (to day 9.0) | 0.83 vs 0.79 (to day 6.0) |

- The gain falls about 3x between day 3 and day 5, then holds flat for the rest of the cycle while the pot loses another
  ~90 g. Both cycles settle at the same gain (0.045-0.048 pF/g).
- It does not go to zero. With a reference taken after the knee, the probe's slowdown equals the plant's
  slowdown (0.47 vs 0.46). The whole gap the 84 h reference showed (0.19 vs 0.51) is the knee: the reference sits
  in the fast phase, at 2.6-3.3x the settled gain.
- Tip temperature over the knee moved 20.0 -> 21.6 C. At ~2 %/C that is a few percent, not a factor of 3.

**Measured, Alocasia (sensor 10):** the gain never settles. It falls from 0.043-0.046 at day 3.5 to 0.019-0.026 by
the end (spread 17-30 % from day 5), and the pot's own loss barely slows (scale ratio 0.82-1.02 with a day-5.5
reference, probe 0.53-0.60). In the large pot the blade's layer keeps drying faster than the pot as a whole.

**Inferred, not measured (no depth-resolved data):**

- **The knee** looks like the top layer's own fast phase ending. That phase is surface evaporation from wet
  soil plus drainage of the poured water downward through the blade's layer. The drainage moves water past the
  blade without it leaving the pot, so the scale does not see it, which raises the gain. That is the part of the
  maintainer's picture that does show up.
- **Why it slows instead of stopping:** a layer stops changing only if it is cut off hydraulically. In a peat
  mix the top layer stays capillary-connected to the root zone, and the roots run through it. Each gram the plant
  pulls lowers the water potential everywhere, so the blade's layer keeps giving up water in proportion: the flat
  0.045 pF/g. Loose, open soil only stops at air-dry, and a watered houseplant is never left that long. The drying
  front also crosses the blade's length gradually, and the field averages along it.
- **The sensor's own curve:** under a dielectric mixing law (CRIM), d(permittivity)/d(water) scales with
  sqrt(permittivity). Uniform drying alone therefore lowers the gain by roughly x0.5-0.6 from wet to dry potting mix.
- **What would separate these:** the planned depth test (`MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md`) with a
  recorded insertion depth and the skewer dry-front reading.

**What this says about trusting capacitance (measured on these two pots):**

- **As a rate in a small pot, after the knee:** yes. The gain is constant to 6-10 %, so the probe's slowdown is the
  pot's slowdown.
- **Across the knee:** no. One gram reads as about 3x as many pF before day ~5 as after.
- **In the big pot, as the whole pot's water:** no. The gain drifts 2x within a cycle; the probe reports its own layer.
- **As an absolute level across cycles:** no, as found earlier (offsets of +113-201 g between cycles).
- The stored number per gram is noisier: 21-43 in Begonia 10-27, rising late, against capacitance's 0.040-0.051.

## Rate and level together (2026-12-14, offline test, not built)

The maintainer: "the drying can stop for other reasons like environmental changes, it's going to have to be a
combination of both the rate and the actual values." Tested with `MSV4/research/watering/msv4_rate_level_stall_test.py` on the nine
recorded cycles, and on the same cycles with drying slowed to 10 % or 30 % for 3 days from 60, 84 or 108 h after
the watering. The slow spell is simulated by stretching real readings in time. No backstop.

"Level" is the 24 h median soil capacitance as a share of the wettest level (12-24 h after a watering) this pot has
shown so far. It is a share, so it stays free of the signal's size.

| Rule | Begonia, real alerts | Alocasia, real alerts | Simulated spells with an alert above 40 % of the wettest level |
|---|---|---|---|
| Rate <= 0.2 (live) | 157, 158, 153 h, level 25, 22, 21 % | 228 h, level 36 % | 2 of 24 and 20 of 30 |
| Rate and level <= 40 % | the same | the same | 0 (by construction) |
| Rate and level <= 35 % | the same | never | 0 (by construction) |
| Rate and <= 40 % of this CYCLE's level | the same | never (it followed a top-up) | 0 |

- **The weakness is real (simulated):** in the Alocasia the live rule could alert on day 5 with the soil at about 80 %.
- **40 % changes none of the four real alerts,** but 36 % leaves little margin and four alerts in two pots are few.
- **Not tested:** real weather spells; fertilizer (salt raises derived soil capacitance, x3.25 in the cup test, so a
  fertilized pot can read wet for too long); a first watering that is only a top-up; knocks with the level condition.

## Rate decides, value as a sanity check (2026-12-14, offline test, not built)

The maintainer's revised design: the rate decides; the value only holds an alert while the soil is clearly too wet
for the rate to be believed, and the alert comes once both agree. Tested with
`MSV4/research/watering/msv4_rate_level_check_test.py` (about 1 min) on the real sensor 10 and 11 records. **The records are
measured. Every disturbance below is simulated.** "Check T" = 24 h median soil capacitance at or under T of the
wettest level the pot has shown. "Blocked" = an alert the live rule gives on the same record that the check
removes before the next watering. There is no backstop in this test. With the check, a blocked alert would wait
for the 14-day CHECK SOIL.

The undisturbed records reproduce the first run: all four real alerts at the same hour under every check.

| Simulated | Begonia, 3 real alerts (21-25 %) | Alocasia, 1 real alert (10-30, 36 %) |
|---|---|---|
| Knock down 10 or 25 %, at 43, 100 or 140 h | No change, any T | No change, any T |
| Knock up 10 or 25 % | Read as a watering: no alert under any rule, the live rule included (known gap) | Same |
| Reseat x0.75 to x1.3, 1 h before a watering | No change | x1.1 and x1.3: **blocked at 0.4**, pass at 0.5 |
| Salt as a lift, +10 % of the cycle's level | No change | **Blocked at 0.4** |
| Salt, +25 % | 0.4: 2 of 3 late, up to 18 h | **Blocked at 0.5 and 0.4** |
| Salt, +50 % | 0.5: 3 of 3 late, up to 40 h. 0.4: **3 of 3 blocked** | **Blocked at 0.5 and 0.4** |
| Salt as a gain, x1.25 | No change | **Blocked at 0.4** |
| Salt as a gain, x1.5 | No change | **Blocked at 0.5 and 0.4** |
| The pot's first watering is a small one | Full first waterings pass: alerts at 25, 29, 34 % of the first cycle's level | 10-30 as the first watering: alert at 62 % of its level, **blocked at every T** |
| 3-day slow spell: live alerts above 40 % | 2 of 24. 0.5 keeps both; 0.4 removes both (1 comes 102 h later) | 20 of 30. 0.5 removes 12 and keeps 8; 0.4 removes all 20, and 7 come later once the soil reaches 40 % (up to 157 h) |

- **Every block lands on one alert:** the Alocasia 10-30 alert, after a small watering. It sits 0.14 under 0.5 and
  0.04 under 0.4 of the pot's wettest level. A gain lifts it past T because the wettest level came from earlier,
  unscaled cycles. It is the only real Alocasia alert in the record, so the Alocasia margin rests on one point.
- **Knocks and reseats never matter at 0.5.** Downward knocks are spliced out before the level is read.
- **The learning check is no better than a fixed line here.** It moves the Begonia to 0.40 (+0.15) or 0.35 (+0.10).
  That pot had only 2 wet alerts in 24 spells, and at +0.10 it blocks one +25 % salt alert. The Alocasia, where
  spells matter, has one alert to learn from, so it stays at 0.50 or 0.46 and behaves like 0.5 (12 or 13 of 20 removed).
- **Not measured:** a real fertilized MSV4 watering (the cup test gave x3.25 in derived soil C, in water), a real
  weather spell, and any Alocasia cycle after a full watering that reached the rate alert.

## Slope rule on the receiver (2026-12-08): for the no-internet setup

The maintainer: "we gotta make sure that the no internet version can work also", because the parents
choose local-only or cloud during setup. A receiver in local-only mode never pulls the cloud's answer,
so before this its MSV4 cards had no WATER NOW at all.

**Built:**

- `DisplayCenter/.../SlopeRule.h`: a C++ port of `slope.ts` and the parts of `runBalance` the rule
  reads.
- `SlopeLocal.h`: the hourly record (the cloud's migration-046 aggregation), the clock, and the
  publishing.
- **Which answer a card shows:** the receiver's own when the cloud's is not fresh. Its answer is in
  `/data` either way (`autoCal.receiverSlope`).
- **Clock:** see `ESP32_DISPLAY_FLASHING.md`.

**Parity:** `DisplayCenter/scripts/verify_slope_rule_cpp.mjs` compiles the header with g++ and
checks it against `slope.ts` hour by hour and at cut-off statuses with display bounds. It covers:

- the 12 cloud fixtures;
- 27 disturbed copies of the sensor 10, 11 and 14 records. The fixtures alone never reached the
  splice and return path, so the copies add pulls into air, 30 h and 70 h gaps, knocks up and down,
  an early rise, and hot spells.

Totals: 33,360 hours and 14,823 statuses. All match.

**Mutation checks:**

| Change | Caught? |
|---|---|
| 12 h hold shortened by 1 h | Yes, 74 mismatches |
| Hot-hour margin 6 → 2 °C | Yes, 9,616 mismatches |
| Splice limit 48 → 6 h | Yes, 1,887 mismatches (with the disturbed copies; 0 before them) |
| STEP_SIGMA 10 → 9.5 or 5 | No: the 500-unit step floor decides on these records |
| Splice limit 48 → 47 h, Cm rise `>` → `>=` | No: nothing sits at those margins |
| Cm air test 8 → 1 pF | No: every air hour here is also open |
| Clearing waterings before teaching, disabled | No: no unconfirmed rise before teaching reaches an output |

`slope.test.ts` has the same blind spots against the Python.

**The receiver's record over time (host test, 2026-12-08).** A verification pass found that a
local-only receiver went from OVERDUE to UNCERTAIN "no air reference" after about 30 days: the air
hours the rule had learned the probe's air Cd from left the 30-day record. `SlopeLocal.h` now keeps
the learned value in the sensor's file (build slope-local-v2). A value the cloud sends later replaces
it.

`DisplayCenter/scripts/verify_slope_local.mjs` runs `SlopeLocal.h` on the host with an in-memory
LittleFS against a simulated probe at 10-minute wakes:

- 6 h powered in air, then soil drying exponentially (tau 3 days);
- waterings on days 3, 10 and 17, then none, to day 50;
- a 2 h receiver restart, then a watering.

It reproduced the reported failure on the v1 code: OVERDUE days 28-30, "no air reference" from day 31.
It also found a second one: when the hours before the last watering left the record (day 47), v1 read
"waiting for a watering" for a day (144 ten-minute answers) before its OVERDUE override took over. The
override now applies once a remembered watering, with none since, is backstop + 48 h old, which is the
rule's own definition.

With both fixed:

| Check | Result |
|---|---|
| Never "no air reference" | Passes |
| WATER NOW, then OVERDUE | Day 26, then day 28 |
| OVERDUE every 10 minutes from then to day 50 | Passes |
| Air Cd learned (13.50 pF), kept past day 30 and through the restart | Passes |
| Time off measured from the probe's wake counter | 119 min for 2 h |
| Watering after the restart | Reads OK |
| Cloud air Cd replaces the learned one, then survives a restart | Passes |

Mutation checks, each putting one v1 behaviour back:

| Change | Caught? |
|---|---|
| Learned air Cd not kept | Yes, 8 checks fail |
| Old OVERDUE override (waits for the watering hour to leave) | Yes, 144 answers not OVERDUE |
| Learned flag not saved to the file | Yes |
| The cloud sending the same value does not mark it the cloud's | Yes |

**Review fixes (2026-12-08 night).** A review of the receiver, cloud and tooling paths found four
more problems in the slope rule's surroundings. Each was reproduced before it was fixed.

| Finding | Reproduced | Fixed in |
|---|---|---|
| Receiver: OVERDUE from a watering before a 100 h silence | Yes, host test | slope-local-v3 |
| Receiver: air reference kept after 3 air hours (13 pF where the median is 15) | Yes, host test | slope-local-v3 |
| Receiver: a save cut short lost the record | Yes, 0 of 120 hours after restart | slope-local-v3 |
| Cloud: bounds around the raw reading, decoded with the displayed one | Yes, 1.15 points off on sensor 10's record | 047 + receiver-snapshot |
| Cloud: a calibration reset in soil dropped the air reference | Yes, sensor 14: 23.7825 pF to none | 047 + receiver-snapshot |
| Cloud: a late backlog never reached the hourly cache | Yes, local PostgreSQL: 0 cached hours | receiver-snapshot |

Details: `DisplayCenter/docs/ESP32_DISPLAY_FLASHING.md` and `cloud/docs/SUPABASE_SETUP.md`.

**Not yet tested:**

- The hourly store, the clock and publishing have run on no hardware; the host test uses a simulated
  probe, not a recorded one.
- slope-local-v3 is on both receivers since 12-08 ~21:50, and 047 plus the function change are live
  (~21:45). Build two runs local-only mode on slope-local-v4 since 12-08 ~23:50. Its stored record
  and clock survived a reset on 12-09 00:33 (see ESP32_DISPLAY_FLASHING.md). An air reference
  learned locally and kept across a restart is still unseen on hardware.
- The local record starts at the flash. A probe already in soil reads UNCERTAIN ("no air reference")
  on its own until the cloud's `airCdPf` reaches it. A local-only unit never gets one, so its probes
  need 3 h powered in air near it before going into soil.

## Default air Cd (2026-12-09)

The maintainer asked for a baseline in-air Cd to fall back on when a probe has none of its own,
using sensor 14's for now as a global value, to be refined later.

- **Value:** `DEFAULT_AIR_CD_PF = 23.7825` pF, sensor 14's air Cd. It is defined in `slope.ts`
  and in `SlopeRule.h`, and `verify_slope_rule_cpp.mjs` fails if the two differ.
- **Order the rule tries:**
  1. a stored value;
  2. the probe's own leading air hours;
  3. air hours from before a calibration reset (cloud only);
  4. the default.

  "No air reference" no longer occurs.
- **How it is labelled:** `cdAirSource` / `slopeCdAirSource` reads `default`. The cloud never sends
  the default to receivers as the probe's `airCdPf`, because a receiver would keep it as that
  probe's own and never learn the real one. A receiver never stores the default either.
- **Tests:**
  - Parity: 3 new copies of the records with the leading air hours removed and no stored value, so
    they run on the default. They give 35,344 hours and 15,684 statuses equal between the cloud and
    receiver copies.
  - Receiver host case: a probe that goes straight into soil uses the default, does not keep it, and
    takes the cloud's value when one arrives. It fails if the default is removed.
- **What it costs on the stored records.** Each record's verdict, hour by hour, with its own air Cd
  and with the default:

| record | own air Cd | default minus own | same verdict | alert hours own / default |
|---|---|---|---|---|
| sensor 10 | 12.970 pF | +10.81 pF | 99.8 % of 1050 h | 25 / 27 (2 h ok -> water now) |
| sensor 11 | 13.535 pF | +10.25 pF | 99.1 % of 877 h | 186 / 190 (4 h ok -> water now, 4 h water now -> overdue) |
| sensor 14 | 23.782 pF | 0 | 100 % of 70 h | 0 / 0 |

Sensors 10 and 11 read about 10 pF lower in air than sensor 14, so the board-to-board spread is
large. Even so, on these records the default moves an alert only a few hours earlier, because the
rule reads a slope ratio and not a level.
