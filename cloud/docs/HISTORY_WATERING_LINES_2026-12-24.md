# Waterings: one plain rule for the card and the History lines (2026-12-24)

The receiver's card, the green "watered" lines and the Water left chart now use one rule. The maintainer: "lets not focus on
knocks, i just want this to work with simple logic for a majority of real watering conditions".

- Receiver (decides the card): `DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h`
- History page: [water-left-history.ts](../supabase/functions/plant-dashboard/water-left-history.ts)
- `node DisplayCenter/tests/verify_water_left.mjs` runs both on the same 96 records (recorded, and with rain, heat, a pulled probe
  and a silent receiver added) and fails on any hour that differs. Change the two together.

## The rule

1. **Level:** `ln(Rsoil / soil C) + 0.033 * (tipC - 20)`, median of the last six hours, starting again at a watering.
2. **Watering or rain:** soil resistance under **60 % of its highest in the last 24 h**, both as measured and corrected to 25 C. At
   most one a day, and none in a probe's first day in soil. 24 h, because slow rain takes hours to reach the blade (a first version
   looked back 3 h and missed all 12-24 h drizzle). Both readings, because a warm noon lowers only the measured one, and a cold
   night in very dry soil only the corrected one.
3. **100 %:** the wettest settled level 6 to 24 h after a watering; the median of the last three. Water that leaves the pot
   under 70 % is too light to set it. Before the first watering, the level the probe settled at after insertion.
4. **WATER NOW** at the plant's line or below. It ends at a watering, or when water left climbs 10 points above the line.

Knocks and pushes are not told apart from water. A blade pushed in hard enough to cut the resistance below 60 % (59 % in the
simulated push) counts as a watering, and the level is off until the next real one.

## What was wrong

- **Sensor 14's 12-11 watering lost its green line.** 12-23 19:00 the room warmed soil at 71 kohm by 6 C; the 2 %/C correction is
  too strong in soil that dry, the corrected number jumped, and the watering model booked a moved probe and looked away for 6 h. The
  watering at 23:55 was then booked late as doubtful, which emptied the pot's list of waterings, and the lines were drawn from it.
- **The card could lose rain.** It took steps out as "blade moved" when R x C stayed steady, and slow rain often looks like that. See
  the table below.

## Rain, simulated

No MSV4 has been rained on. `node cloud/research/rain_replay_test.mjs` puts 11 rain shapes measured at outdoor sensor 1 (10-22 to
12-03), steady 12 and 24 h drizzle and a 1 h pour on the 14 recorded MSV4 dry-downs. It assumes rain moves resistance and capacitance
together, back along the path the pot dried.

**Green lines.** Never two for one rain, and none for 10, 20 or 30 C midday swings in soil answering 0.3, 2 or 3 %/C.

| Resistance before the rain, against just watered | Rain that soaks the pot | Half as much (log scale) |
|---|---|---|
| under 1.65x (still wet) | 1 % get a line | 0 % |
| 1.65-2.7x | 92-95 % | 5-9 % |
| 2.7-5x | 100 % | 86-96 % |
| over 5x (dry) | 100 % | 100 % |

**The card,** on the five dry-downs that reach 10 %: rain on a card at WATER NOW, 12 h later.

| Rain | WATER NOW wrongly still on, before | now |
|---|---|---|
| Sensor 1's shapes: full, half, quarter soak | 10, 30, 15 of 55 | 0, 0, 0 |
| 12 and 24 h drizzle | 8, 10, 6 of 10 | 0, 0, 0 |
| 1 h pour | 0, 2, 1 of 5 | 0, 0, 0 |

The card reads within 4 points of the soil's real level (before: up to 105 too low), except one slow full soak that read 17 too
high. After three rains in a row the reminder comes within 0.4 days of the real 10 % for light rain and within 1.5 days for full
soaks. In 9 of 55 real-shaped full soaks and 1 of 5 pours it had not come when the record ended; those records end soon after
10 %, so how late it would have been is not known.

## Recorded pots

- All 12 recorded waterings (sensors 10, 11, 13, 14) get one line in the hour the water arrived. No other line, and none moves
  or disappears at any hour of the replay. Two lines are gone: sensor 11 on 10-14 and sensor 12 on 12-12 were each pulled out again
  before the level settled.
- Reminders at 10 %, days after the watering (before): Hoya 4.71 (4.38), sensor 14 9.04 (11.75), Begonia 6.92, 7.29, 7.42 (6.92,
  7.29, 8.08). Still none on the Alocasia or the pot with three probe depths.
- Sensor 14 now asks on 12-20 instead of 12-23. The level it had then is close to the one it was watered at on 12-11.

## Known limits

- Rain on soil that is still wet, and light rain on damp soil, get no line. The level still follows it.
- A watering within a day of another gets no line of its own. The card follows it within about 3 hours.
- An hour of wet readings that then go back to dry is stored as a watering. WATER NOW returns about 6 h later.
- The drying-speed chart and the days timer still use the older model (`slope.ts`, `SlopeRule.h`), which does tell pushes from water.
