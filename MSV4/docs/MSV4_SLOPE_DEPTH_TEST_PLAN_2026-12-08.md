# Slope rule: depth and condition test (plan, 2026-12-08, revised for 3 probes)

**Question.** Does the slope rule's fire time move with insertion depth (the PCB marks), and does it
fire at the same soil state when conditions change? The rule is signal-size agnostic by design
(maintainer, 2026-12-08). Depth can only calibrate it through which soil the blade averages. Nothing
has measured that yet.

**Constraints (maintainer, 2026-12-08).**
- No more probes in the Alocasia.
- Two of the five boards go to the parents during the test window, so **3 probes** are available.
- Three identical pots and one batch of soil are available. There are no matching plants, so the
  depth pot is **bare soil**. The pothos is the planted check.

**Rule under test** (`MSV4/research/watering/msv4_slope_rule_replay.py`): soil capacitance drying rate relative
to its rate 84 h after the watering; fires at ≤ 0.3 (also scored at 0.5 and 0.2) held 12 h; every rise
restarts it. It runs offline only; the receivers do not show it.

**Analysis** (`MSV4/research/watering/msv4_depth_test.py`; `--self-test` reproduces the Begonia record's
d6.0 / 1131 g and d5.3 / 1127 g). For every probe and cycle it gives the fire day, the pot weight then,
and the skewer dry depth next to that probe then.

## The Dugtrio test: as built, 2026-12-13 (replaces the layout below)

The maintainer named this run the **Dugtrio test**.

All three sealed probes share one glazed ceramic pot of bare soil, 12.5 cm deep and 13 cm in diameter.
There is no pothos probe this round. The plan is to rotate the boards through the three depths, one step per cycle.

| Board | Sensor | Tip below the soil surface |
|---|---|---|
| 1 | 10 | about 7 cm |
| 2 | 11 | 5 cm |
| 3 | 12 | 3 cm |

The first watering is a small one on 2026-12-14, to start the cycle. If the rule does not register it,
the start is set by hand in the offline analysis.

Pot 1090 g empty, 1925 g with dry soil, 2319 g with moist soil, 2376 g with the
three probes in. The pot has a drain hole. Current state and times:
`slope_depth_test` in `MSV3/fleet.json`.

![Three sealed MSV4 probes in the depth test pot](images/MSV4_depth_test_pot_2026-12-13.jpg)

## Layout

| Pot | Probes | Role |
|---|---|---|
| **Bare pot** (one of the three identical pots) | 2: shallow mark + deep mark | depth pair: the core test |
| **Pothos** | 1: alternates shallow / deep between cycles | planted check |

- **The pair shares one pot and one watering.** Pot and weather are then the same for both depths,
  so their difference is depth (plus board, handled by the swap in cycle 2).
- **Bare soil dries only from the surface down.** That is the most direct test of whether the blade
  sees the layer it sits in. If shallow and deep do not separate here, depth cannot calibrate the rule.
- **The pothos asks whether it still holds with roots,** which pull water from every depth at once.
  It changes mark only at a watering; the maintainer accepts that a depth change moves the alert.
- **No pot-to-pot replicate.** Replication comes from repeating cycles instead. The two spare
  identical pots stay empty.
- **Bare-pot placement:** both blades at the same distance from the centre, on opposite sides, at
  least 6 cm apart, faces parallel. Label the holes (H1, H2) so the swap reuses them.

## Preparing the bare pot

1. **Pre-moisten the soil in a bucket** until it feels like a wrung-out sponge. Dry mix repels water,
   and the first pour would channel instead of wetting the pot evenly.
2. **Fill:** a known weight of soil, tap the pot 5 times, fill to a fixed height. Weigh and tell me.
3. **Air reference:** each probe powered at least 3 h with the blade clean, dry and in air, touching
   nothing. The cloud's soil capacitance needs it.
   - **No Cp work left (2026-12-12).** Boards 1-3 are sealed and carry their own Cp. Cp does not affect
     the result; see "Cp and the air reference" below.
   - **Cadence (updated 2026-12-12 evening):** every probe sends one fresh reading every 10 min and
     nothing in between.
4. **Insert** at the marks, firm the soil the same way around each, and photograph each mark at the
   soil line. Tell me the times.
   - The second insertion is also an interference check: I look for a step in the first probe.
