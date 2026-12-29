# MSV4 soil reminders on the receiver

The receiver decides when to show WATER NOW. Each plant uses one of two methods, chosen on the receiver page under Setup, plant, **Watering reminders**: **Soil moisture** (the rule below) or **Number of days** after the last watering (1–60, starting at 10). The choice is stored as `moisture.waterDays`: set means days, absent means soil. For soil reminders, set **Water left for a reminder** to 5–60%. Leave it blank for 10%. A larger number gives an earlier reminder.

**Upgrade note.** An existing nonzero `moisture.waterLine` keeps its number and now means estimated water left. It used to describe drying speed. Check any custom lines before rollout. The percentage describes a calibrated electrical signal. It is not a measurement of the percentage of water by weight.

## Moving a probe to another pot

**Without home WiFi, "Learn this pot again" does nothing:** the reset goes to the cloud, and the receiver fetches it from there. Water the pot
once with the probe in it instead.

A receiver that missed the time in air cannot reliably distinguish a new pot from watering the old one. Reset each moved plant explicitly. The following steps apply to receiver builds with `autoCal.receiverSlope.waterRuleVersion` equal to 4 in `/data`.

1. Connect the receiver to WiFi. Put the probes in their new pots and confirm each plant gets a fresh reading at its final location. Check that the probe numbers match the intended plants.
2. On the receiver's phone page, open **Setup**, select the plant, expand **More settings**, and tap **Learn this pot again**. Leave automatic learning enabled.
3. Wait for **Reset saved on the receiver** for each plant. Keep the page open. A pending message means the receiver has yet to confirm the reset. Check WiFi, cloud sync and probe reception if it persists. The receiver must have a clock and a local record for the probe. The reset preserves the probe's air reference and cloud history.
4. Start with evenly watered soil at a normal watering for that plant. A dry starting pot can teach the wrong reference. Keep the receiver powered and in range through the first 24 hours. The first day establishes a baseline, so a watering marker is not expected then.
5. Check for continued readings and a water estimate the following day. If still learning, check reception and spot-check soil directly until the next normal watering. A missed settling window is no reason to water again immediately.

## How the decision works

Changed 2026-12-24 (evening): the simpler rule, with its rain tests, is in
[HISTORY_WATERING_LINES_2026-12-24.md](../../cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md).

1. The level is `ln(Rsoil/Csoil) + 0.033 * (tipC - 20)`: the median of the last six hours, starting again at a watering. 100% is the pot's wet reference and the scale falls 100 points for a rise of 4.25. A watering wetter than the reference reads above 100%; the plant card stops at 100%.
2. A watering or rain is soil resistance under 60% of its highest in the last 24 hours, both as measured and corrected to 25 °C. At most one a day, and none in a probe's first day in soil. Knocks and pushes are not told apart from water.
3. The wet reference is the median of the last three waterings. Each adds the wettest settled level of its hours 6 to 24, unless it left the pot under 70% (too light). Before the first watering it is the level after insertion.
4. An estimate at or below the selected percentage starts WATER NOW. OVERDUE follows 48 hours later. A watering ends it, and so does water left climbing 10 points above the line. A watering shows at once during the current hour, but only completed hours are saved. Lowering the threshold can clear a reminder.
5. Air clears the pot reference. After more than two days of silence the receiver waits for a watering before treating the soil as a wet reference. An explicit calibration reset keeps the air calibration and forgets every hour up to the reset, including the hour it was made in. The hours since then stay, and the estimate is worked out from them again. A reset made before the oldest hour on record clears nothing (added 2026-12-24): the first pull on the new route would otherwise have applied sensor 11's reset of 2026-10-15 and wiped its record from 12-12 on.

If heat or missing readings prevent normal learning in hours 11–23, the receiver can recover an initial reference or the first qualifying watering from at least three cool hours still in its 24-hour buffer. It uses only hours 6–23 after insertion or watering. Later dry readings cannot set that reference. Without a reference the immediate 100% indication after a watering expires at 24 hours, and the card returns to learning. A confirmed removal still clears the pot. Gradual drying keeps the earlier soil classification when the six-hour comparison window advances.

There is no drying-speed test and no 14-day reminder. The receiver retains its 30-day hourly file for recovery and timers. A checksummed checkpoint of at most 1 KiB per probe holds the running soil estimate. Files from an older rule keep their hours and rebuild the estimate from them once. A changed air calibration also rebuilds it. A receiver starting without local records has to learn from new observations.

## How fast a watering ends an alert

Built on 2026-12-28 as `watering-clears-alert-v1`. **On the main receiver since 2026-12-28, not on the parents'.** The maintainer
wants a watering to end the card's alert, the sound and the probe's LED as fast as possible.

The rules work in clock hours, so they went on asking until most of an hour was wet. The LED then heard of it one report later. Now, while a
card says WATER NOW or OVERDUE:

1. Each reading is judged as it comes in. One is enough if resistance is under 60 % of its highest in the last day. On the days reminder, two
   of the last three are enough for the smaller climb that restarts the count.
