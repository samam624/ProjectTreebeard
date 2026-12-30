# What the system does now

Checked against the code on 2026-12-25. When behavior changes, change this page in the same commit. For where each probe is, how it is
powered and which firmware it runs, read [fleet.json](../MSV3/fleet.json).

## When a plant needs water

**MSV4 probes: the receiver decides**, with or without internet. Each plant uses one of two reminders, set on the receiver's phone page
under Setup, plant, Watering reminders:

| Reminder | WATER NOW when | Starting value |
| --- | --- | --- |
| Soil moisture | water left falls to the plant's line | 10 % (can be 5 to 60 %) |
| Number of days | that many days have passed since the last detected watering, or since the probe went into the pot | 10 days (can be 1 to 60) |

- **Water left** is an electrical estimate, not percent water by weight. 100 % is how wet this pot usually settles after a watering: the
  median of its last three.
- **A watering or rain** is a drop in soil resistance to under 60 % of its highest value in the last 24 hours. At most one counts per day,
  and none in a probe's first day in soil.
- **WATER NOW ends** at a watering, or when water left climbs 10 points above the line.
- **How fast it ends:** [at the first wet reading](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#how-fast-a-watering-ends-an-alert), about
  10 minutes after the watering, on the card and on the probe's LED. On the parents' receiver, 20 to 100 minutes
  ([fixed, not flashed there](OPEN_WORK.md#open-items)).
- **OVERDUE** starts 48 hours after WATER NOW, for both reminders.
- **The days reminder** counts from the same waterings, and also from smaller ones the soil reminder ignores: a drop of about 17 % within
  a day. Rain that keeps the soil soaked keeps the count at full, however long it lasts; on the parents' receiver, for up to 30 days
  ([fixed, not flashed there](OPEN_WORK.md#open-items)). It counts for every plant, so switching a plant to days shows the real number at
  once.
- **After moving a probe to another pot**, tap **Learn this pot again**. The receiver cannot tell a new pot from a watering by itself. If
  you also changed the probe number, save that first.
- **A changed reminder setting** reaches the card within 5 seconds, or within 10 minutes on the parents' receiver.
- **Not on the parents' receiver yet:** [six fixes of 2026-12-26](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#fixed-2026-12-26-main-receiver-only),
  among them the time off after a power cut and resets heard late.

Details, limits and test results: [MSV4 soil reminders](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md). Code:
[WaterLeft.h](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h) and
[WaterTimer.h](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterTimer.h).

**MSV2 and MSV3 probes: the cloud decides.** It learns the watering line from the pot's first waterings and then keeps it fixed until a
calibration reset. The receiver shows the last answer it got. Code: [region.ts](../cloud/supabase/functions/receiver-snapshot/region.ts).

## The receiver's screen

| The card shows | It means |
| --- | --- |
| 62 % water left | MSV4 probe, soil reminder. Older probes say "moisture" |
| 4 days left | The plant is on the days reminder |
| Water now, yellow | Time to water |
| Water now, red and blinking | Overdue |
| Learning | The receiver does not know this pot yet. On the days reminder the number comes [at the first soil reading](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#when-a-card-gets-its-number); on the parents' receiver, 10 to 40 minutes later ([fixed, not flashed there](OPEN_WORK.md#open-items)) |
| Not in soil | An MSV4 probe is in air |
| Uncertain | Older probes: the probe was disturbed. Clears at the next watering. MSV4: only on the parents' receiver, for about 10 minutes after a restart |
| No reading | The last good reading is older than the receiver's limit, 65 minutes by default |
| Waiting | Nothing heard since the receiver started |

- Tap a card to see the probe's own numbers. Hold anywhere to open the brightness window.
- The battery symbol is yellow below 50 % and red below 25 %.
- **Sound:** the chime plays when a plant becomes overdue, then every hour until it is watered. It does not play at WATER NOW.
- **Quiet hours:** no sound from 8 pm to 10 am, US Pacific time. An alert that comes due overnight plays at 10 am. Without a clock the
  receiver stays silent.

## The MSV4 probe

- It measures, sends one report and sleeps, every 10 minutes. Below 3500 mV it does so every 30 minutes, and refuses Bluetooth updates.
- **The LED means one thing: this plant needs water.** It blinks in groups of three, about every 15 seconds, for WATER NOW and OVERDUE.
  The only other lights are one short flash when the probe starts, and 3 or 5 slow blinks if it restarts into update mode after a fault.
- The probe does not decide this. The receiver tells it, and the probe believes an answer for about an hour without hearing it again.
- The LED stays dark from 10 pm to 8 am Pacific time, and whenever the battery is at or below 3800 mV.

Code: [WaterStatus.h](../MSV4/arduino/MSV4_Moisture_BLE_Sleep/WaterStatus.h).

## The phone pages

| Page | Address | What it is for |
| --- | --- | --- |
| Receiver page | The receiver's own address, on the same WiFi | Status, History, Setup and Diagnostics |
| Hosted app | [msv2-plants.netlify.app](https://msv2-plants.netlify.app) | Plants and History, from anywhere. No settings |

- The hosted app is built from the receiver page's Status and History tabs, so its cards follow the same rules. It shows the receiver's
  answer from the last upload.
- After a receiver restart, the hosted app can show a probe that has gone silent as heard just now, until it is heard again
  ([fixed, not deployed](OPEN_WORK.md#open-items)).
- **Plant type.** Setup, plant asks for a card name, which can be anything ("Front window"), and a plant type, which is optional. The type
  box offers groups such as Succulent and Leafy houseplant, then narrows the list as you type. Tap a suggestion or use the arrow keys
  and Enter to choose it. Escape closes the list. The search shows when to check the soil if a source gives an interval.
  When a genus points to one care group, Setup and the card can show general advice without assuming a species.
  For example, typing `scindapsis` shows a likely match for Scindapsus and general aroid care. Choosing Satin pothos gives
  advice for *Scindapsus pictus*. The typed name stays intact unless you pick a suggestion.
  While you type, Setup shows just the suggestions. Tap the matched plant below the box to expand the care notes,
  more specific plant choices and sources.
  Under **Number of days**, tap a suggestion to fill the timer, or enter your own number. Only **Save to display** applies the change.
  The timer still says Water now when due, so check the soil first. Day suggestions appear on timer cards. Both reminder modes can show
  advice about how dry the soil should feel. Plant type never sets a moisture threshold or draws a target on the bar. The physical
  screen does not show the advice. See [the sources](../data/plant_moisture/README.md). Built 2026-12-30, on no receiver and not deployed
  ([open](OPEN_WORK.md#open-items)).
- A phone is linked to one household at a time. Scanning another receiver's QR code switches it.
- A change to the receiver page reaches the hosted app only after a rebuild and a Netlify deploy. See the [cloud README](../cloud/README.md).

## Without internet

The receiver keeps hearing probes, updating MSV4 cards, deciding when to water and telling the probes. Readings wait on the receiver and are
uploaded later. History charts need the cloud, on both pages.