5. **Pothos:** reset its probe to the shallow mark at least 4 h before watering 1.

## Cycles

**Watering 1** comes at least 12 h after the last insertion.
- Same tap water for every watering, no fertilizer.
- Weigh before. Pour a fixed volume evenly in a slow circle, not onto the blades. Empty the saucer
  after 30 min, then weigh again.

**When to water.**
- **Bare pot:** when its skewer dry layer has passed the deep mark, or on day 14, whichever comes first.
- **Pothos:** when its dry layer has passed its probe's mark by 1 cm, if it droops, or on day 14,
  whichever comes first.

You can see all of these yourself, and none depends on the rule. Each deep probe gets a chance to fire.

| Cycle | Bare pot | Pothos |
|---|---|---|
| 1: depth | board X in H1 (shallow), board Y in H2 (deep) | shallow |
| 2: crossover | swap boards: Y in H1 (shallow), X in H2 (deep) | deep |
| 3: drying speed | as in cycle 2, pot moved somewhere warmer or brighter, not direct midday sun | shallow |

**Every change of board or mark comes at least 4 h before that cycle's watering,** so the model sees
clean in-soil hours on both sides of the watering step.

Hours more than 6 °C above normal, or above 32 °C, are paused by the model. That is why cycle 3
avoids direct midday sun.

**If the pothos wilts,** water it and tell me. That cycle ends early and is still usable.

## What you record (tell me in chat; I write it into `MSV3/fleet.json` "slope_depth_test")

| What | When | How |
|---|---|---|
| Pot weight | morning and evening, roughly the same hours each day | same scale, saucer empty |
| Skewer dry depth | once a day, evening, next to each probe | see below |
| Each watering | as it happens | time, weight before, weight after draining |
| Any change | as it happens | board moved, mark changed, bumped, pot moved |

**Skewer check.** Use a bamboo skewer.
1. Push it straight down 3-4 cm from the blade, to the bottom of the pot.
2. Wait 10 s and pull it out.
3. Measure in mm from the soil line down to where moist soil starts clinging or the wood darkens.
   Use a fresh spot each day along a short arc.

That number is the ground truth for "dry at the blade's depth".

## Pass / fail, decided before the data

1. **Depth orders the rule in bare soil** if, in every bare-pot cycle, the shallow probe fires first,
   and deep minus shallow is more than 1 day. That is above the 0.7-day cycle-to-cycle spread the
   Begonia showed at one depth.
2. **Board differences are small** if the deep-minus-shallow gap keeps its sign and stays within ±50 %
   when the boards swap (cycle 1 vs 2).
3. **The rule detects a soil state** if, for each mark, the skewer dry depth at fire repeats within
   ±5 mm across cycles, including the warm cycle 3, and is deeper for the deep mark.
4. **It holds with roots** if the pothos fires later in its deep cycle than in its shallow cycles, and
   its skewer dry depth at fire for the shallow mark repeats within ±5 mm (cycles 1 and 3).

