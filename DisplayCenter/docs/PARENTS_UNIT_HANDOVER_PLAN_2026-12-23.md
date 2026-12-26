# Parents' unit: which probes go, and what must happen first (2026-12-23)

Status, 2026-12-23 22:19 PST: **build two runs `timer-wifi-v2`, is on the home WiFi, uploads, and has its two timer
cards (10 days). Sound is off.** The timer is live in both cloud functions. No probe has moved.
Ready by the end of 2026-12-24.

Update, 2026-12-24 ~12:53 PST: at the maintainer's word both cards now use the soil rule (WATER NOW at 10 % water left) instead of
the 10-day timer, and the receiver runs `card-redesign-v2` (since 2026-12-25 ~00:11 PST). Setup, plant, Watering reminders switches a card back to days.

Goal (maintainer): build two (`MSV2D89A27858428`) and 2 probes, used outdoors, on the watering timer
("time since last watering") instead of the slope rule.

## Which probes

**Proposed: board 4 (sensor 13, Hoya) and board 2 (sensor 11, Dugtrio 5 cm).**

- Board 5 stays: it is not sealed, and it is the only board that can prove an image before a sealed one gets it.
- Boards 1 and 3 stay in the Dugtrio pot at 7 and 3 cm. That is the shallow/deep pair the pass/fail tests in
  `MSV4/docs/MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md` were written for.
- The 5 cm probe currently repeats the 3 cm one (replay of the live rule, 2026-12-23 19 h PST):

| Probe | Drying rate / reference | Water left |
|---|---:|---:|
| Sensor 10, 7 cm | 0.55 | 68 % |
| Sensor 11, 5 cm | 0.79 | 74 % |
| Sensor 12, 3 cm | 0.77 | 76 % |

Scale: 2163 g, 46 % of the added water left (dry soil's own moisture not measured).

Lost: the middle depth from here on, and the Hoya's tail from 24.5 kohm to its usual 79 kohm.

## The simple timer (maintainer's design, 2026-12-23)

Any watering restarts a clock that counts down the card's days. It is the backup until WATER NOW is sorted out.
`timerClock` in `slope.ts` and `SlopeRule.h` takes the latest of:

- the insertion into the pot;
- every step or merged pour, with no "blade pushed deeper" filter;
- a slower rise of at least 800 within 24 h;
- after any of these wettings, each hour the moisture number stays within 430 of its peak. Soaking rain holds the
  number up, so the countdown starts when it begins to fall.

The slope rule's own answer is unchanged. Checked: slope tests 60/60; C++ and TypeScript agree on 23,025 timer
statuses. Card setting: **10 days**. Board 5's pot reached WATER NOW after 9.8 days and was dry at 12.

Limits: a drizzle that raises the number by less than 800 does not restart it. Pushing the blade deeper can. It has
never been tested in real rain. The card says "Watered 0d ago" right after insertion, even without water.

## What the old timer did wrong (measured offline, before the change)

`MSV4/research/watering/msv4_timer_rewet_test.mjs` joins real dry hours to the real hours after a real watering:

| Sensor | Waterings tried | Clock restarted | Thrown out as "blade pushed deeper" | No step seen |
|---|---:|---:|---:|---:|
| 13 (Hoya) | 27 | 15 | **12** | 0 |
| 14 | 64 | 62 | 0 | 2 |
| 10 | 210 | 202 | 0 | 8 |
| 11 | 230 | 216 | 2 | 12 |

1. **A watering of a very dry pot can be ignored.** All 12 Hoya misses are at the dry end, from 15.6 kohm up
   (2026-12-21 10 h PST on). R times C there happens to equal its value just after a watering, and
   `keepClockThroughDepth` reads "R·C unchanged" as a depth change.
2. **A watering in the first 24 h after insertion is ignored** (`skipUntil = start + 24` in `runBalance`). This
   happened for real: the Hoya was watered about 20 minutes after insertion on 12-17, and six days later the rule
   still says "waiting for a watering". The timer has no fallback, so it would wait forever.
3. **Rain on soil that was already wet made no step, so it could not restart the clock.** Simulated on the Hoya and
   Dugtrio records: a refill of half or more within 6 h is seen; one of 10 % is seen only if it falls within about
   1-3 h, and not at all on the Dugtrio record; a 24 h soak on damp soil is mostly missed. The timer can therefore say WATER NOW in
   soaked soil after a rainy spell. No MSV4 probe has been rained on yet.

## The air value

The rule needs each probe's Cd in air, stored per receiver. Build two had neither and would use sensor 14's
23.78 pF. Added 2026-12-23 to `msv4_sensor_air_reference` for build two: 15.13 pF (sensor 11, the main receiver's
stored value) and 15.11 pF (sensor 13, from board 4's own hours in air on 12-16/17; the main receiver has no row for it).
Build two pulls them once over WiFi and keeps them on its flash. **Both confirmed on build two at 23:10 PST:
15.13 (sensor 11) and 15.11 (sensor 13), from the cloud.** Board 4 is weak even indoors: -95 dBm at build two, -87 at the
main receiver, against -68 and -56 for board 2. Board or spot not yet separated: compare both side by side before it goes.

## Steps

Update 2026-12-24 11:35 PST: board 4 is out of the Hoya pot and on the desk. Boards 4 and 2 run firmware 262206, verified
over BLE. Board 4 reads -62 to -68 dBm on the desk, so its weak signal on 12-23 was the spot, not the board (inferred
from one move). Steps 6 and 8 are open, and the epoxy check in step 7.
Step 9's WiFi removal is done (12:13 PST); the receiver runs `water-left-local-v2` and waits on the WiFi setup page. It hears
no probe there, so step 8 needs it on a network, or in local-only mode, first.

1. DONE 12-23 ~19:55 PST. Hoya watered with board 4 in it: 24.2 to 1.31 kohm.
2. DONE 12-23. Simple timer in `slope.ts` and `SlopeRule.h`; `receiver-snapshot` v54, `plant-dashboard` v33.
3. DONE 12-23. Build two flashed on COM4 (MAC `28:84:85:27:9a:d8`), no home WiFi in the image. WiFi setup fault found
   and fixed on the way: `ESP32_DISPLAY_FLASHING.md`.
4. DONE 12-23. On WiFi. Air values: see below.
5. DONE 12-23. Two cards, automatic, 10 days: sensor 13 and sensor 11, named Plant 1 and Plant 2 (renamed 12-24). Sound read back off.
6. DONE 12-25 (maintainer). 2131 g with board 2 in, 2103 g without. Weigh the Dugtrio pot, pull board 2 without disturbing the other two, close the hole, weigh again.
7. DONE 12-25: epoxy good on both (maintainer). Pull board 4. Rinse and dry both blades. Check the epoxy on board 4: its cure was never confirmed.
8. PARTLY DONE 12-25 00:30 PST: build two heard both probes in air (-58 and -62 dBm) and showed both out of the soil. Not tried in soil or with a
   watering on this build. The receiver was reset before it saved a full hour in air, so **Learn this pot again** is required for both plants at setup.
   The original step: both probes in damp soil, both cards on the timer, water one, see the clock restart.
9. Remove the home WiFi. At the parents', check signal at the real spots: board 4 was lost for hours outdoors on
   12-17 at about -97 dBm.

No probe firmware is flashed for this. Board 4 has the water blink; board 2 does not.

## Main receiver restart while away

It restarted itself on 2026-12-19 ~20:24 PST. `/cloud` reports `bootWasStallRestart: true`: the built-in restart
after 30 minutes without a successful upload. No MSV4 probe has a gap over 45 minutes around it.
