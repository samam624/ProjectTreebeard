# When the pump may water

The rule for automatic watering: soil moisture decides, and a count of days backs it up.

**Status, 2026-12-28: the logic, the 30 % cutoff and the 14 days are the maintainer's choice, replayed on recorded pots. No pump firmware
exists, and the cards do not use this rule.** Each card still uses moisture or days, one at a time: [CURRENT_BEHAVIOR.md](../../docs/CURRENT_BEHAVIOR.md).

## The rule

| Water left | Days since the last watering | Result |
| --- | --- | --- |
| At or below the plant's line | Any | **Water** |
| Above the line, up to 30 % | Limit reached | **Water** |
| Above 30 %, or no estimate | Limit reached | **Check:** tell a person, do not pump |
| Above the line, or no estimate | Limit not reached | Wait |

```text
if waterLeft is known and waterLeft <= line:       water
else if days < limit:                              wait
else if waterLeft is known and waterLeft <= 30:    water
else:                                              check
```

Each signal covers the other's mistake:

- **Moisture** sees a pot that dries faster than usual or got too little water. A day count cannot.
- **Days** catch a pot whose probe reads wetter than the soil is.
- **Check** is for a pot that is still wet when the days run out, as in winter. A plain timer would overwater it.

**Show "check" once per watering cycle, quietly.** In winter a pot above 30 % on day 14 is normal. An alert that keeps coming back gets ignored,
and then the pot whose probe reads too wet is missed too.

The receiver already works out both numbers for every MSV4 probe: water left in
[WaterLeft.h](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h), days in
[WaterTimer.h](../arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterTimer.h).

## Rain and winter

Neither needs code of its own. Rain raises water left and restarts the days, and slow winter drying keeps water left high, so the pot does not
ask. What to watch for:

- **Frozen soil reads dry.** Ice raises resistance and lowers capacitance. This is from physics, not measured here. The 4 °C rule below covers it.
- **Light rain may wet only the top.** The probe can then read wet above dry roots, and a small rise restarts the days.
- **The rule cannot see rain coming.** It may water an hour before a storm.
- **One probe speaks for one pot.** A pot under a roof and one in the open each need their own probe and their own pump or valve.

