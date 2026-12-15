# Review request: the WATER NOW signal for a soil-moisture probe

You are reviewing the open problems in how a plant-moisture system decides to tell its user "WATER NOW". Many
approaches have already been tested on real records, and the problems below are still open. I want new ideas, or
sharper versions of ideas already raised, that could solve one or more of them. Each idea must be something I can
test offline on the records I already have.

Everything below is self-contained. Numbers marked **measured** come from real telemetry or a kitchen scale.
Numbers marked **inferred** are interpretations. Treat the inferred ones as open to challenge.

## The system

- **Probe (MSV4).** A sealed PCB blade pushed into potting soil. Every 10 minutes it fits an impedance sweep and
  reports:
  - Rsoil: soil resistance, kohm.
  - Cm: capacitance through the blade's solder-mask coating, which tracks contact.
  - Cd: direct capacitance. Each board's own Cd in air is stored.
  - Tip temperature, from an NTC at the blade tip.
- **Soil C.** A derived soil capacitance, Cx·(1 + Cx/Cm) with Cx = Cd − Cd(air). It is the main moisture channel
  today.
- **Data handling.** Everything is reduced to hourly medians.
- **Where the rule runs.** A display receiver (ESP32-S3) runs the rule on its own, with no internet, from 30 days
  of hourly history for up to 8 probes. A cloud function runs the same rule for the web dashboard. **Both must give
  the same answer hour by hour**, so any rule must be cheap, causal (only past hours) and portable to C++.
- **The only interface is the display card.** The user waters by hand. The system never learns that a watering
  happened except from the probe's own signals.

## Data available

- **Begonia (one probe).** Four autumn cycles started between Oct 18 and Nov 14. Two have scale coverage.
  The scale measured whole-pot mass loss. The share due to transpiration versus evaporation was not measured.
- **Alocasia (another probe).** Five cycles. It was overwatered all season (the owner says so), so its waterings
  are not a healthy target.
- **A third probe.** In a Begonia since Dec 11, with one deliberate half pull-out (Dec 7) and one accidental knock
  (Dec 13) on record.
- **"Dugtrio" pot (running now).** Three probes in one bare-soil pot, tips at 7, 5 and 3 cm, started Dec 13 with
  no watering since. At 1.7 days all three depths dry together, with no drying front yet.
- **No fertilized watering has ever been measured on this probe.**

## The rule today (live)

**Slope rule, on soil C:**
1. The reference drying speed is the 48 h change of the 24 h median, taken at 84 h (3.5 days) after a watering.
2. Each hour the current speed is divided by that reference.
3. If the ratio stays at or below 20 % for 12 h, the card shows WATER NOW. It shows OVERDUE 48 h later.
4. Backstop: WATER NOW at 14 days regardless.
5. A fast rise in the signal is treated as a watering and restarts the cycle.
6. Hours in air end the cycle. A probe put back into a pot reads LEARNING, which can still reach WATER NOW through
   a slope measured from the insertion or through the backstop.

The 20 % line was picked by hand, not fitted.

## Built but not deployed: a "water left" hold

- y = ln(Rsoil / soil C) + 0.012 × (tip °C − 20). The 1.2 %/°C is a season-wide fit on the two pots.
- The wet floor is the lowest 24 h median of y since the probe went into soil.
- Water left = 100 × (1 − (6 h median of y − floor) / SPAN), with SPAN = 4.25. That is the median rise at which
  the healthy Begonia was watered.
- WATER NOW now also needs water left ≤ 25 %, which is a rise of 3.19 or more.
- Fast steps in y (≥ 0.10 in an hour) are classified using R·C:
  - wetter soil is kept;
  - a depth change (R·C steady) is spliced out;
  - lost contact (R·C jumps up) is spliced out.

The thresholds for that classification were set while looking at the same events (in-sample).

## Measured facts to build on

1. **Depth cancels in R·C.** The three Dugtrio probes read soil C of 45, 27 and 20 pF, but R·C of 0.082, 0.084
   and 0.080 µs. R scales by about 1/k and C by about k with the wetted length. A clean half pull-out on another
   probe changed R ×1.6–1.75 and C ×0.56–0.60, but not R·C.
2. **A knock does not cancel.** One accidental knock moved R·C +25 % within the hour (soil C ×0.85, R ×1.47).
   Inferred: an air gap.
3. **R·C is a poor moisture value.** R and C move in opposite directions in drying as well. Signal-to-wobble
   ratio (drying change ÷ hourly wobble, raw / temperature-corrected):

   | Pot | ln R | −ln C | ln R/C | ln R·C |
   |---|---|---|---|---|
   | Begonia | 118 / 163 | 122 / 158 | 125 / 172 | 41 / 50 |
   | Alocasia | 58 / 87 | 65 / 91 | 62 / 93 | 33 / 42 |

   Temperature coefficients:

   | | ln R | −ln C | ln(R/C) | ln(R·C) |
   |---|---|---|---|---|
   | %/°C | −0.71 to −0.78 | −0.45 to −0.48 | −1.17 to −1.22 | −0.36 to −0.40 |
