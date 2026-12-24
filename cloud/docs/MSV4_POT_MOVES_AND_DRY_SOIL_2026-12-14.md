# MSV4 watering rule: pot moves, and dry soil against air (December 14, 2026)

Live in `receiver-snapshot` version 47 since 2026-12-14 00:37 PST. The receiver's own copy
(`SlopeRule.h`) has the same change in source but is NOT flashed; it only answers when the cloud does not.

## What went wrong

Sensor 10's card said WATER NOW a few hours after it went into the Dugtrio pot. One wet-blade hour on
December 12 (54 kohm, +19 pF) had counted as a return to soil and hidden 22 days out of the pot. The insertion
on December 13 was then 28 hours after the "last soil hour", and the rule joined absences of up to 48 hours to
the old pot's cycle. Version 46 stopped an unsettled return from ending an absence. Version 47 removes the
joining itself.

## The rule now

1. **Any hour measured in air ends the pot's cycle.** Back in soil, the card reads LEARNING until the next
   watering. Only an absence nothing measured (a receiver outage, 48 h or less) is still joined.
2. *(Changed 2026-12-23: the 14-day reminder also needs water left at or below 25 %, see
   MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md.)* **LEARNING is not silent for good.** The slope rule and its 14-day backstop run from the insertion, so a pot
   that is never watered reads WATER NOW at 14 days at the latest and OVERDUE two days later.
3. **An hour is air only if one of these holds:**
   - nothing conducts, or it is above 110 kohm and under 0.5 pF of soil capacitance; or
   - it is above 85 kohm and under 1.2 pF, and it got there in a jump (1 pF or x1.35 from the last soil
     hours). Soil dries over hours; a pull is sudden.
   - Anything else is soil, so the advice stands.

## Dry soil against air (measured, hourly medians)

| | Resistance | Soil capacitance |
| --- | ---: | ---: |
| Air, R15 5.6 kohm, settled hours | 118-135 kohm | -1.1 to +0.8 pF |
| Driest soil so far: sensor 14, pothos, December 11 | 52 kohm | 2.48 pF |
| Driest sensor 11 (3.3 kohm), November 14 | 21 kohm | 5.3 pF |
| Driest sensor 10 (1 kohm), November 9 | 17 kohm | 7.0 pF |
| The limits before this change | 50 kohm | 2.0 pF |

NOT MEASURED: soil drier than that. About 1.6 pF for fully dry mix is inferred from water (about 124 pF at a
permittivity of 80). A probe using the default air Cd (no value of its own) has no reliable soil capacitance,
so only resistance protects it: store each board's air Cd.

## Simulated moves between the Alocasia and Begonia records

Probe out 3, 12 or 30 hours. A false alert is WATER NOW or OVERDUE for 6 hours or more in a pot that did not need it.

| | Before | Version 47 |
| --- | ---: | ---: |
| Moved to the other pot, false alert | 321 of 936 | 0 of 936 |
| Same pot (reseat gain 0.75, 1, 1.3), false alert | 67 of 462 | 0 of 462 |
| Same pot needed water, no alert before its next watering | 63 of 255 | 237 of 255 |

## What the card says around a move (in source, NOT deployed or flashed)

| | Card | Web pages |
| --- | --- | --- |
| Probe measured in air | NOT IN SOIL | Not in soil |
| Back in soil after that, until the next watering | LEARNING | Learning this pot |
| Back after hours nobody measured, first hours | UNCERTAIN | Timing uncertain |

Version 47 says UNCERTAIN in the first case and for the first hours of the second. The cloud row carries a new
`outOfSoil` flag beside `uncertain`, so a receiver without this firmware keeps saying UNCERTAIN. The rule works
on hourly medians, so the card follows a pull within about an hour, not at once.

## Limits

- A probe out for less than about half of a clock hour is not seen as air. A jump wetter counts as a watering and
  a drop is spliced, so the old cycle can carry on until the next watering or the 14-day backstop.
- MSV4 only. MSV2 and MSV3 cards use region.ts, not tested for pot moves.

Tests: `msv4_watering_model.py --self-test`, the function's `*.test.ts` (113 pass), and
`verify_slope_rule_cpp.mjs` (three copies agree over 48,828 hours).