No MSV4 had been in real rain when this was written. Rain was [simulated on recorded pots](../../cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md#rain-simulated),
and an outdoor MSV2 probe [saw all 11 rains](../../MSV2/docs/MSV2_SENSOR1_VS_WEATHER_2026-12-07.md) of about 3 mm or more.

## Settings

| Setting | Start with | Note |
| --- | --- | --- |
| Line | 10 % | **Set it for each plant.** The Alocasia never fell below 32 %, so 10 % can never trigger there. 40 % would have suited it |
| Days limit | 14 | Long on purpose: moisture should ask first. Not right for every plant, see below |
| Clearly wet | 30 % | One value for all plants. If a plant's line is higher, the line is used |

14 days and 30 % lean toward too dry rather than too wet. The price: a plant whose line is too low gets no water before
day 14, and then only a "check" if it still reads above 30 %. So the line has to fit the plant.

To find a plant's line, water it by hand a few times when it needs it, and note water left just before each watering.

**Days limit by plant.** Published guidance, collected on 2026-12-28, mostly names how dry the soil should get, not days:

- Pothos, Scindapsus, Hoya, Thaumatophyllum: 14 fits. In a [pot trial](https://jppe.ppe.or.kr/journal/view.php?doi=10.11628/ksppe.2015.18.5.379)
  in 10 cm pots, pothos grew most with weekly water. Every two weeks gave 24 % less leaf area, and all plants lived.
- Begonia: shorter, about 10. It should not dry out completely.
- ZZ plant, aloe, jade, other succulents: longer, 21 to 30 days, and up to 42 for jade and succulents in winter.
- **Pitcher plants: do not use this rule.** Their soil must never dry, and they need rain or distilled water.

## Before the pump runs

Proposed, not tested. All of these must hold:

1. The reading is fresh, and the card does not say Learning, Uncertain or Not in soil.
2. The reservoir is not low.
3. The shortest allowed gap since the last pump run has passed, and the daily limit is not used up.
4. The last pump run was confirmed (next section).
5. The probe's tip is above 4 °C. Below that, wait: the soil may be frozen, and the reading cannot be trusted. 4 °C is a starting value with some
   margin above freezing.

The pump gets "run for N seconds", never "on". The other limits are in the
[pump plan](AUTO_WATERING_PLAN_2026-10-08.md#rules-the-firmware-should-follow).

## After the pump runs

Proposed, not tested.

- The probe should show the water at its next report: about 10 minutes, or 30 in battery saver. Wait for that before adding more.
- The receiver counts a watering when soil resistance falls under 60 % of its highest in the last day. The days count also restarts at a
  smaller drop, about 17 %.
- **No drop after three reports: stop, tell a person, and do not pump again.** The bucket may be empty, the tube may be out of the pot, or
  the probe may be wrong.
- Give a full soak each time. A small dose starts the day count again although the pot is still fairly dry.

## Replay on recorded pots

`python MSV4/research/watering/msv4_hybrid_rule_replay.py`, run on 2026-12-28 with the receiver's own water-left code. "d7.3" is 7.3 days after
the last watering, or after the probe went in. Line 10 %, limit 14 days, clearly wet above 30 %, for every pot:

| Pot and start | Moisture alone | Days alone | Both | What happened |
| --- | --- | --- | --- | --- |
| Begonia 10-18 | d6.9 | not yet | water d6.9 | watered d9.0 |
| Begonia 10-27 | d7.3, 1103 g | not yet | water d7.3 | watered d9.2, 1068 g |
| Begonia 11-05 | d7.4, 1083 g | not yet | water d7.4 | watered d9.1, 1050 g |
| Hoya 12-17 | d4.7 | not yet | water d4.7 | watered d6.0 |
| Second Begonia, larger pot, 12-11 | d9.2 | not yet | water d9.2 | watered d12.2 |
| Alocasia 10-19 | never | not yet | **silent** | watered d11.6, 4520 g, 39 % |
| Alocasia 10-30 | never | not yet | **silent** | watered d10.4, 4424 g, 32 % |
| Dugtrio, 7 cm probe | never | d14.0, 53 % | **check** d14.0 | bare soil, no plant |
| Dugtrio, 3 cm probe | never | d14.0, 62 % | **check** d14.0 | same pot |

Left out: cycles that ended before either rule could answer. "Never" and "silent" mean not before the watering, or before the end of the record.

- **A line that fits the plant decides everything here.** With the Alocasia's line at 40 %, the rule asks on d11.5 at 4524 g and on d6.9 at
  4509 g. It had been watered by hand at 4520 g. The second cycle began with a small watering (192 g), which a day count cannot see.
- **The 30 % cutoff leans on people.** With a 10-day limit, the Alocasia would have got "check" at 45 % and 33 %, not water.
- **Known weak spot.** On 11-15 the Alocasia weighed 4485 g, lighter than the 4520 g at which it had been watered before, and the probe still
  said 62 %. If the days had run out then, the rule would have said check. So **check has to reach a person**: a pump that only waits
  would let a dry pot get drier.

## Not known yet

- Whether plants grow better with this. The replay shows when it would ask, not what is best for the plant.
- Whether the settings hold in other pots or in another season. This is nine cycles, October to December, and only the Alocasia and the
  Begonia were weighed.
- How much to pump. Hand waterings added 192 to 461 g to the Alocasia and 279 to 337 g to the Begonia. Measure the pump's flow through its
  real tube first.

## A scale under the pot

Not needed for this rule. In a watering cycle it had not seen, the probe was typically off by 19 g in the Begonia and 56 g in the Alocasia, 6 %
and 9 % of each pot's weight range (`MSV4/research/watering/msv4_dry_line_repeat_test.py`). For a pump, a load cell would add two things: the
dose measured as it goes in (1 mL is 1 g), and proof that water arrived.