Reported alongside the pass/fail tests, not scored: at each pothos fire, the scale's water-use ratio
(`msv4_slope_vs_scale.py`'s measure: loss rate now / loss rate at the 84 h reference). In the Begonia
it was 0.41-0.53 at the probe's 0.2. It ties each mark to the literature's stress scale
(FAO-56 Ks, normalized transpiration). Record in `MSV4_WATERING_MODEL_TEST_2026-12-07.md`, "Slope
threshold: literature and scale". It needs the twice-daily weighings to cover 60 h before every fire.

**If test 1 fails,** depth does not calibrate the rule. **If 1-3 pass and 4 fails,** it works on bare
soil but roots change what the slowdown means.

## Duration

- **Each bare-pot cycle:** until the dry layer passes the deep mark, at most 14 days. Bare soil dries
  more slowly than a planted pot, and by how much is not known before cycle 1.
- **Whole test:** about 3-6 weeks.
- **Your time:** about 5 minutes a day.

## Still needed before day 0

1. The depths of the PCB marks, in mm.
2. The pots' inside height and diameter. The deep mark must leave soil below the blade, and the two
   blades need at least 6 cm between them.
3. Which 3 boards stay. If board 5 stays, it is already in the pothos.

## Cp and the air reference (2026-12-12)

**Measured.** Board 2's real sweeps of 2026-10-15 (3.3 kohm R15) were refitted with the right Cp
(8.74 pF) and with Cp 1 pF low and 1 pF high. Only Cd moved, by the same 1 pF in air and in soil.

| | Rsoil | Cm | Cd | Cd minus air | Soil capacitance |
|---|---:|---:|---:|---:|---:|
| Soil, Cp 7.74 pF | 9892 ohm | 34.21 pF | 24.74 pF | 10.025 pF | 12.963 pF |
| Soil, Cp 8.74 pF | 9892 ohm | 34.21 pF | 23.74 pF | 10.025 pF | 12.963 pF |
| Soil, Cp 9.74 pF | 9892 ohm | 34.21 pF | 22.74 pF | 10.025 pF | 12.963 pF |

So each probe needs its own Cd in air on its current boot, not a new Cp.

All three were updated on 2026-12-12 between 21:36 and 22:20 PST. The new build measures the open Cp at
each boot and reports it; it still computes with the built-in value.

| Sensor | Board | Build (read over DIS) | Built-in Cp | Cp measured at this boot | Cd in dry indoor air, first readings on this boot |
|---|---|---|---:|---:|---|
| 10 | 1 (module replaced 2026-12-09) | prod10-b1-2026-12-12, 262192 | 8.99 pF | 8.98 pF | 15.21-15.26 pF (2 readings) |
| 11 | 2 | prod10-b2-2026-12-12, 262192 | 8.92 pF | 8.94 pF | 15.06-15.25 pF (6 readings) |
| 12 | 3 | prod10-b3-2026-12-12, 262192 | 8.86 pF | 8.92 pF | 15.21-15.34 pF (3 readings) |

Those first readings were provisional. **Final, overnight in air on the desk, 2026-12-12 to 12-13:**

| Sensor | Readings | Window (PST) | Median Cd in air | Range | Tip |
|---|---:|---|---:|---:|---:|
| 10 | 64 | 22:30-09:00 | **15.20 pF** | 15.08-15.30 pF | 18.75-21.75 C |
| 11 | 69 | 21:40-09:00 | **15.13 pF** | 15.06-15.41 pF | 19.25-22.25 C |
| 12 | 67 | 22:04-09:04 | **15.22 pF** | 15.17-15.58 pF | 19.25-22.25 C |

They are in `AIR_BASELINES`, its copy in `MobileAppPage.h`, and the cloud's
`msv4_sensor_air_reference` (main receiver, written 2026-12-13 09:44 PST). Without a stored value the
cloud takes the start of each probe's record, which for sensors 10 and 11 is October data on other
resistors.

## Dugtrio pot, first 28 hours: R, C and R·C by depth (2026-12-15)

**Measured.** The data is receiver history, hourly (`msv4_watering_model.load_hours`), from 2026-12-13 19:00 to
12-14 23:00 PST. The pot was weighed at 2376 g and then 2348 g (28 g lost in 22 h, no watering).

| Time (PST) | R at 7/5/3 cm (kohm) | Soil C at 7/5/3 cm (pF) | R·C at 7/5/3 cm (µs) | Tip temperature |
|---|---|---|---|---|
| 12-13 21:00 | 1.74 / 2.94 / 3.85 | 44.6 / 26.5 / 19.6 | 0.078 / 0.078 / 0.075 | 18.4 C |
| 12-14 09:00 | 1.78 / 3.11 / 3.98 | 44.9 / 27.3 / 19.6 | 0.080 / 0.085 / 0.078 | 19.5 C |
| 12-14 13:00 | 1.70 / 3.00 / 3.83 | 46.9 / 27.6 / 20.5 | 0.080 / 0.083 / 0.078 | 23.6 C |
| 12-14 23:00 | 1.92 / 3.39 / 4.28 | 43.7 / 26.7 / 19.4 | 0.084 / 0.090 / 0.083 | 20.5 C |

- **Depth scales R and C together.**
  - R(3 cm)/R(7 cm) held at 2.16-2.25 throughout, and C(7 cm)/C(3 cm) at 2.25-2.33. The wetted-length ratio is 7/3 = 2.33.
  - So R·C agrees across depths within about ±5 %. The 5 cm probe reads 4-8 % high throughout, probe to probe.
  - Physics: R = ρ·k and C = ε/k with the same geometry factor k, so R·C = ρ·ε. That is the soil's own dielectric relaxation
    time, independent of the electrode and of how much of it is in soil.
- **Drying moves R·C, mainly through R.**
  - From 12-14 03:00 to 23:00, R rose 10 / 13 / 11 % (7 / 5 / 3 cm) while C fell 4 / 1.5 / 2 %.
  - So R·C rose 6 / 12 / 9 %, matching the ~0.08 wet to ~0.12 dry range seen in the planted pots.
  - No drying front yet: the 3 cm probe is not drying faster than the 7 cm one.
- **R·C partly cancels temperature.** This is one warm-up only, so it is not a coefficient. **Superseded on
  12-15:** season-wide, R·C is -0.36 to -0.40 %/C against R's -0.71 to -0.78 %/C, while it keeps only about 25 % of
  R's drying change. See the pot-memory plan, "Correction (December 15)".
  - From 09:00 to 13:00 the tip warmed 4.1 C. R7 fell 4.5 % and C7 rose 4.5 %, so R·C moved +0.3 %.
  - Same at 3 cm: R -3.8 %, C +4.6 %, R·C +0.4 %.
- **The 5 cm probe settled after insertion.** It read 3.94 kohm and 21.4 pF at 19:00 (in at 18:14), then 2.94 kohm
  and 26.5 pF by 21:00. The other two were already steady at 19:00.

## Dugtrio pot at 1.7 days (2026-12-15 11:00 PST)

**Measured**, receiver history through 12-15 11:34 PST. No watering since setup. Plot: `MSV4/research/moisture/msv4_dugtrio_plot.py`
writes `data/sensor_logs/latest/dugtrio_progress.png`.

| Probe (tip) | R 12-13 21:00 → 12-15 11:00 | Soil C | R·C | Rise of temp-corrected ln(R/C) |
|---|---|---|---|---|
| sensor 10 (7 cm) | 1.74 → 2.06 kohm (+18 %) | 44.6 → 41.0 pF (−8 %) | 0.078 → 0.084 µs | 0.28 |
| sensor 11 (5 cm) | 2.94 → 3.59 kohm (+22 %) | 26.5 → 24.9 pF (−6 %) | 0.078 → 0.089 µs | 0.27 |
| sensor 12 (3 cm) | 3.85 → 4.41 kohm (+15 %) | 19.6 → 18.4 pF (−6 %) | 0.075 → 0.081 µs | 0.24 |

- The three depths dry together. There is still no drying front: the 3 cm probe rises slightly *less* than the 7 cm one.
- The R/C rise was flat for about the first 19 h and started near the 12-14 13:00 warm peak (tip 23.6 C).
- A rise of 0.24-0.28 is 93-94 % water left on the Begonia span of 4.25. The built water-left-v1 hold needs a rise of 3.19.
- Weight: 2376 g → 2348 g over the first 22 h, about 31 g/day. There have been no weighings since; the maintainer is away
  about 12-15 to 12-25.

## Dugtrio pot at 3.6 days: probe water left vs the scale (2026-12-17 09:53 PST)

**Measured:** a weight of 2275 g, reported 12-17 09:53 PST. The probe values are the built water-left curve
(`msv4_slope_rule.water_left_hourly`, TEMP_K 0.033, SPAN 4.25), taken from receiver history at the nearest hour.
**Derived:** the scale's water left is (weight − 1925 g dry-soil pot − 57 g probes) / 394 g water added. The moisture
already in the "dry" soil was never measured.

| At | Scale | Sensor 10 (7 cm) | Sensor 11 (5 cm) | Sensor 12 (3 cm) |
|---|---|---|---|---|
| 12-14 16:39 (2348 g) | 93 % | 97.7 % | 98.3 % | 97.7 % |
| 12-17 09:53 (2275 g) | 74 % | 86.3 % | 89.5 % | 90.2 % |
| Drop between them | 19 points | 11.4 | 8.8 | 7.5 |

- The probes read 12-16 points wetter than the scale. Between the two weighings they fell 0.4-0.6 times as fast.
- The deepest probe is closest. The 3 cm probe is now the wettest-reading, which is the opposite of a drying front.
- The two 0 % points differ. The scale's 0 % is the soil as it came. The probe's 0 % is the Begonia's pre-watering
  dryness (SPAN 4.25). Some of the gap may be definition, not error.
- The probe started near 100 % at hour 0 because its floor is set by the wettest hours of the segment.

### Temperature-corrected resistance against the scale (same weighings)

**Measured.** The script is `MSV4/research/moisture/msv4_dugtrio_rate_vs_scale.py`, and it reads the weighings from fleet.json. The
start is 12-13 21:00, once all three probes had settled. The scale at that time is interpolated: 391 g of water.
The scale lost 30.5 g/day, then 26.9 g/day, and 25 % of the water is gone. The signal is ln Rsoil + 0.02 (tip − 20),
the correction used by the moisture number in use.

| Probe | ln R rise since 21:00 | Calendar-day median steps 14→15, 15→16 | ln span for 100 % if linear | R/C span if linear |
|---|---|---|---|---|
| sensor 10 (7 cm) | +0.374 (R +45 %) | +0.120, +0.096 (−20 %) | 1.49 | 2.42 |
| sensor 11 (5 cm) | +0.374 (R +45 %) | +0.121, +0.089 (−26 %) | 1.49 | 2.03 |
| sensor 12 (3 cm) | +0.300 (R +35 %) | +0.083, +0.072 (−13 %) | 1.20 | 1.79 |

- **Shape:** the day-median steps slowed by 13-26 %, and the scale's rate slowed by 12 %. Day medians do not depend on
  the temperature coefficient. Per-interval point values do: with 2 %/C, interval 1 moves more per gram than interval 2,
  and with 0.75 %/C it moves less, because the endpoints sit at different tip temperatures. Two intervals cannot settle
  the temperature coefficient.
- **Gain:** the water-left rule's R/C SPAN is 4.25. If the signal stays linear, this pot implies 1.8-2.4, which is why the
  probes read 10-14 points of drying against the scale's 25. If the Begonia's day 3-5 gain knee (×3) happens here, the
  true span is larger than the linear figure. The next days decide which.
- R/C moves 1.2-1.6 times as much as R alone, because soil C falls as the soil dries.

### Which channel tracks the scale (2026-12-17)

**Measured.** Plot: `MSV4/research/moisture/msv4_dugtrio_channels_vs_scale.py` writes `data/sensor_logs/latest/dugtrio_channels_vs_scale.png`.
The temperature corrections are R 2 %/C, R/C 3.3 %/C, soil C −1.3 %/C and R·C +0.7 %/C. Sensitivity is the change in ln
per 100 g lost: interval 1 is 21:00 12-13 to 16:39 12-14 (25 g), interval 2 runs to 09:53 12-17 (73 g). Noise is the SD
of hourly values about a centred 7 h median. S/N is the total change divided by that noise.

| Channel | Per 100 g, interval 1 → 2 (s10 / s11 / s12) | S/N (s10 / s11 / s12) |
|---|---|---|
| R | 0.39→0.36 / 0.50→0.32 / 0.44→0.24 | 212 / 97 / 77 |
| soil C | −0.09→−0.29 / −0.07→−0.16 / −0.07→−0.18 | 40 / 17 / 27 |
| R/C | 0.51→0.64 / 0.52→0.49 / 0.52→0.42 | 147 / 68 / 80 |
| R·C | 0.30→0.08 / 0.46→0.15 / 0.38→0.06 | 19 / 21 / 18 |

- **R/C has the steadiest grams-to-signal ratio.** The three probes agree in interval 1 (0.51-0.52), and the ratio
  changes by −19 % to +25 % between intervals. R loses 8-45 % of its sensitivity, and the shallow probes lose the most.
- **R is the quietest**, with the best S/N on every probe.
- **Soil C alone** barely moved over the first 25 g, then became 2-3× more sensitive. **R·C** lost 67-84 % of its
  sensitivity after the first day. Neither is proportional to the water lost.
- Interval 1's endpoints sit at different tip temperatures, so its numbers depend on the coefficients above.
- This is an unfertilized drydown. In the 10-14 cup test, salt moved R/C 1.5-2× as much as R alone.