2. The LED's answer waits for that, up to 2 seconds, so the probe hears it in the same wake.
3. Nothing is saved from it. The next reading is judged again, so a false one hides the alert for one reading and the days stay as they were.
   The finished hours still decide what is kept.

Longest time from the watering to the card and the LED both being clear, with a reading every 10 minutes:

| Watering | `card-redesign-v2` | `watering-clears-alert-v1` |
| --- | ---: | ---: |
| 11 recorded waterings, replayed at every 5 minutes of the hour | 90 min | 10 min |
| Small, days reminder (simulated) | 99 min | 19 min |
| Soaks in over 2 hours, days reminder (simulated) | 105 min | 26 min |

Each missed report adds 10 minutes. In battery saver the probe reports every 30 minutes, so it takes up to 30. On the soil reminder, a
watering that lowers resistance by less than 40 % ends the alert only through water left, as before.

Replayed over 23,085 recorded readings from five probes, no alert went away and came back that did not already do so before the change.
No real watering has been seen to end an alert on the receiver yet.

## When a card gets its number

From build `first-reading-v1` (2026-12-28) the first reading after a restart, or in a new pot, is judged as it comes in, so the card goes from
"Waiting" straight to what the receiver knows. Before, it said "Uncertain" or "Learning" until the next 10-minute run, and the screen showed
the result only at the next report.

- **Days reminder:** the full number of days at the first soil reading, also when most of that hour was in air. Out of the soil means a new pot,
  so the count starts there. Nothing is saved from it: a false one is gone at the next reading.
- **Soil reminder:** after a restart, water left at the first reading. A new pot still says "Learning" for about 11 hours.
- **Without WiFi** the time off is taken from the probe's report count at its first report, because no real time will come.
- **Still slow:** a receiver that restarts without a clock, when every probe it knows has restarted since too. "Learning" then lasts up to
  65 minutes, or until a phone opens the page.

From the first soil reading to the days on the screen, simulated with a report every 10 minutes and no WiFi:

| Case | `card-redesign-v2` | `first-reading-v1` |
| --- | ---: | ---: |
| In soil before power-up | 10 min | at once |
| In air first, with the receiver on | 10 to 40 min | at once |
| The probe restarted too, and no other can tell the time off | 10 to 30 min | 40 to 70 min |

## How the days timer counts

Its own file since 2026-12-25, `WaterTimer.h`. Before that it ran the retired drying-speed rule to get one number.

1. The count starts when the probe goes into the soil, and again after more than two days of silence, which may mean another pot.
2. It restarts at each watering the soil rule finds, and when the moisture number climbs 800 within 24 hours. That is about 17% less resistance, so it also catches a small watering or a slow drizzle that the soil rule ignores.
3. After either, it stays at full while the number is within 430 (about 10%) of its highest since, so rain that keeps the soil soaked does not use up days, however long it lasts.
4. WATER NOW after the set days, OVERDUE 48 hours later. Air ends the count.

It runs for every MSV4 probe, also in soil mode, and two numbers per probe are kept on flash: the hour the count starts from, and that highest moisture number.

Two faults fixed on 2026-12-25. The main receiver has the fixes since 2026-12-26, the parents' does not:

- The highest number was worked out again from the 30 days of kept hours. When rain kept the soil soaked for longer than that, the last climb was no longer among them, and a 5-day timer said WATER NOW on day 35 and OVERDUE on day 37. A file saved by an older build finds the number again if its last watering is among the kept hours.
- A probe on the default air value can read below it in dry soil, so the soil rule only starts at the watering itself. The timer then looked for the climb from that hour on and found the watering up to four days late, as on sensor 10's record of 2026-12-12.

Replayed on every recorded pot, it counts from the same hour as the old code, and notices a new watering or pot one to three hours sooner because it does not wait for three confirming hours.

## The clock after a power cut

The rules count hours on the receiver's own clock, so after a restart it has to work out how long it was off. In this order:

1. The real time from the cloud or a phone, if the receiver knew the time before it went off.
2. The number of reports a probe sent meanwhile, times its usual interval. This is wrong when the probe switched between 10 and 30 minute
   reports (battery saver) during the outage, so the receiver first waits 10 minutes for the real time. Set to run without WiFi, it does not.
3. After 65 minutes with neither, no time at all. That can only make a reminder later.

`/data` shows which one was used: `autoCal.receiverSlope.clock` is `time`, `probe` or `zero`.

## Fixed 2026-12-26, main receiver only

Until it is flashed, the parents' receiver still does the following:

- **Setup page:** after a probe number is changed but not saved, **Learn this pot again** comes back within 3 seconds and resets the old
  number. Save first, then reset. The new build keeps the button away until the save, and its question names the plant and the probe.
- **Power cut:** the receiver counts a probe's reports without waiting for the real time, and gives up after 30 minutes. A probe that
  changed its interval meanwhile makes the time off three times too long or too short.
- **Late reset:** a receiver that was offline clears everything up to the moment it hears of the reset, including the new pot's watering.
- **Reminder settings:** a change reaches the card, the sound and the probe's LED only at the next run, up to 10 minutes later. Now it is
  within 5 seconds.
