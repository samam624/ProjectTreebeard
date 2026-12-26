# WATER NOW from "slow for X days" (2026-12-23)

Status, 2026-12-23 evening (updated 12-24, last section): **live** in the cloud (receiver-snapshot v56, plant-dashboard v35, Netlify
History page f6069e08d3) and on the main receiver (`slow-phase-v2`). The parents' unit was not flashed: it uses the timer.
"Live rule" below means the rule this replaces.

Maintainer's question: "once this plant has reached that slow decline in moisture for x amount of days then
water it again?" The bare Dugtrio pot dries slowly from the start and must not alert yet.

## Rule tested

- Drying speed = fall in soil C between one 24 h median and the next (pF/day), sun-hot hours left out.
- Slow = speed at or below **25 %** of the fastest speed so far in this cycle.
- WATER NOW once slow has lasted **3 days** without a break and water left is at or below **25 %** (the live limit).

## Result

`python MSV4/research/watering/msv4_slow_phase_test.py`; plot `data/sensor_logs/latest/slow_phase_rule.png`.

| Pot, cycle | New rule, day | Live rule, day | What is known |
|---|---:|---:|---|
| Hoya 12-17 | 5.3 | never in 6.0 | completely dry by touch on day 6 |
| Board 5 pot 12-11 | 8.5 | 9.8 | completely dry by touch on day 12 |
| Begonia 10-18 / 10-27 / 11-05 | 7.9 / 7.5 / 6.8 | 6.5 / 6.6 / 6.4 | he watered on day 9; "about weekly, not under 6 days" |
| Begonia 11-14 | none in 5.8 | none | cycle cut short |
| Alocasia, 5 cycles | none | none | judged overwatered; no alert wanted |
| Dugtrio 7 / 5 / 3 cm | none in 10 | none yet | surface still moist; 2163 g |

- Lines from 15 to 35 % move the Hoya by 0.7 day, the Begonia by up to 1.9 and board 5 by 2.3, with no new alert.
- 1 day instead of 3 alerts on the Begonia at day 4.8-5.9 (too early). 4 days misses the Hoya in its 6.0 days.
- Speed alone also separates every recorded pot, but a 3-day stop in drying (cold, dark spell) would then alert in
  314 of 321 simulated starts. With the water-left check: 0 of 321.
- The Dugtrio probes dipped under the 25 % line for 0.2-0.3 day around day 8. Their water left was never under 68 %.

## Two faults in the live rule

1. **It never fires on a fast pot.** Its reference speed is fixed 84 h after the watering. The Hoya was already in its
   slow tail by then, so its ratio settled at 0.40 and could not reach 0.20. Only the 14-day backstop was left.
2. **The 14-day backstop ignores water left.** If the Dugtrio probes carry on as they are, all three say WATER NOW on
   2026-12-27 around 18:00 with 68-76 % water left (replay with their last day repeated). Built: the backstop also
   needs water left at or below 25 %. That revises the 2026-12-08 decision that a slow pot is never silent forever.

## Limits

- 25 % and 3 days were chosen on these same cycles: five dry-downs that reached an alert, in three pots, all indoors.
- When the Hoya and board 5 actually became dry is not known; only that they were dry on 12-23.
- A probe pushed into soil that is already dry has no fast phase and a false "100 %" water left. It needs one watering
  first. This rule runs from the insertion, so a watering minutes after it (the Hoya) is enough.
- Nothing outdoors: no MSV4 has been rained on in soil.

- A pot that stays wet never alerts, and one only ever inserted, never watered, keeps reading LEARNING.

## What was built

- The rule, in `msv4_slope_rule.py`, `slope.ts` and `SlopeRule.h`. The card's line now means "slow" (default 25 %, was 20).
  The old rule stays in `msv4_slope_rule_84h.py` for the dated replay scripts.
- **Water left right after a watering.** The Hoya, watered at 20:00 on 12-23, still read 1 % at 21:30: the card shows a
  6 h median, which was still full of dry hours. The median now starts at the watering; the same record reads 100 % at 21:00.
- **An alert outlives the receiver's 30-day record** (`SlopeLocal.h`). Its first hour is stored with the record until a
  watering ends it. Before, any pot whose last watering had left the record read OVERDUE, wet or not.
- Receiver build tag `slow-phase-v1`. Card and History help text say 3 days, 25 % and "14 days only if dry".

## Checks (all pass, 2026-12-23)

