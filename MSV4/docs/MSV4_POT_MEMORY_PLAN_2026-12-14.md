# MSV4 pot memory: plan to pick up (December 14, 2026)

**Status: both pieces tested offline on December 14 (results below). Nothing is built into the live rule, and it
is unchanged. Two decisions are Sam's:** the sanity check's setting, and whether to build the pot memory with the
curve check and the rename reset.

**REQUIREMENT (maintainer, December 15): by the end of this work, BOTH receiver paths must still give WATER NOW
correctly.** One path is the local-only receiver: no cloud, the rule in `SlopeRule.h` / `SlopeLocal.h`, history in
LittleFS. The other is the cloud-connected receiver: `slope.ts` in receiver-snapshot, then the dashboard. Every step
below lands in both, with the existing parity tests (`slope_rule_host_test.cpp`, `slope_local_host_test.cpp`,
`verify_slope_rule_cpp.mjs`) extended to cover it, and is checked on a receiver in local-only mode before it counts
as done.

**Start here:** both pieces were tested offline on December 14. Each now waits on a decision.

**Maintainer, December 15 (saved for later; nothing approved to build):**
- "Save this for later": the bulk-phase WATER NOW rule. See
  [Proposal: WATER NOW when the bulk phase is seen](#proposal-water-now-when-the-bulk-phase-is-seen-maintainer-december-15-offline-numbers-not-built).
- Wanted: **the 20 % threshold adjustable in the dashboard.** Some plants need less water and some more, so one
  static 20 % will not fit all.
  - This is a per-plant setting, not per-watering input, so it is a second exception to the no-input rule.
- Wanted: the **resistance check that excludes slow days**. The capacitance rate decides, and WATER NOW is held while the
  resistance value still says wet. This is the other session's drying-history preview: rate ≤20 % AND the resistance
  number ≤25 % of the cycle's rise remaining.
  - It is preferred over the soil-C check thresholds (50 %/40 %) in item 1. Its own thresholds are not tested
    against the simulated knocks, reseats and salt here.

1. [Rate decides, moisture value as a sanity check](#rate-decides-moisture-value-as-a-sanity-check): stops a false
   WATER NOW on wet soil. Choose 50 %, 40 %, or no check until a fertilized watering is measured.
2. [Pot memory](#second-offline-result-december-14-a-cue-that-tells-pots-apart): with the R·C drying-curve check,
   it brings back most alerts lost to charging with 0 false alerts after a simulated move. A real move check is
   due about December 17, and the rename reset is proposed.

## The question

Today every watering starts a fresh calibration, so the card never gets better at reading a pot it has watched
for months. Sam's point: about 99 % of the time a probe sits in the same pot for a very long time. Can it learn
from that and still survive bumps, pot moves and fertilizer?

## How it works today (slope rule)

| Time after a watering | What happens |
| --- | --- |
| 0 | Cycle starts, card at 100 % |
| 84 h (3.5 days) | Earliest reference drying speed |
| After that | Percent falls as drying slows against that reference |
| Speed at or below 20 % of the reference for 12 h | WATER NOW (at 14 days at the latest) |
| 48 h later | OVERDUE |

**The weak spot is charging.** Hours in air end the cycle. A probe put back into a nearly dry pot has missed the
fast early drying, so it has nothing to compare against. In simulated returns to the same pot that needed water,
237 of 255 gave no alert before the next watering
([pot moves record](../../cloud/docs/MSV4_POT_MOVES_AND_DRY_SOIL_2026-12-14.md)).
Until this is fixed: charge right after a watering, or leave the probe in and put the pot in the light.

## What the records show (measured)

From `node cloud/research/msv4_cycle_repeatability.mjs`. Dates are Pacific.

**Sensor 11, Begonia**

| Watering | Early drying, pF/day | WATER NOW at | Speed at the end, share of reference |
| --- | ---: | ---: | ---: |
| Oct 18 | 10.5 | 6.5 days | alert reached |
| Oct 27 | 7.0 | 6.6 days | alert reached |
| Nov 5 | 6.2 | 6.4 days | alert reached |
| Nov 14 | 7.9 | not reached | 0.26 at 5.8 days |

**Sensor 10, Alocasia**

| Watering | Early drying, pF/day | WATER NOW at | Speed at the end, share of reference |
| --- | ---: | ---: | ---: |
| Oct 10 | 1.96 | not reached | 0.52 at 8.3 days |
| Oct 19 | 1.82 | not reached | 0.39 at 11.6 days |
| Oct 30 (small watering) | 1.25 | 9.4 days | alert reached |
| Nov 10 | 1.84 | not reached | 0.30 at 5.9 days |
| Nov 15 | 1.89 | not reached | 0.66 at 4.6 days |

- Early drying speed repeats within about 4 % in the Alocasia without the small watering, and within about 35 %
  of the average in the Begonia.
- Days to WATER NOW repeat in the Begonia only. The Alocasia reached it once.
- This is two pots over one autumn. It shows the idea is worth testing, not that it works.

## Proposed design

Keep the slowdown rule as the judge and add a memory for each pot.

**Learn**
1. **Usual early drying speed.** After charging, compare with this instead of starting from nothing. The alert is
   a fivefold slowdown, so an error of about 25 % should matter little (inferred, not tested).
2. **Usual days until the slowdown.** For "about 2 days left", and to notice an odd cycle. Weight recent cycles
   more, because drying changes with the season.
3. **Usual daily temperature wobble.** Subtracting it might give a usable speed before 3.5 days.

**Do not learn**
- Wet and dry levels: bumps and fertilizer shift them.
- When the user waters: watering early would teach it to alert earlier each time. A cycle cut short only says
  "this pot lasts at least this long".

**Safety rules**
- Little history: behave exactly as today. Use the memory only after about 3 cycles agree.
- One odd cycle is ignored. Two in a row mean the pot changed: forget and start again.
- The memory never cancels a WATER NOW from the slowdown rule.
- No buttons, tags or other user input.

**Hardest case:** a probe moved to a different pot. Until that pot proves different, the old memory could give a
wrong alert. This is the main thing the test has to settle.

## Rate decides, moisture value as a sanity check

**Why:** drying can slow because the room turned cool or humid, not because the soil is dry. Sam, December 14: "its
gonna have to be a combination of both the rate and the actual values."

**Sam's direction, later the same night (this replaces two equal conditions):** "it shouldnt be an equal balance of
both, rate is very good at getting close to the value in real conditions, its just if strange stuff happens that we
would have to check against the value. It should be like not 2 static levels but more of a use the rate and then do a
sanity check against the moisture value."

**The design to test**
1. **The rate decides,** exactly as now: at or below 20 % of the reference for 12 h.
2. **Then one sanity check:** is the soil plausibly dry for this pot? In a normal cycle it always passes and changes
   nothing. It only holds the alert when the value is clearly too wet for the rate to be believed.
3. **If it fails, wait and keep checking.** The alert comes once the value is plausible and the rate still agrees.
4. **The check should not be a second fixed line** (proposal, not tested): start loose, around 50 % of the pot's
   wettest, then use the levels this pot had at its own earlier rate alerts. The Begonia's were 25, 22 and 21 %. Those
   come from the rule's alerts, not from when Sam waters, so his habits are not learned.
5. **At 14 days with no alert, show CHECK SOIL** instead of WATER NOW, so WATER NOW always means the soil really dried.

**First offline result** (`python MSV4/research/watering/msv4_rate_level_stall_test.py`; full record in
[the watering model doc](MSV4_WATERING_MODEL_TEST_2026-12-07.md), "Rate and level together"):
- Three-day slow spells were simulated in the nine recorded cycles. Today's rule alerted with the soil above 40 % of
  its wettest level in 20 of 30 Alocasia cases and 2 of 24 Begonia cases.
- That run used a fixed line. At 40 % it rules those out by definition; at a looser 50 %, 8 of the 20 Alocasia cases
  and both Begonia cases remain (soil between 40 and 50 %). At either setting all four real alerts kept their exact
  time (levels 21, 22, 25 and 36 %), so in normal cycles the check stays out of the way.
- It must be the wettest the **pot** has been. Measured against this cycle only, the Alocasia alert after the small
  watering never came.

**Second offline result, December 14** (`python MSV4/research/watering/msv4_rate_level_check_test.py`; table in
[the watering model doc](MSV4_WATERING_MODEL_TEST_2026-12-07.md), "Rate decides, value as a sanity check"). Every
disturbance is simulated on the real records:
- **Knocks and reseats change nothing at 50 %.** At 40 %, a reseat that reads x1.1 or more blocks the Alocasia alert.
- **Fertilizer is the risk.** A lift of +25 % of the cycle's level blocks the Alocasia alert even at 50 %. At 40 %,
  +10 % already blocks it. The Begonia survives up to +25 % at either setting (late by at most 18 h).
- **A small first watering blocks the first alert at every setting.** The Alocasia's 10-30 alert, if that had been
  the pot's first watering, sits at 62 % of its own level.
- **Slow spells, Alocasia:** 50 % removes 12 of the 20 too-wet alerts; 40 % removes all 20.
- **The learning check is no better than a fixed line:** the Alocasia has one alert to learn from.
- Every block is the same alert (Alocasia 10-30, 36 % of the pot's wettest). The margin rests on one point.

**To do**
1. ~~Test knocks, reseats, a small first watering and fertilizer~~ and ~~compare the learning check with fixed
   lines~~: done above. **Sam to choose:** 50 %, 40 %, or no check until a fertilized MSV4 watering is measured.
2. Build both parts in `msv4_slope_rule.py`, then `slope.ts` and `SlopeRule.h`, which must match it. CHECK SOIL also
   needs wording on the display and dashboard.
3. Show Sam the results before any deploy or flash. He has not approved building or deploying it yet.

**Where this meets the pot memory**
- "Do not learn wet and dry levels" above needs an exception: the check remembers the pot's wettest level, and perhaps
  its levels at past alerts. They only back up the rate, never trigger an alert. Decide how they are forgotten after a bump, a reseat or fertilizer.
- After charging, the rule starts fresh and has no wettest level for a nearly dry pot. Remembering it along with the
  early drying speed would cover both, so test the two together at the end.
- "The memory never cancels a WATER NOW" still holds for the pot memory. The sanity check is part of the judge
  itself, and it can hold an alert back.

## First offline result (December 14): the memory works in the same pot and fails a move

`python MSV4/research/watering/msv4_pot_memory_test.py` (about 40 s). Offline only, nothing live changed. The memory is
the early drying speed only. A cycle that starts at an insertion uses the remembered speed as its reference
instead of measuring its own 84 h later. Everything else is the live rule. The records are measured; every charge
and move is simulated on them. The script that made the 237 of 255 figure was not saved. This one rebuilds the
replay on the Python reference with its own case grid, so its counts differ.

**Charging in the same pot.** Out 3, 12 or 30 h, back at x0.75, 1 or 1.3, every 12 h through each cycle where the live
rule alerted. "Room" = back at least 96 h before the next watering, the least any alert needs.

| Memory | Begonia, alerts in cases with room | Alocasia, alerts in cases with room | Timing vs the undisturbed alert |
| --- | ---: | ---: | --- |
| None (live rule) | 3 of 225 | 0 of 99 | |
| This cycle's own reference, if it existed before the pull | 27 of 225 | 19 of 99 | Begonia +36 to +53 h |
| Median of the pot's earlier cycles | 144 of 225 | 94 of 99 | |
| Median of the pot's other cycles (a mature memory) | **168 of 225** | **94 of 99** | Begonia median +17 h (-31 to +56); Alocasia median -19 h (-93 to +14) |

- **No early alerts.** In cycles the user watered before any alert (516 cases), no variant alerted more than 24 h
  before that watering.
- **The Alocasia part is one cycle,** the one after the 10-30 small watering. Its own reference was 1.26 pF/day
  against the pot's usual 1.83-1.94, so the memory alerts earlier than the live rule did there (up to 93 h).
- The cases with no room are the misses no reference can fix: back within 4 days of the next watering.

**Moves.** The Alocasia record stitched onto the Begonia record and the reverse. The old pot's memory is trusted.

| Move | Cases | False alerts, live | False alerts, memory |
| --- | ---: | ---: | ---: |
| Alocasia (1.83 pF/day) to Begonia | 36 | 0 | 0 |
| Begonia (7.47 pF/day) to Alocasia | 45 | 0 | **15** |

A fast pot's memory makes a slow pot look 5x slowed. It fails the go-live bar (0 false after a move).

**Guards tried against the move, none good enough:**

| Guard | Begonia charges kept (of 168) | Alocasia charges kept (of 94) | False after Begonia to Alocasia (of 15) |
| --- | ---: | ---: | ---: |
| Level on return within x0.6-1.6 of before the pull | 129 | 94 | 12 |
| Remembered wettest level, sanity check at 50 % | 168 | 94 | 15 |
| Also slowing against its own speed, to 0.8 | 99 | 72 | 15 |
| Also slowing against its own speed, to 0.6 | 45 | 48 | 7 |

- **Level on return** cannot separate the two cases. Same-pot returns read 0.38-1.32 of the level before the pull
  (the pot dries while the probe is out, plus the reseat). Moves read 0.45-1.20.
- **The remembered wettest level** says nothing about another pot: the Alocasia's wettest is 21.9 pF, the Begonia's 41.3.
- Not tested: radio signal strength as a "same place" cue. The two records come from different probes, so their
  signal strength would separate them trivially and prove nothing.

**Where this leaves it:** by rate alone, a nearly dry same pot and a slower different pot look the same. The memory
can bring back most alerts lost to charging only if a probe is never moved to a slower pot, or if something
other than the rate and level tells the two apart. **Found the same day:** the drying curve against soil R·C, below.

**Not done yet:** sensor 14 (one cycle so far), fertilized waterings (none measured), the days forecast and the wobble.
**To decide (unchanged):** how many agreeing cycles before the memory is trusted, and what counts as an odd cycle.

## Second offline result (December 14): a cue that tells pots apart

Sam asked for a cue that uses how much data each pot has. He also said users can be asked to rename the card when
they switch pots.

**Soil R·C is a wetness reading that ignores the electrode (measured).** Soil resistance x soil capacitance cancels
the geometry: C grows with the contact area and R falls with it. In the Dugtrio pot, the three probes at 7, 5
and 3 cm read soil C of 45, 27 and 20 pF (2.3x apart) but R·C of 0.082, 0.084 and 0.080 µs, on three different probes.
It runs from about 0.08 µs when wet to 0.12 when dry, in both the Alocasia and the Begonia.

**Each pot has its own drying curve against R·C, and it repeats** (`msv4_pot_memory_test.py`, measured on the records):

| R·C, µs | Begonia, % of the level per day (4 cycles) | Alocasia (5 cycles) |
| --- | --- | --- |
| 0.085-0.095 | 46-50 | 9-13 |
| 0.095-0.105 | 19-26 | 10-14 |
| 0.105-0.115 | 14-20 | 4-7 |
| 0.115-0.125 | 13-14 | 4-7 |

Both axes are free of the signal's size, so a reseat does not move a pot off its curve. This separates the case
rate alone could not. A nearly dry same pot sits on its own curve: dry R·C, slow drying. A slower different pot
sits off it: wet R·C, but drying too slowly for that wetness.

**The check:** 72-84 h after the probe is back, compare the measured speed with the remembered curve at the measured
R·C. Use the remembered reference only if the two agree within x0.7 to x1.43. Otherwise behave exactly as today.

| | Live rule | Memory alone | Memory + curve check |
| --- | ---: | ---: | ---: |
| Begonia charges, alert back (of 225 with room) | 3 | 168 | **162** |
| Alocasia charges (of 99) | 0 | 94 | **33** |
| False alerts after a move (of 81) | 0 | 15 | **0** |
| Early alerts in cycles watered before any alert (of 516) | 0 | 0 | 0 |

- **Measured over remembered speed:** same pot 0.65-1.41 (Begonia) and 0.41-1.89 (Alocasia). Begonia to
  Alocasia 0.18-0.68, Alocasia to Begonia 2.3-5.4.
- **The margin is thin:** the worst move read 0.68 against the 0.70 edge. At x0.6 three false alerts come back.
- **The Alocasia cost** (33 against 94) is all in its one test cycle, after the 10-30 small watering, which really
  did dry slower than its usual curve. That is the check working as designed, but it costs alerts.
- **Simulated:** the reseats (R scaled by 1/gain, as the depth test shows) and the moves (stitched records from two
  probes; R·C agrees across probes in one pot, so this is a fair test).
- **A real knock DID move R·C (measured, sensor 14, December 13 13:00):** soil C x0.85, resistance x1.47, contact
  capacitance -24 %. R·C went from 0.131 to 0.165 µs (+25 %), and +22 % with the contact-corrected resistance. Depth
  cancels; this knock did not. Either the blade lost contact or it moved into drier soil near the surface, and the
  data cannot tell which. The simulated reseats above assumed R·C unchanged, so they are optimistic for knocks.
  A knock most likely makes the check say "different pot", which falls back to today's rule.
- **A clean pull-out did NOT move R·C (measured, sensor 14, December 7 ~17:21 PST).** This was the deliberate
  half-way pull with no water (fleet.json `knock_test_2026_12_07`).
  - Resistance went from 20.6 to 32-36 kohm (×1.6-1.75), and soil C from 8.21 to 4.6-4.9 pF (×0.56-0.60).
  - R·C went from 0.169 µs to 0.154-0.171 µs over the next 12 h, the same as its hour-to-hour scatter.
  - So the same blade shows both cases: less depth in the same soil cancels, and the 12-13 knock (+25 %) did not.
  - Maintainer's reading (12-15): the knock "probably made an air gap, it wasn't a clean deeper insertion".
  - Maintainer, 12-15: "Most knocks will cause an air gap not a deeper push in so I wouldnt worry too much about that."
    Design for the air-gap case, an R·C jump with no watering. Telling a push-deeper apart from a watering is low priority.

**Where the rename fits.** A rename is something the user already does, not a new button. Treat it as a hard reset:
a new name starts a fresh memory, and the old pot's memory is kept under its old name, so it comes back if the probe
returns to that pot. Every move the user renames is then safe by construction. The curve check stays as the backstop
for a move nobody renamed. Never let a missing rename mean "same pot".

**A real move is under way:** sensors 10 and 11 went from the Alocasia and Begonia pots into the Dugtrio pot on
December 13 at about 18:00. The check can first answer about 84 h later, about December 17 at 06:00. It should say
"different pot" for both. Read it from telemetry; no visit needed.

**Not done:** the cloud does not yet store R·C or the curve; R·C's temperature and fertilizer drift (salt raises
conductivity, so R·C reads wetter); MSV2/MSV3 have no Rsoil, so this is MSV4 only.

## Where the 20 % sits, and the knee in the probe's slowdown (December 15)

Picture: `python MSV4/research/watering/msv4_slope_threshold_plot.py` writes
`data/sensor_logs/latest/slope_threshold_by_plant.png`. The 20 % was chosen by hand on 12-08 and never fitted.

Measured: probe ratio when the maintainer watered:
- Begonia: 13-15 % in three cycles, and 31 % in the 5.8-day cycle.
- Alocasia (overwatered): 26-72 %. Its probe reached 20 % in one of five cycles (day 9.5).

Measured: two-line fit to each cycle's probe ratio, from day 3.5 to the watering. "Fit gain" is the error the
second line removes compared with one straight line.

| Cycle | Knee day | Ratio at knee | Fall before (%/day) | Fall after (%/day) | Fit gain |
|---|---|---|---|---|---|
| Begonia 10-18 | 5.9 | 19 % | 31 | 2 | 96 % |
| Begonia 10-27 | 5.6 | 23 % | 35 | 3 | 97 % |
| Begonia 11-05 | 4.8 | 24 % | 54 | 3 | 98 % |
| Begonia 11-14 (5.8 d) | none | | | | 74 % |
| Alocasia 10-30 | 5.1 | 37 % | 25 | 3 | 78 % |
| Alocasia 10-10, 10-19, 11-10, 11-15 | none | | | | 29-80 % |

- Every full Begonia cycle has a sharp knee at day 4.8-5.9. At the knee the ratio is 19-24 %, and after it the
  fall is 12-21 times slower. The 20 % line sits on that knee.
- On 10-27 the Begonia scale shows no matching knee: water use fell 15 %/day, then 8 %/day.
  So the knee is in the probe, not in the plant's water use.
  - Inferred: the knee is the soil around the probe running out of water. It is the same day 3-5 window as
    the gain knee measured on 12-09.
- Measured: the probe's gain (probe pF/day over scale g/day, from `msv4_probe_gain_vs_scale.gain_series`) settles
  at the Begonia knee. After the knee the probe tracks the pot at a constant gain.

  | Cycle | Knee day | Gain before the knee (pF/g) | Gain from the knee on (pF/g) |
  |---|---|---|---|
  | Begonia 10-27 | 5.6 | 0.108 falling to 0.048 | 0.039-0.053 (median 0.046), to day 9.0 |
  | Begonia 11-05 | 4.8 | 0.155 falling to 0.045 | 0.041-0.052 (median 0.045), to day 6.25 |
  | Alocasia 10-30 | 5.1 | 0.028-0.051 | 0.014-0.024, only to day 6.25 (too short to call settled) |
  | Alocasia 10-19 | none | drifts 0.055 to 0.018 from day 4.5 to 10.75 and never settles | |

  - Maintainer's reading (12-15): the water at the probe-soil interface carries most of the signal and drains first.
    After that the probe sees only the bulk soil. That is consistent with the table, but it is not measured
    directly.
- The Alocasia forms a knee once (10-30, at 37 % on day 5.1).
  - On that cycle a "fire at the knee" rule would have watered at about day 5-6. The maintainer watered at day 10.4,
    and the pot was already overwatered.
  - Not a per-plant line by itself.

## Finding the knee without the scale (December 15, offline test, not built)

Script: `python MSV4/research/watering/msv4_knee_detect_test.py`.

The detectors see only the slope rule's hourly ratio, and only the hours up to now (causal). The truth is the
scale gain's settle day: the first weighed window after which every gain stays within ±20 % of the median gain
after it.

Scale truth:
- Begonia settles on day 5.25 (10-27) and day 4.75 (11-05). The probe ratio there is 0.30-0.33.
- Every weighed Alocasia cycle (10-10, 10-19, 10-30, 11-10) never settles.

Detectors:
- **Two-line fit** (best): the line after the bend is ≥4x flatter, the fit removes ≥90 % of the one-line
  error, and the second line spans ≥24 h.
- **Flattening:** the ratio fell less than F of itself in 24 h, held H h. This one fails: it fires on all three
  Alocasia cycles it was run on, where the gain then still wanders ±35-86 %.

| Cycle | Scale settle | Two-line knee | Known on | Gain spread after it is known |
|---|---|---|---|---|
| Begonia 10-18 | no weighings | day 5.9 | day 7.4 | n/a |
| Begonia 10-27 | day 5.25 | day 5.4 | day 6.8 | ±10 % |
| Begonia 11-05 | day 4.75 | day 4.6 | day 5.6 | ±11 % |
| Begonia 11-14 (watered day 5.8) | no weighings | none | | |
| Alocasia, all 5 cycles | never | none | | |

- The bend lands within 0.15 day of the scale's settle day.
- The detector can only say so 0.9-1.5 days later. That delay is the 48 h rate window plus the 24 h of flat
  line it needs.
- It never fires on the Alocasia, which never settles. That holds for S 4-8 at G 0.9; at G 0.85 it fires late
  (day 7.7) on Alocasia 10-30.
- Thin evidence:
  - Only two cycles have a scale-confirmed knee.
  - The thresholds were chosen on the same records.
  - The depth test's weighed pothos pot is the next place to check it.
- This ties to the 12-09 measurement: with the reference taken after the knee, probe ratio = scale ratio (0.47 vs
  0.46). A knee-anchored reference would make the probe ratio the plant's water-use ratio.

### Film and bulk (December 15)

The maintainer's model: a film of water on the probe drains fast, and the probe tracks the bulk pot only once the
film is gone. That makes the rate before the knee a film rate.

Timing in the Begonia:

| Event | Day |
|---|---|
| Knee first known | 5.6-7.4 |
| The 20 % line fires | 6.4-6.6 |
| The maintainer watered | about 9 |

- The bulk-tracking phase gives 1.5-3.5 days before a healthy watering.
- The Alocasia never reaches it.
- The 20 % line falls where the film has gone (knee ratio 19-24 %).

Two measured results (ad hoc run, not saved as a script):
- **The bulk rate cannot be pulled out of the film phase with an exponential-plus-linear model.**
  - The model: soil C = c0 + A·exp(-t/τ) - B·t, fit to days 0.5-3, 0.5-3.5, 0.5-4 and 0.5-4.5.
  - τ was swept 0.2-4 d, and the fit mostly pins at the 4 d bound.
  - B came out between -10.5 and +7.9 pF/day, against a true post-knee Begonia slope of 0.92-0.93.
  - Inferred: the day-night wobble and the non-exponential film drain swamp it.
- **The Begonia's post-knee bulk slope repeats across cycles:** 0.93, 0.93 and 0.92 pF/day (10-18, 10-27,
  11-05, fit from the knee to the watering).
  - Once seen, it is a per-pot constant.
  - Alocasia, after day 6 (no knee): 0.82, 0.70, 0.30.

### Proposal: WATER NOW when the bulk phase is seen (maintainer, December 15; offline numbers, not built)

The rule: WATER NOW at the hour the two-line detector first knows the knee. A pot that never shows a knee gets
only the backstop.

Measured: the scale water-use ratio (`msv4_slope_vs_scale` arithmetic) at each moment:

| Cycle | Knee rule fires | 20 % rule fires | Maintainer watered |
|---|---|---|---|
| Begonia 10-18 | day 7.4 | day 6.5 | day 9.0 (no scale) |
| Begonia 10-27 | day 6.8, scale 0.50 | day 6.6, scale 0.52 | day 9.1, scale 0.37 |
| Begonia 11-05 | day 5.6, scale 0.61 | day 6.4, scale 0.40 | day 9.1, scale 0.40 |
| Begonia 11-14 | none (watered day 5.8) | none | day 5.8 |
| Alocasia, all five cycles | never (backstop only) | once, day 9.5 (10-30) | scale 0.60-1.0 at watering |

- In the Begonia, the knee rule and the 20 % rule fire within a day of each other, at a plant water-use ratio of
  0.40-0.61.
- In the Alocasia, the plant was still drinking at 60-100 % of its early speed when watered. That is consistent
  with "it never needed the water".
- Risks:
  - A pot that never shows a knee rests entirely on the backstop (14 days today). That includes a probe sitting
    in a spot kept wet by the saucer.
  - The detector lags the knee by 0.9-1.5 days, which leaves little margin in a fast-drying pot.
  - Only two scale-confirmed knees, and the constants were tuned on them.
  - Knocks, reseats and sun steps were not tested against the detector.
- Checks available without new hardware:
  - Sensor 14 (in a Begonia since 12-11) should show a knee within days.
  - The depth test (boards at 7/5/3 cm in one pot) separates the film model from a drying front. A probe-film
    effect gives knees at similar days at all depths; a front moving down gives later knees deeper.

## Software design going forward (December 15; a plan, nothing built)

What the records support:

| Layer | Signal | Why (measured) | Status |
|---|---|---|---|
| 1. Trigger | Capacitance drying-rate ratio (today's slope rule) | Repeatable in the Begonia. 20 % lands on its film knee (ratio 19-24 %), where the plant still drinks at 40-61 % of its early speed | Live, both paths |
| 2. Per-plant line | The ratio threshold, 20 % by default, adjustable per card | One number does not fit: the Begonia was watered at 13-15 %, the Alocasia at 26-72 % | Wanted, not built |
| 3. Wet-soil hold | A moisture value: no WATER NOW while it still says wet. Use C or R/C against the pot's wet floor, temperature-corrected, NOT R·C (see the correction below) | R/C and C keep 3-4x more drying signal per unit of wobble than R·C | Wanted; thresholds untested |
| 4. Disturbance tag | R·C step with no watering signature = contact disturbed (an air gap) | Knock +25 % within the hour; drying moves it 6-12 %/day | Design only |
| 5. Pot memory | Remembered drying speed vs R·C; rename = hard reset; bulk slope per pot | Curve check 0/81 false after a move; Begonia bulk slope 0.92-0.93 pF/day in three cycles | Tested offline; real move due ~12-17 |
| 6. Bulk phase | Two-line knee: "the probe now tracks the pot" | Gain holds ±10 % after the knee; never fires on the Alocasia | Saved for later; maybe a state, not a trigger |
| Backstop | 14 days, then WATER NOW (or CHECK SOIL, offered 12-14) | Any pot that never shows a knee or reaches its line rests on it | Live; the length was picked, not measured |

Build order:
- Each step leaves the live answer unchanged until its own offline test passes, and each lands in BOTH paths.
- Each step's offline test reuses the 12-14 scenarios (knocks, reseats, salt, stalls, first watering) in
  `msv4_rate_level_check_test.py` and `msv4_pot_memory_test.py`.

1. **R·C as a stored hourly series in both paths**, no behaviour change.
   - The receiver already stores the hourly Rsoil, Cd and Cm medians (`SlopeLocal.h`), and the cloud stores the
     same (migration 046).
   - Add the derived R·C, and parity-test it between `slope.ts` and `SlopeRule.h`.
2. **The per-card threshold.**
   - A config field with a 20 % default, settable from the dashboard (cloud config) and from the receiver's
     local `/ui`.
   - The rule reads it in both paths. With nobody touching it, behaviour is identical to today.
3. **The R·C hold.**
   - Offline-test it first against the same knocks, reseats, salt and stalls as the soil-C 50/40 % check.
     Inferred and untested: salt lowers resistivity, so R·C reads wetter and the hold errs toward watering later,
     the safe direction for overwatering.
   - Then build it in both paths.
4. **The knock tag:** an R·C step with no watering splices the cycle (as the shift logic does today) and names the cause.
5. **Pot memory with the R·C curve check and the rename reset**, after the ~12-17 real-move check.
6. **Bulk phase:** only after more scale-confirmed knees (the weighed Dugtrio pot, sensor 14's next cycle).

### Proposed history-tab curve: water left from R·C (December 15; picture only, nothing built)

`python MSV4/research/watering/msv4_new_history_curve_plot.py` writes `data/sensor_logs/latest/new_history_curve.png`.

- **The curve:** water left = 100 × (1 - ln(R·C / wet floor) / ln 1.6).
  - R·C is a 6 h median.
  - The wet floor is the lowest 24 h-median R·C seen so far, learned only from the first watering on.
  - 1.6 is where the healthy Begonia was watered (0.075 to 0.116-0.126 µs). It would be the per-plant setting.
- **Measured R·C per cycle:** after a full watering both pots start near 0.075 µs and rise smoothly every day from
  day 1.
  - Begonia, at the maintainer's waterings: 0.116, 0.122, 0.126 (0, -14, -18 % left).
  - Alocasia: 0.105, 0.118, 0.123, 0.103 (25, 6, -2, 35 % left).
  - The Alocasia 10-30 and 11-10 cycles started at 0.093 and 0.085: small waterings never re-wet it fully.
- **What it shows that today's card does not:**
  - Drying from day 1 (no 3.5-day flat 100 %).
  - How much a watering actually re-wetted the pot.
  - Disturbances as steps:
    - Sensor 14 knock: +25 %, which drops the curve to about 45 %.
    - Begonia 11-10 00:00: +9 % in one hour, with the board's signal +10 dB at the Alocasia's midnight weighing and
      watering, so the board was handled (inferred).
    - The 12-07 clean pull: no step.
- **Open:**
  - The 1.6 is the Begonia's. The Alocasia's scale says it was unstressed even at 0 % on this scale.
  - A knock leaves the curve wrong until the next watering unless the knock tag re-bases it.
  - The illustrative 25 % hold is untested.

### Correction (December 15): R·C is a poor moisture curve. Keep it for geometry, not for the value

The maintainer saw that the R·C water-left curve looks like R or C alone, with bad thermal wobble. Measured over
the whole season (hourly residual from a 24 h centred median, regressed on the tip-temperature residual; drying
change = last 24 h median minus the day-1 median; full cycles ≥ 8 days):

| Signal | Begonia: drying | Begonia: thermal | Begonia: drying / hourly wobble (raw, temperature-corrected) | Alocasia: drying | Alocasia: thermal | Alocasia: drying / wobble |
|---|---|---|---|---|---|---|
| ln R | +198 % | -0.71 %/C | 118, 163 | +101 % | -0.78 %/C | 58, 87 |
| -ln C | +149 % | -0.48 %/C | 122, 158 | +69 % | -0.45 %/C | 65, 91 |
| ln R·C | +47 % | -0.40 %/C | **41, 50** | +30 % | -0.36 %/C | **33, 42** |
| ln R/C | +347 % | -1.17 %/C | 125, 172 | +169 % | -1.22 %/C | 62, 93 |

- **R and C move in opposite directions in drying as well as with depth.** The product cancels about 75 % of the
  drying signal but only about 45 % of the temperature effect, so R·C has 3x less drying per unit of wobble than R,
  C or R/C.
- The single Dugtrio warm-up (R·C +0.3 % over 4.1 C) was not representative. Season-wide, R·C is -0.36 to
  -0.40 %/C, which supersedes "R·C partly cancels temperature" above and in the depth-test doc.
- **The split that follows:**
  - **Moisture value / history curve:** C or R/C against the pot's own wet floor, with the tip-temperature
    correction. On one probe the ratio to its own floor cancels the geometry factor too.
  - **R·C:** geometry events only.
    - R·C steady while R and C step = depth changed. Re-base the floor, because R/C moves as the square of the
      geometry factor (×2.9 at the 12-07 half-pull).
    - R·C jump with no watering = contact disturbed (an air gap).
    - R·C is also the pot-identity cue.
- Not yet redrawn.

### The fixed history-tab curve: water left from temperature-corrected R/C (December 15; picture only, nothing built)

Picture: `msv4_new_history_curve_plot.py`, now this method. The R·C version is kept dashed for comparison.

- **Value:** y = ln(Rsoil / soil C) + 0.012 × (tip - 20 C). The 1.2 %/C is the season-wide fit on these two pots.
- **Curve:** water left = 100 × (1 - (6 h median of y - wet floor) / span).
  - The wet floor is the lowest 24 h median so far, learned from the first watering.
  - The span is 4.25, the median at which the healthy Begonia was watered. That is the per-plant setting.
- **Steps (R·C only classifies them):**
  - A step starts when y moves ≥0.10 in one hour, and is judged over the hour before to the hour after.
  - Wetter soil: y falls ≥0.30 and ln R·C falls ≥0.04. Kept as real.
  - Depth changed: |y| moves ≥0.30 with ln R·C within ±0.04. Spliced out.
  - Contact disturbed: ln R·C rises ≥0.06 and y rises ≥0.05. Spliced out and tagged.
  - Splicing shifts the floor, so the curve carries on.
- **Measured on every recorded event:**

  | Event | Label |
  |---|---|
  | 7 Begonia and Alocasia waterings | wetter |
  | Sensor 14: 12-07 half-pull | depth |
  | Sensor 14: 12-11 rise | wetter |
  | Sensor 14: 12-13 knock | contact |
  | Begonia 11-10 00:00 handling | contact |
  | Anything else in either season | nothing flagged |

  The thresholds were set while looking at these same events, so this is in-sample.
- **Water left at the maintainer's waterings:**
  - Begonia: -3, -4, -2 %.
  - Alocasia: 56, 44, 37, 45 %. More consistent than on R·C (25, 6, -2, 35), and the overwatering is plain.
  - Sensor 14 after the 12-11 rise: above 100 % for about 12 h while the floor re-learns (wetter than anything seen
    before).
  - Dugtrio: all three depths overlap at 97-100 % after one day. Raw R/C differs about 5x between them.
- **Open:**
  - The temperature coefficient and the span are fitted on the Begonia and Alocasia.
  - The Alocasia's own span would be smaller.

### The rate on R/C (December 15; offline, nothing built)

`python MSV4/research/watering/msv4_rate_signal_vs_scale_plot.py` writes `data/sensor_logs/latest/rate_signal_vs_scale.png`.

The method is the slope rule's own arithmetic (48 h change of the 24 h median, over the speed at 84 h). It is
applied to the history curve's temperature-corrected, spliced ln(R/C) instead of soil C. Maintainer, 12-15: he
wants the rate shown on the history tab at some point, next to the value.

**Measured against the scale ratio** (`msv4_slope_vs_scale`, 72 weighed points every 12 h):

| Signal the rate is computed on | Median gap to the scale ratio |
|---|---|
| Soil C (today) | 0.27 |
| R/C | 0.15 |
| ln R alone (0.75 %/C correction) | 0.13 |

- Begonia 10-27, days 7.5-9: R/C 0.38-0.42 against the scale's 0.36-0.45. On soil C it is 0.13-0.17 there.
- The film knee is much weaker on R/C. Its early fall is still faster than the scale (day 5: 0.63 against 0.90).
- **The R/C rate plateaus instead of heading for zero.** That matches the plant's own use: the scale levels off at
  0.36-0.40 in the Begonia.
  - R/C rate when the maintainer watered: Begonia 0.35-0.47, Alocasia 0.38-0.88. On C: 0.13-0.15 and 0.26-0.72.
  - It never reached 0.2 in any cycle.
  - A fixed line on it is fragile because it sits on the plateau. On Begonia 10-27, 0.45 fires on day 6.1
    (scale 0.65) but 0.40 fires on day 8.4 (scale 0.37). On 11-05, 0.40 fires on day 5.5 (scale 0.64).
  - The Alocasia reaches 0.40 only on 10-30.
- **What that means (inferred):**
  - The R/C rate is a gauge of how hard the plant is drinking against its early speed. That suits the history tab.
  - Today's 20 % line does not carry over to it.
  - A WATER NOW trigger built on it would need a plateau rule, the value (water left), or the C rate's sharper knee.
    Not decided.
- **Caveats:**
  - The scale ratio is interpolated between weighings.
  - Alocasia 10-19 has a weighing bump at days 6-8. The 10-30 scale points cross a long weighing gap.

### Does it help WATER NOW? Candidate rules over both seasons (December 15; offline, in-sample)

Every rule must hold 12 h. Water left is the temperature-corrected R/C curve with the Begonia's span of 4.25.
Scale water-use ratio at each fire is in brackets.

| Cycle | Today's rule | + hold: water left ≤25 % | + hold ≤40 % | Value alone ≤10 % | Water left when watered |
|---|---|---|---|---|---|
| Begonia 10-18 | d7.0 | d7.0 | d7.0 | d8.0 | -3 % |
| Begonia 10-27 | d7.0 (0.48) | d7.0 (0.48) | d7.0 (0.48) | d7.6 (0.43) | -4 % |
| Begonia 11-05 | d6.8 (0.40) | d6.8 (0.40) | d6.8 (0.40) | d7.6 (0.40) | -1 % |
| Begonia 11-14 | none | none | none | none | 33 % |
| Alocasia 10-10, 10-19, 11-10, 11-15 | none | none | none | none | 56, 44, 45, 65 % |
| Alocasia 10-30 | d10.0 (0.91) | **blocked** | d10.0 (0.91) | none | 37 % |

- At 25 %, the hold changes nothing for the healthy Begonia. It blocks the one Alocasia alert, which came while
  the plant still drank at 0.91 of its early speed with about 40 % water left.
- With the hold, the Alocasia gets no WATER NOW all season and rests on the 14-day backstop.
- The value alone fires 0.6-1 day later than today's rule in the Begonia.
- Only 4 real alerts. The span and the hold level are fitted on these pots.

## Built, December 15: the C rate triggers, the R/C water left holds

Sam approved this on December 15: "So the core signal comes from the C rate and the water left check comes
from R/C now?" Yes. He chose the card to show **water left** at all times, and the per-plant line to be
**built now**, settable from both paths.

**The rule, per hour:**
- **Trigger:** unchanged. The C-rate slope rule (rate over 48 h, reference from 84 h, holds 12 h), with LEVEL
  per plant. It is the card's `moisture.waterLine` percent, default 20, clamped to 5-60.
- **Hold:** WATER NOW also needs water left ≤ 25 % (the latest value in the measurement period). With no water
  left (no Rsoil or tip temperature) the slope rule alone decides. The 14-day backstop and OVERDUE are unchanged.
- **Water left:**
  - y = ln(Rsoil / soil C) + 0.012 × (tip − 20).
  - Wet floor: the lowest median of 24 in-soil values since the period began (it resets after air).
  - Water left = 100 × (1 − (6 h median of y − floor) / 4.25).
- **Steps:**
  - A step starts when y moves ≥ 0.10 in an hour. It is judged from the hour before to the hour after,
    with R·C: wetter is kept; a depth change or a disturbed contact is spliced out.
  - The onset hour, and the hour after a classified step, are left out of the curve.
  - This is causal. The plotted version looked one hour ahead and kept onset hours that classified as
    nothing; the built version leaves every onset hour out. Nothing changed in these records.
- **Card:** while OK, the percent is water left clamped to 1-100 %, so 0 % only ever means WATER NOW. With no
  water left it is the old slope percent. LEARNING, NOT IN SOIL and UNCERTAIN are unchanged.

**On the season** (`msv4_slope_rule.py`, the reference):

| | Begonia (sensor 11) | Alocasia (sensor 10) |
|---|---|---|
| WATER NOW, old rule | 10-25 03:00, 11-03 02:00, 11-12 00:00 | 11-09 03:00 |
| WATER NOW, new rule | the same three (water left 19, 14, 15 %) | none: held (about 40 % left) |
| Water left when Sam watered | 94 (first), −3, −4, −1 % | 96 (first), 56, 44, 37, 45 % |

- Steps found:
  - Begonia: insertion depth 10-14, contact 10-15/10-16 (settling), four waterings, the 11-10 00:00 handling
    (contact).
  - Alocasia: five waterings.
  - Sensor 14: the 12-07 pull (depth), the 12-11 rise (wetter), the 12-13 knock (contact).
- **Now (12-15 00:00):**
  - Sensor 14's card would read **66 %** (100 % under the old rule: its reference does not exist yet).
  - Sensors 10/11 read 97 % left.
  - Sensor 12 is learning.

**Where it lives (all three paths match hour by hour):**
- **Reference:** `MSV4/research/common/msv4_slope_rule.py` (`water_left_hourly`, `level_of`, `slope_hourly(level=,
  use_left=)`). `--export-parity` now writes water left, the step events and a 35 % line into every
  `slope-*.json` fixture.
- **Cloud:**
  - `receiver-snapshot/slope.ts`: `waterLeftHourly`, `levelOf`, `parseWaterLines`; the verbose row adds
    `slopeWaterLeft` and `slopeLevel`.
  - `index.ts` reads the receiver's `lines` query value.
  - `slope.test.ts`: 44/44, and all cloud tests 131/131.
- **Receiver:**
  - `SlopeRule.h` (`waterLeftHourly`, `levelOf`) and `SlopeLocal.h` (reads the card's line).
  - The sketch caches `moisture.waterLine` per sensor and sends `&lines=` with the autocal pull.
  - The card editor in `MobileAppPage.h` sets the line.
  - `verify_slope_rule_cpp.mjs` and `verify_slope_local.mjs` pass; it compiles at 76 % (`water-left-v1`).
- **Both paths read the same setting:** the line lives in the receiver's card config. The local rule reads it
  directly; the cloud gets it with every pull. Nothing new is stored in the database.
- The analysis scripts that reproduce the rule as it was (`msv4_pot_memory_test.py`, the card line in
  `msv4_new_history_curve_plot.py`) call `use_left=False`.

**Not done:**
- The cloud function is not deployed and no receiver is flashed. Both need Sam's go.
- The water-left curve and the R/C rate are not on the history tab yet.
- SPAN 4.25 and the 25 % hold are fitted on these two pots.

## Also waiting (separate from this)

- **NOT IN SOIL wording:** built and tested, not live. The cloud function and dashboard (`app.v26.js`) need Sam's
  OK to deploy. The display also needs a receiver flash, which is on hold with quiet hours and the water blink.
- **Dugtrio test:** no starting watering (decided December 14). Cycle 1 is the drydown from the setup, read from
  telemetry while Sam is away (about December 15-25). Final weight and skewer check on his return.
- **Live drying-rate chart on the web dashboard:** offered, not decided. For now it is a picture made on the PC:
  `python MSV4/research/watering/msv4_drying_rate_plot.py --sensor 14` (fetch the sensor's history first).
- **Board 5 (sensor 14):** its rule line starts December 15 at 6 AM, and WATER NOW is expected around December 18.
  Do not push the blade deeper mid-cycle: a rise reads as a watering and restarts it.
- Nothing from December 13-14 is committed.

## Open question (December 15, night): the global span

Deploy is on hold while Sam thinks this over; nothing is chosen.

The span (4.25) is the Begonia's. It also sets the hold: water left ≤ H % means the curve rose ≥ (1 − H/100) × 4.25. The only
support beyond his watering habit is the Begonia's scale: at his waterings it drank at 37-40 % of its early rate.

Hold threshold on the season (`msv4_slope_rule.py`, `HOLD_LEFT`):

| Hold at | Begonia (3 alerts) | Alocasia 11-09 (39 % left) | Rise needed |
|---|---|---|---|
| 25 % (built) | kept | blocked | 3.19 |
| 30 % | kept | blocked | 2.98 |
| 35 % | kept | blocked | 2.76 |
| 40 % and up | kept | fires | ≤ 2.55 (same as no hold) |

Options raised:
- hold at 35 %;
- a time limit on the hold (fire anyway after ~48 h at the line);
- self-scaling per cycle (0 % = R/C at the last watering, which brings back habit anchoring);
- ship the water-left card display only, and add the hold after the Dugtrio and sensor 14 cycles.

## Outside review (December 15): keep the watering clock through a depth step (BUILT, not deployed or flashed)

An outside reviewer read `MSV4_WATER_NOW_REVIEW_PROMPT_2026-12-15.md`. Its results are recorded at the end of that
file, and its scripts are `msv4_depth_reset_replay.py` and `msv4_resistance_veto_replay.py`. Nothing live was changed.

**The candidate.** The built rule already labels a wetward step "depth" when R·C stays within ±0.04 in ln. That
label is used only to splice the water-left curve; the C-rate clock still restarts as if the probe had been
watered. The candidate keeps the watering time when an apparent watering coincides (within one hour) with a depth
label. It then divides the later soil C by the step's gain, anchored at the last value before the step.

**Re-run here (default mode), with the same numbers as the reviewer's:**
- Recorded waterings: 9 of 9 kept, 0 card hours changed.
- 48 simulated clean pushes: all 48 false restarts prevented. 18 Begonia alerts were due. The built rule loses
  all 18, and the candidate recovers 18 of 18 within ±2 h.
- 24 pushes built from the December 7 pull run in reverse: all 24 prevented, 9 of 9 due alerts recovered, timing
  22 h early to 36 h late (median 1 h early).
- R·C off by 3 % at the push: 29 of 36 recovered. Off by 8 %: 0 of 36. That is past the classifier's ±0.04 band,
  so the push restarts the clock exactly as today.

**Caveats:**
- **The `--settle` option is worse:** 9 h early to 42 h late on clean pushes. The reviewer's numbers are from the
  default mode.
- **Every recovered alert is a Begonia alert.** The built hold blocks the Alocasia's one alert, so its 26 cases
  only test the false restarts.
- **All pushes are simulated.** A real push moves the tip into wetter, deeper soil, which may lower R·C and get
  labelled "wetter" (still a restart). One measured push without water, late in a cycle, would settle it.
  Owed on the maintainer's return; not while he is away.
- **A small watering with a depth signature would be silently ignored.** That is the overwatering-safe direction,
  but untested. None of the nine recorded waterings, including the Alocasia's small 10-30 watering, was labelled
  depth.
- **Python only.** Going live needs `slope.ts` and `SlopeRule.h`/`SlopeLocal.h` together with the parity tests,
  per the both-paths requirement.

**Also from the review:**
- A span-free check (C ratio ≤ half the R ratio) did worse than the built hold: 13 of 30 wet Alocasia stalls
  against 3 of 30.
- An R-rate veto cannot keep the Begonia alerts and block the Alocasia one: R fraction 0.41-0.43 against 0.34-0.37.
- The remaining 3 of 30 cases with the built hold all come from the 14-day backstop, with 46 % water left. That
  supports the CHECK SOIL wording for the backstop.

**Built December 15 (maintainer: "lets test on the real data and then build this fix into both parts"):**
- **Real records first** (`python MSV4/research/watering/msv4_depth_clock_real_test.py`):
  - Sensors 10, 11, 12 and 14, full histories to 12-15, both the raw caches and the cloud-style rows.
  - Result: 0 waterings dropped and 0 card hours changed.
  - The only real wetward depth step on record is the Begonia probe's insertion settling (10-14 14:00). The model
    never took it as a watering, so the real records show the fix does no harm but cannot show the benefit.
  - The benefit rests on the simulated pushes.
- **Reference:** `msv4_slope_rule.keep_clock_through_depth`, used by `slope_hourly(depth_clock=True)` (the
  default). `depth_clock=False` reproduces water-left-v1.
  - It is identical to the reviewer's `undo_depth_resets` (default mode) on 50 records: the real Begonia and
    Alocasia, plus clean and reversed-pull pushes.
- **Cloud:** `slope.ts` `keepClockThroughDepth`, with `slopeHourly(..., depthClock = true)`.
- **Receiver:** `SlopeRule.h` `keepClockThroughDepth`, with `SlopeParams.depthClock = true`. `SlopeLocal.h` uses
  the defaults. Build tag `2026-12-15 depth-clock-v1`, which compiles at 76 %.
- **New parity fixtures:** `depth-push-s11-10-31-16` and `depth-pull-reversed-s11-10-31-16`, exported by
  `msv4_watering_model.py --export-parity`.
  - Both put the push 100 h into the Begonia's 10-27 cycle.
  - Water-left-v1 loses its 11-03 02:00 WATER NOW. The fix fires at 11-02 23:00 (clean push) and 11-02 15:00
    (reversed pull).
  - `slope.test.ts` asserts both directions.
  - The existing 28 fixtures are byte-identical. Sensor 14's fixture is now frozen at its 12-08 export, so a
    fresh cache does not rebuild it.
- **Tests:** cloud 137/137; `verify_slope_rule_cpp.mjs` 14 records + 48 disturbed copies;
  `verify_slope_local.mjs` passes.
- **Known behaviour:** the depth label needs the hour after the step. For the hour of the push itself, the card
  can read as a fresh cycle until the next hour re-judges the whole record.
- **Not done:** the cloud function is not deployed and no receiver is flashed. That waits on the open span/hold
  decision, which ships in the same deploy. The local-only check on a real receiver is still owed after flashing.

**LIVE December 15 ~12:54 PST (maintainer: "Yeah lets do that, i want to see this new mositeure value at the top of
the history tab"):** receiver-snapshot v48 and plant-dashboard v21 deployed. The main receiver was flashed with
`water-left-history-v1` (this rule, plus a water-left chart at the top of the History tab). The global span 4.25
and the 25 % hold went live as built: his go-ahead settled the open span question for now.
- Sensor 14's card went from 88 % (slope) to 63.7 % (water left).
- Build two is not updated.
- The local-only check on a real receiver is still owed.

## Step-scaled water left (December 15, offline, not built)

Maintainer: "Can we just take the reference at the watering step? I feel like that makes way more sense for R/C".
Test: `python MSV4/research/watering/msv4_step_span_test.py`.

- **Span per watering:** y just before the step (median of 6 in-soil hours) minus the new wet floor. 0 % means back
  where the soil was when it was watered.
- **Measured spans:**
  - Begonia: 4.08, 3.84, 3.86, 4.16.
  - Alocasia: 2.34, 1.78, 1.25 (the small watering), 1.80, 1.88.
  - Sensor 14 (12-11): 3.87.
- **Begonia:** almost unchanged. Alerts at step 15, 18 and 17 % (built 19, 15, 16 %). Before its waterings, −7 to −1 %.
- **Alocasia:** the step spans are half the global span, because it was watered while still wet.
  - At its next waterings it reads 18, −27, −22, 18 % (built 57, 46, 39, 47 %).
  - The 11-09 C-rate alert reads −15 % (built 41 %), so a 25 % hold no longer blocks it.
  - The hold's overwatering protection goes, because the scale is anchored to the owner's watering level.
- **Sensor 14, now:** 39 % (built 63 %).

## The wet floor follows the curve (December 15, BUILT and deployed)

The History chart showed sensor 14 at 163 % for about 10 h after its 12-11 watering. The 100 % mark (wet floor) was
the lowest median of the last 24 in-soil values, while the curve is the 6 h median. After a watering wetter than
anything before in the segment, the curve moves within ~3 h and the floor takes ~12 h. The card clamps to 100, and
the hold only looks at 25 % and below, so no decision was affected.

The maintainer chose "24 h floor + follows curve": the floor is also lowered to the shown 6 h median whenever the
curve is wetter than it, so the curve reads 100 % right after such a watering. Offline comparison
(`MSV4/research/watering/msv4_floor_window_test.py`, plot `data/sensor_logs/latest/water_left_floor_6h_vs_24h.png`):

| Record | Floor | Hours over 100 % | Peak | Reads lower than before, once settled | WATER NOW starts |
|---|---|---|---|---|---|
| Begonia season | 24 h (before) | 12 | 191 % | | 10-25 03:00, 11-03 02:00, 11-12 00:00 |
| | 6 h | 2 | 148 % | 1.3 points | same |
| | 24 h + follows curve (built) | 0 | 100 % | 1.5 points | same |
| Alocasia season | 24 h (before) | 18 | 155 % | | none |
| | 24 h + follows curve (built) | 0 | 100 % | 5.8 points | none |
| Sensor 14, now | 24 h (before) | 25 | 165 % | | none |
| | 24 h + follows curve (built) | 0 | 100 % | 1.2 points, up to 8.8 | none |

A pure 6 h floor still overshoots for 1-2 h: the step hours are left out of the curve, so its 6 h window holds only
the new wet values while the floor's last 6 values still reach back before the watering.

Built in all three copies: `msv4_slope_rule.py` (`FLOOR_TRACKS_SHOWN`, default on; off reproduces the earlier
curve), `slope.ts` `waterLeftHourly`, `SlopeRule.h` `waterLeftHourly`. Slope fixtures regenerated (water-balance
fixtures byte-identical). Default-line WATER NOW state unchanged in every fixture except the synthetic
`slope-sweep-s11-watering-like-rise-10-27-14---2-h-`, where two alerts start 5 h and 11 h earlier (water left
~1.5 points lower crosses 25 % sooner). Real records: alert times unchanged.

Same day, History chart: a "days" row under the water-left chart, one tick per whole day after each cycle mark
(1d, 2d, ...), counting again at the next watering. `plant-dashboard` `cycleMarks` now also returns the last mark
before the requested range, so a short range still counts from that watering; the page draws no line for it.

## One scale per pot on the History chart, and a settling window for the floor (December 15, BUILT and deployed)

Maintainer: "this makes the plot super confusing when the bounds are discontinous across waterings" and "we do have
to be careful with the inital transient from getting a measurement the moment watering is happening tho because it
can look like the probe is fully in water rather than in soil and water at that moment".

**One scale per pot (History drawing only, `plant-dashboard` `waterLeftHistory`).** Every hour of a segment is drawn
against that segment's latest floor: `left - 100 * (floor_then - floor_latest) / SPAN`. The last point is the card's
number; rule decisions stay causal. On every record the floor dropped once, at the first watering after insertion
(`MSV4/research/watering/msv4_rebased_history_test.py`, `data/sensor_logs/latest/water_left_rebased.png`). Before that watering,
as drawn before vs one scale: Begonia 95 % vs 4 %, Alocasia 96 % vs 42 %, sensor 14 69 % vs 5 %. On one scale the
Begonia was watered at -5 to +4 % every time.

**Settling window (all three copies, `SETTLE_H` 6).** Hourly y after the 10 recorded waterings, wetter than at +12 h,
in points of water left: hour 1: 1-16, hour 3: 1-10, hour 6: 1-5, hour 9: 0-3, hour 12: 0; a smooth decay like
drainage, not a one-hour spike. The floor (both the 24-value median and the follow-the-curve step) now ignores the
first 6 h after a wetter step; those hours are drawn and can read a little over 100 %. Sweep (WATER NOW start hours
identical for 0/3/6/9/12 h on all three records):

| Settle | Sensor 14 now | Sensor 14 peak | Alocasia before waterings | Begonia before waterings |
|---|---|---|---|---|
| 0 h | 54.6 % | 100 % | 33-51 % | -5 to 4 % |
| 6 h (built) | 57.3 % | 103 % | 36-54 % | -4 to 4 % |
| 12 h | 62.3 % | 108 % | 39-57 % | -3 to 5 % |

Fixtures regenerated (slope fixtures now also carry `floors`); water-balance fixtures unchanged; default-line state
unchanged in every fixture except 3 hours of the synthetic `slope-sweep-s11-watering-like-rise-10-27-14---2-h-`.
Tests: cloud 142/142, `verify_slope_rule_cpp.mjs` and `verify_slope_local.mjs` pass. Cloud receiver-snapshot and
plant-dashboard redeployed; main receiver `settle-floor-v1`.

**Stray hours left out of the History chart (same day).** Sensor 10 drew two lone points on 12-12 (45 % at 14:00,
-63 % at 20:00), single soil-like hours while the probe was on the bench between the Alocasia and the Dugtrio pot.
The model held them as "paused (return)" (soil again, same pot not yet known) and they still belonged to the
Alocasia segment, so they were drawn against its floor. `waterLeftHistory` now leaves "paused (return)" hours out, as
`dryingHistory` already did (drawing only; the rule is unchanged). Test on real rows:
`plant-dashboard/fixtures/water-left-stray-s10-12-12.json`; it fails without the change. After the deploy the live
cloud returns no lone points for sensors 10, 11, 12. Sensor 14 keeps one lone point at 12-05 10:00 (36 %): a real
reading on the line's level, alone because the next 4 h were paused as sun-heated.
