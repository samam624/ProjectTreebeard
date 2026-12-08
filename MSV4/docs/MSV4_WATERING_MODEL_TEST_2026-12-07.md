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
`python MSV4/scripts/msv4_watering_model.py --self-test` for synthetic regression checks and
`python MSV4/scripts/msv4_watering_model.py` for the historical replay with the local raw caches,
Node and Matplotlib. The original experiment follows for comparison.

## Original experiment

- Script: [`MSV4/scripts/msv4_watering_model.py`](../scripts/msv4_watering_model.py) (`--self-test` passes)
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