- `slope.test.ts` 63, drying history and water left 9, water balance, autocal and region 48.
- `verify_slope_rule_cpp.mjs`: `SlopeRule.h` equals `slope.ts` on 71 records (14 fixtures, 57 disturbed or extended).
- `verify_slope_local.mjs`: 11 receiver simulations, among them a pot kept wet for 48 days (no alert) and an alert kept
  from day 25 to day 45 across a restart. Both scripts now run their parts side by side.
- The other 14 `verify_*.mjs`, the page builders' `--check`, and a compile (79 % of program space).
- New cloud code on the main receiver's data to 21:00: Hoya OK, 100 %; board 5 OVERDUE; the three Dugtrio probes LEARNING.

## Two older faults, fixed the same evening

1. **A watering of a very dry pot could be taken for the blade being pushed deeper** (`keepClockThroughDepth`, 12-15), so
   the cycle did not restart and WATER NOW would stay on. `node MSV4/research/watering/msv4_timer_rewet_test.mjs`: Hoya 12 of 27
   replayed waterings, 3.5 to 5.8 days into the drydown; the other three probes 2 of 505. Every real watering on record
   was kept. The 12 fell 3.9 to 4.7 in ln(R/C); the pushes on record fell 1.0, the largest settling step 2.5.
   **Fix:** a fall of 3.0 or more is water whatever R x C did (`DEPTH_MAX`). Now 27 of 27; the other probes unchanged.
   A real push out of bone-dry into wet soil has never been recorded; if it falls more than 3 it now restarts the cycle.
2. **The watering was missed when the hour after it was lost.** The receiver keeps the running hour only in RAM, so a
   restart loses it. The one wet hour before the gap then hid the rise. The 21:53 flash did this to the Hoya's own copy
   on the receiver; the cloud had the hour. **Fix:** when the last hour before a gap is itself the start of a rise, the
   gap is measured from the hour before it (`water-balance.ts`, `msv4_watering_model.py`, `SlopeRule.h`).

Tests: on the 14 older fixtures every hour is unchanged. New: two fixtures (`rewet-dry-s13`, `rewet-lost-hours-s13`), three
tests in `slope.test.ts`, and a receiver simulation restarted 10 to 180 min after a watering. The new tests fail on the
earlier code. Cloud tests 168 of 168; C++ equals TypeScript on 73 records; 12 of 12 receiver simulations.

## A watering that did not fill the card (2026-12-24)

Status: **live** since 2026-12-24 ~00:25 PST: receiver-snapshot v57, plant-dashboard v36, and the main receiver
(`water-shows-at-once-v1`). The parents' unit gets it from the cloud; its own offline copy does not have it.

Board 5 was watered between 23:47 and 23:57 PST on 12-23, after days dry (71.9 to 5.75, then 4.2 kohm). The card went
yellow, then back to red.

- **Yellow:** the receiver decoded the first wet reading with the range built around the last dry one (about -5 %). The
  next range was built around the wet reading, still with the OVERDUE verdict.
- **Red:** the step test in `runBalance` needs three clock hours. It also looks away for 6 h after a shift, and at 19:00
  the room had warmed 6 C, which moved the number by -545 and was booked as one. Replayed: OVERDUE until 04:00.
- The water-left step detector had it in the same hour, a fall of 5.41 in ln(R/C). Nothing used that.

**Fix** (`slope.ts`, `msv4_slope_rule.py`, `SlopeRule.h`): a wetter step of 1.5 or more (`WATER_FALL`) restarts the cycle
when the step test has not judged that hour, except in a pot's first 24 h. The card also shows such a step in the hour it
appears, before the next hour confirms it. If it does not last, the alert returns unchanged, and the receiver stores nothing
until it is confirmed.

- The 11 waterings on record fall 1.73 to 5.12; the only other wetter step is 0.35, 2 h after an insertion; the
  largest push is 1.0. The 1.5 line was chosen on these same records.
- Settled history of sensors 10 to 14: no hour changes. 39 of 39 older fixtures: no hour changes.
- The hour's median must turn wet, so a card can take about 30 min, plus up to 10 min until the receiver's next pull. It
  may show yellow until then.
- Not fixed: a watering while the room is more than 6 C over the pot's 3-day median (hour marked hot) still waits.

Tests: `slope.test.ts` 77, other cloud tests 60, C++ equals TypeScript on 75 records, 13 of 13 receiver simulations.