- **Repeated packets:** an hour with nothing but repeats of an old packet counts as air, which makes the receiver forget the pot. Now it
  counts as an hour without readings. The cloud's copy of the rule, which draws History, has the same fix, not deployed yet.
- **Number of probes:** only the first eight MSV4 probes get an answer. Now all 16 do. Each takes about 16 KB of flash, so with more than
  about 11 of them and a completely full upload backlog, new hours might not be saved (estimated, not tried).

## What the receiver sends

Since 2026-12-25 `/data` and the full cloud snapshot carry the answer in `autoCal` as it is:

| Field | Value |
| --- | --- |
| `ready` | `false` while the card says Learning, Uncertain or Not in soil. Then there is no `verdict` |
| `verdict` | `ok`, `water now` or `overdue`, from the soil rule or the days timer, whichever the plant uses |
| `waterLeft` | The soil rule's whole percent, 0 to 100. Also sent on the days timer; left out when the soil rule has no estimate |
| `waterLeftLine` | The reminder percent. Left out on the days timer |

One function, `waterVerdict()`, turns this into the card's colour, the blink, the buzzer and the probe's LED. Older probes have no `verdict`: there it is where the reading lies between `dryBound` and `wetBound`. An MSV4 probe's `dryBound` and `wetBound` are still sent, chosen to give the same verdict, because a receiver or page from before this change reads only those.

## Cloud compatibility and rollout order

Status, 2026-12-24 10:06 PST: migration 048, `receiver-snapshot` v58 and `plant-dashboard` v37 are live, and the main receiver runs `water-left-local-v2`. Its MSV4 cards show the local answer with `waterLeftLine` 10, and each probe's stored hours were kept. The dashboard assets are published (app v29, history rev `afc832ef07`; the live files match the repo). The parents' receiver runs the same build since 12:01 PST; its two cards moved from the 10-day timer to the 10% soil rule at about 12:53 PST. No card on either receiver has a custom `waterLine`.

1. Apply `cloud/supabase/migrations/048_receiver_water_left.sql`, then deploy `receiver-snapshot`. Older firmware still uses the previous route.
2. Publish the dashboard assets and load the receiver build. The firmware requests `autocal=1&localWater=1`. The response for MSV4 is calibration metadata only. Older sensor types still get their existing region calculation. A mixed receiver still refreshes the shared hourly cache.
3. Check the receiver's `/data` and a full uploaded snapshot. The MSV4 card should use its local answer, and a soil card should include `autoCal.waterLeftLine`. The hosted card receives that answer on full snapshots, normally every ten minutes. Explicit History requests can still recompute curves from cloud data. Cloud hour boundaries, old readings and gaps can make the plotted water estimate differ from the receiver's.

The firmware and cloud changes are separable for rollout. Install the new cloud route first so an older service cannot patch a different answer onto the dashboard. No probe firmware change is required.

## Offline checks

- `node DisplayCenter/tests/verify_slope_local.mjs` exercises the receiver, including the threshold, timeouts, watering, the days timer in rain (also for 60 days), soaks and pot changes, resets, power cuts, changed settings and persistence. `run_receiver_checks.mjs` beside it runs this and every other receiver check.
- `node DisplayCenter/tests/verify_water_left.mjs` holds the receiver's rule and the History page's copy equal, hour by hour.
- `node cloud/research/rain_replay_test.mjs` puts real and simulated rain on the recorded pots (needs the raw caches).
- `node cloud/tests/test_receiver_water_left.mjs` checks both authenticated routes, and that a silent probe's reading keeps getting older, with a stubbed backend using Node 24.
- `node DisplayCenter/tests/verify_setup_page.mjs` runs the phone page as it is flashed and checks where a reset goes.
- `python MSV4/research/watering/replay_water_left.py` compiles the receiver calculation and feeds it hourly rows from the main receiver cache, with no watering dates supplied to the model. The first alert per cycle is reported in UTC and elapsed days. It uses completed hours only.

The following replay used cached histories through December 23, 2026. The Hoya starts at insertion. The other listed intervals start at detected waterings.

| Soil setting | Hoya | Unsealed | Three full Begonia cycles, sensor 11 |
| --- | ---: | ---: | ---: |
| 10% | 4.71 d | 9.04 d | 6.92, 7.29, 7.42 d |
| 15% | 4.12 d | 8.21 d | 6.46, 6.67, 6.79 d |
| 20% | 3.54 d | 7.46 d | 6.08, 6.04, 6.25 d |
| 25% | 2.88 d | 6.54 d | 5.54, 5.46, 5.46 d |

No tested setting alerted on Alocasia or on any of the three depths in the shared Dugtrio pot. Against the rule of that morning, 10% comes 0.3 d later on the Hoya, 2.7 d sooner on the unsealed pot and 0.7 d sooner on the third Begonia cycle. All three Begonia reminders come before the actual waterings.

The December 23 touch checks established dryness by that evening for the Hoya and unsealed pot. The actual onset of dryness is unknown. Compare the next alerts with touch or pot weight before treating a setting as validated.