4. **The C-rate has a sharp knee in the Begonia.**
   - Every full cycle bends at day 4.8–5.9, at a ratio of 19–24 %. After the bend the fall is 12–21× slower.
   - From the knee on, the probe's gain (pF per gram of pot water) holds within ±10 %. Before it, the gain falls
     3×.
   - The scale shows no knee in the pot's mass-loss rate.
   - Inferred: a water film at the probe drains first, then the probe sees bulk soil.
   - The Alocasia showed a knee once in five cycles. Its gain never settles.
5. **A two-line knee detector** (second line ≥ 4× flatter, fit removes ≥ 90 % of the one-line error, ≥ 24 h of
   second line) lands within 0.15 day of the scale-confirmed settle day. It only knows 0.9–1.5 days later and never
   fires on the Alocasia. There are only two scale-confirmed knees.
6. **The rate on R/C tracks the scale's mass-loss ratio about 2× better than the rate on C.** Median gap 0.15 vs
   0.27; ln R alone gives 0.13. But it plateaus at 0.35–0.45, close to the measured scale ratio (0.36–0.40 at the
   Begonia's waterings), and never reaches 0.2.
7. **When the owner watered:**
   - C-rate ratio: Begonia 13–15 % (31 % once, early); Alocasia 26–72 %.
   - Water left: Begonia −3, −4, −1 %; Alocasia 56, 44, 37, 45 %.
8. **Each pot has its own repeatable curve of drying speed against R·C, and pots differ 2×.**
   - Same-pot check at 72–84 h after a probe returns: measured ÷ remembered speed is 0.65–1.41 (Begonia) and
     0.41–1.89 (Alocasia).
   - Moves read 0.18–0.68 or 2.3–5.4. The pass band is ×0.7–1.43, so the margin is 0.68 against 0.70.
9. **Early drying speed repeats** within about 4 % in the Alocasia, excluding one small-watering cycle, and within
   about 35 % in the Begonia.
10. **Fertilizer, in a cup of constant water:** soil C rose ×1.61, ×2.06 and ×3.25 with salt; Rsoil fell to 40, 35
    and 34 %; Cm + Cd stayed flat. Soil C is the most salt-sensitive channel.
11. **Daily sun.** Around noon, sun heats the shelf and the tip warms 4–7 °C over a few hours.

## The open problems

1. **The global SPAN (4.25) sets the hold, and it comes from one pot.**
   - Holds at 25, 30 and 35 % all keep the Begonia's 3 alerts and block the Alocasia's one alert, which had 39 %
     water left, drinking at 91 % of its early speed. At 40 % or above the hold does nothing.
   - Options raised:
     - hold at 35 %;
     - fire anyway after ~48 h held at the line;
     - per-cycle self-scaling (0 % = y at the last watering), which brings back the owner's habit as the anchor;
     - ship the display only and add the hold later.
   - How can the span or hold be set per pot without user input and without learning the owner's watering
     habit?
2. **There is no ground truth for when a plant needs water.** At the Begonia's weighed waterings, the pot's
   mass-loss rate fell to 0.36–0.40 of its early rate. What is a defensible trigger definition?
3. **Charging or moving a probe loses the cycle.** A probe put back into a nearly dry pot has missed the early
   drying, so it has no reference. In simulation, 237 of 255 same-pot returns that needed water gave no alert.
   - A pot memory (the remembered early speed) restores most of them.
   - It gives 15 false alerts out of 45 when the probe moves from a fast pot to a slow one.
   - The R·C curve check fixes that, but with a 0.68 vs 0.70 margin.
   - Renaming the card is a hard reset, but a move nobody renamed must still be caught.
4. **A blade pushed deeper mid-cycle reads as a watering.** It restarts the cycle, and no alert comes before the
   next real watering. Downward knocks are handled.
5. **Fertilizer.** It lifts soil C, which slows the C rate, and lowers R. A +25 % lift blocks the one Alocasia
   alert. No fertilized MSV4 watering has been measured.
6. **Small or partial waterings.** A watering that does not fully re-wet the soil sets a wet floor that is too
   dry. As a pot's first watering, it blocks the first alert at every hold setting tried.
7. **Slow spells.** Cool or humid days slow drying with wet soil. Simulated 3-day stalls made today's rule alert
   with soil above 40 % of its wettest level in 20 of 30 Alocasia cases.
8. **Latency.** The card reads flat 100 % for 3.5 days while the reference is built. The knee detector lags
   1–1.5 days. The 14-day backstop was picked, not measured.
9. **Overfitting.** There are only 4 real alerts and 2 scale-confirmed knees, and most thresholds were tuned on
   them.
10. **Temperature.** One global coefficient for every probe and pot, and noon sun steps of 4–7 °C. Is there a
    better correction, for example lag-aware or learned per probe causally?

## Constraints

- **No user input beyond looking at the display.** No "I watered" or "fertilized" buttons, no feedback taps. The
  only exceptions are renaming the card when moving pots, and a per-plant line setting with a default that must
  work untouched.
- **Overwatering is the bigger risk.** A late alert is better than an early one.
- **The rule runs on an ESP32** from hourly medians, with ≤ 30 days of history per probe. It must be deterministic
  and match the cloud copy exactly.
- **Probes are sealed.** Firmware can be updated over the air but not easily. Prefer host-side (receiver or cloud)
  solutions.
- **Already tried and failed, so do not re-propose without a new twist:**
  - Extracting the bulk slope from the film phase with an exponential + linear fit: the time constant pins at its
    bound, and the slope comes out −10 to +8 pF/day against a true value of 0.93.
  - Level continuity on return as a same-pot test: the ranges overlap.
  - The remembered wettest level as a pot ID: pots differ 2× in pF.
  - A flattening detector for the knee: it fires on the Alocasia.
  - Learning the threshold from past alerts: no better than a fixed line.
  - R·C as the moisture value.
  - Cm + Cd as the moisture value: it drifts upward for days with no watering.

## A resistance veto tested on December 15

Keep the C trigger, then withhold WATER NOW while the 48 h change in the 24 h median of ln R exceeds half its
change at 84 h. Recheck hourly and keep the 14-day backstop. The replay used nine recorded cycles plus
54 simulated 72 h slow spells.

- **Recorded:** At the three Begonia alerts, the R-rate fractions were 0.406, 0.407 and 0.426. At the
  Alocasia alert the fraction was even lower (0.343 at the raw-cache alert hour, 0.370 at the cloud-style
  hourly replay's alert hour), while the interpolated scale ratio was 0.911. A single upper limit
  on R rate cannot preserve those three alert times and block that Alocasia alert. The built 25% hold
  achieved both on these records.
- **Simulated:** On cloud-style inputs, first alerts above 40% of the pot's wettest measured C occurred
  in 23/30 Alocasia stalls for the live rule, 23/30 for the R veto and 3/30 for the built hold.
  For the Begonia the counts were 2/24, 2/24 and 0/24. This 40% cutoff is a replay score on C.
  It does not label plant stress. All three remaining Alocasia cases came from the same October 19
  cycle stretched at different hours. Each fired at 336 h with the built water-left index still at 46%.
  The unconditional backstop caused them. Changing the 25% hold threshold alone cannot prevent them.

## Follow-up replays on the watering clock and the global span

- **Use the depth label for the watering clock as well as the hold.** When an apparent watering coincides
  (within one hourly bucket) with the existing classifier's wetward depth step, keep the old watering time.
  Estimate the capacitance gain from the post/pre soil-C ratio, divide subsequent C changes by this gain,
  and anchor the corrected series at the last pre-step value. The raw channels still drive the event detector
  and the existing hold. On the nine original autumn waterings this changed zero hourly card states.
  In 48 simulated clean pushes it prevented all 48 false resets. Among those cases, 18 had an undisturbed
  Begonia alert to recover: the built rule lost all 18 and the change restored all 18 within ±2 h.
  A second simulation inverted the **actual six hourly channel changes** of sensor 14's December 7 half-pull
  and applied that profile at 24 places in the autumn records. It prevented all 24 resets and recovered
  9/9 due alerts (median 1 h early, extremes 22 h early and 36 h late). Each recovered alert was also checked
  with the replay truncated at the alert and one hour earlier. These are simulated pushes, not 24 handling
  experiments. For a synthetic 3% mismatch in R·C, recovery fell to 29/36 due alerts across the two directions.
  A small real watering with this same signature remains an open false-suppression risk.
- **Span-free check tested.** At a live candidate, compare the current C rate and ln R rate, each divided by
  its own cycle reference. Require positive R drying and a C ratio from zero to half the R ratio. This keeps
  all three original Begonia alert times and cuts the above-40%-C Alocasia cases from 23/30 to 13/30 on
  cloud-style inputs. It still allows the recorded Alocasia alert on those inputs, though it blocks it on
  raw-cache inputs. The built hold performs better on this comparison. The global-span question remains open.

## What I want back

For each idea (3–8 ideas, best first):
1. **Which problems it addresses,** by number.
2. **The mechanism,** in a few sentences, with the signal and arithmetic precise enough to implement.
3. **Why it should work,** pointing at the measured facts above. Say which parts are your inference.
4. **An offline test** on the records described: what to compute, and what result would confirm or kill it.
5. **Failure modes and cost:** what it breaks, and how many extra parameters it adds.

Then list any measured fact above that you think is being misread, and say why. Skip general advice and
"collect more data" unless you name the single most valuable measurement and what it would decide.
