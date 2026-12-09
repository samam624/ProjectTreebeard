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

**Rule under test** (`MSV4/scripts/msv4_slope_rule_replay.py`): soil capacitance drying rate relative
to its rate 84 h after the watering; fires at ≤ 0.3 (also scored at 0.5 and 0.2) held 12 h; every rise
restarts it. It runs offline only; the receivers do not show it.

**Analysis** (`MSV4/scripts/msv4_depth_test.py`; `--self-test` reproduces the Begonia record's
d6.0 / 1131 g and d5.3 / 1127 g). For every probe and cycle it gives the fire day, the pot weight then,
and the skewer dry depth next to that probe then.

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
