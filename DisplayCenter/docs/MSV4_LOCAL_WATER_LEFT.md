# MSV4 soil reminders on the receiver

The receiver decides when to show WATER NOW. Each plant uses one of two methods, chosen on the receiver page under Setup, plant, **Watering reminders**: **Soil moisture** (the rule below) or **Number of days** after the last watering (1–60, starting at 10). The choice is stored as `moisture.waterDays`: set means days, absent means soil. For soil reminders, set **Water left for a reminder** to 5–60%. Leave it blank for 10%. A larger number gives an earlier reminder.

**Upgrade note.** An existing nonzero `moisture.waterLine` keeps its number and now means estimated water left. It used to describe drying speed. Check any custom lines before rollout. The percentage describes a calibrated electrical signal. It is not a measurement of the percentage of water by weight.

## How the decision works

1. Use the tip temperature, soil resistance and soil capacitance to calculate `ln(Rsoil/Csoil) + 0.033 * (tipC - 20)`. The wet reference is the median of the last three waterings in the same installation. Each confirmed watering adds one value: the median of its first six usable hours from 6 to 24 hours after the watering. Two waterings use the midpoint and one uses its own value. Before the first watering, the reference is the median of the first 12 usable hours after insertion, and the first watering replaces it.
2. Compare the trailing six-hour median to the wet reference. The scale is 100% at the wet reference and falls by 100 points for a rise of 4.25 in the corrected signal. A watering wetter than the reference reads above 100%; the plant card stops at 100%. The receiver filters sudden changes in blade depth or contact using the change in R × C.
3. A usable estimate at or below the selected percentage starts WATER NOW. OVERDUE follows 48 hours later. A confirmed watering clears it. A large wetting can show immediately during the current hour, but only completed hours update saved state. Lowering the threshold can clear a reminder.
4. Air clears the pot reference. After a long absence the receiver waits for a wetting before treating the soil as a wet reference. An explicit calibration reset retains the air calibration and clears local measurement history when the receiver learns of the reset. A reset made before the oldest hour on record clears nothing (added 2026-12-24): the first pull on the new route would otherwise have applied sensor 11's reset of 2026-10-15 and wiped its record from 12-12 on.

The reference used to be the wettest settled reading ever seen in the pot, so one unusually heavy watering could make every later cycle look drier for good (changed 2026-12-24). With the median it takes two of the last three waterings to move it, in either direction.

There is no drying-speed test or 14-day reminder in soil mode. The timer still uses its own existing local detection path. The receiver retains its 30-day hourly file for recovery and timers. A checksummed checkpoint of at most 1 KiB per probe holds the running soil estimate. Older files, including checkpoints that held the wettest-ever reference, rebuild it once from available local hours. A changed air calibration also rebuilds it. A receiver starting without local records has to learn from new observations.

## Cloud compatibility and rollout order

Status, 2026-12-24 10:06 PST: migration 048, `receiver-snapshot` v58 and `plant-dashboard` v37 are live, and the main receiver runs `water-left-local-v2`. Its MSV4 cards show the local answer with `waterLeftLine` 10, and each probe's stored hours were kept. The dashboard assets are published (app v29, history rev `afc832ef07`; the live files match the repo). The parents' receiver runs the same build since 12:01 PST; its two cards moved from the 10-day timer to the 10% soil rule at about 12:53 PST. No card on either receiver has a custom `waterLine`.

1. Apply `cloud/supabase/migrations/048_receiver_water_left.sql`, then deploy `receiver-snapshot`. Older firmware still uses the previous route.
2. Publish the dashboard assets and load the receiver build. The firmware requests `autocal=1&localWater=1`. The response for MSV4 is calibration metadata only. Older sensor types still get their existing region calculation. A mixed receiver still refreshes the shared hourly cache.
3. Check the receiver's `/data` and a full uploaded snapshot. The MSV4 card should use its local answer, and a soil card should include `autoCal.waterLeftLine`. The hosted card receives that answer on full snapshots, normally every ten minutes. Explicit History requests can still recompute curves from cloud data. Cloud hour boundaries, old readings and gaps can make the plotted water estimate differ from the receiver's.

The firmware and cloud changes are separable for rollout. Install the new cloud route first so an older service cannot patch a different answer onto the dashboard. No probe firmware change is required.

## Offline checks

- `node DisplayCenter/scripts/verify_slope_local.mjs` exercises the receiver, including the threshold, timeouts, watering, timer selection, resets and persistence.
- `node cloud/scripts/test_receiver_water_left.mjs` checks both authenticated routes with a stubbed backend using Node 24.
- `python DisplayCenter/scripts/replay_water_left.py` compiles the receiver calculation and feeds it hourly rows from the main receiver cache, with no watering dates supplied to the model. The first alert per cycle is reported in UTC and elapsed days. It uses completed hours only.

The following replay used cached histories through December 23, 2026. The Hoya starts at insertion. The other listed intervals start at detected waterings.

| Soil setting | Hoya | Unsealed | Three full Begonia cycles, sensor 11 |
| --- | ---: | ---: | ---: |
| 10% | 4.38 d | 11.75 d | 6.92, 7.29, 8.08 d |
| 15% | 3.71 d | 10.75 d | 6.46, 6.67, 7.21 d |
| 20% | 3.12 d | 9.79 d | 6.08, 6.04, 6.62 d |
| 25% | 2.58 d | 8.79 d | 5.54, 5.46, 5.96 d |

No tested setting alerted on Alocasia or on any of the three depths in the shared Dugtrio pot. Compared with the old reference, 10% reminders come 0.4 d later on the unsealed pot and 0, 0.8 and 1.8 d later on the three Begonia cycles. On the kitchen scale, from each cycle's first weighing (100%) to the weight just before the next watering (0%), the second and third Begonia cycles stood at about 19% at the old reminders, and at about 13% and 7% at the new ones. The third-cycle figures are rough: they are interpolated across five days without a weighing. All three new reminders still come before the actual waterings.

The December 23 touch checks established dryness by that evening for the Hoya and unsealed pot. The actual onset of dryness is unknown. Compare the next alerts with touch or pot weight before treating a setting as validated.
