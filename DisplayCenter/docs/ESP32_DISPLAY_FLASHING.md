# ESP32 Display Flashing Notes

**FLASHED 2026-12-28 ~21:32 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, brightness, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-28 first-reading-v1`. The parents' receiver
still runs `card-redesign-v2`.

- A card gets its number at the first reading after a restart, or in a new pot
  ([how](MSV4_LOCAL_WATER_LEFT.md#when-a-card-gets-its-number)). It is the only change from `watering-clears-alert-v1`.
- Seen on the receiver: sensors 10, 14 and 12 went from "Waiting" to 49, 41 and 58 %, the same as before, within a second of their first
  reports at 21:34:37, 21:36:38 and 21:38:56. Stored hours kept, uploads work.
- For part of that second `/data` can still say "Uncertain", so the screen may show it for up to 2 seconds.
- A probe going from air into soil on the days reminder was tested on the PC only.
- Its source is the commit after 3637c7f. To go back: check out 3637c7f (`ble-20dbm-v1`) and flash it. The files on the receiver keep their
  layout.

**FLASHED 2026-12-28 ~21:03 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, brightness, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-28 watering-clears-alert-v1`. The parents'
receiver still runs `card-redesign-v2`.

- A watering ends an alert at the first wet reading ([how](MSV4_LOCAL_WATER_LEFT.md#how-fast-a-watering-ends-an-alert)). It is the only change
  from `ble-20dbm-v1`. No plant was asking for water, so that has not been seen on the receiver yet.
- Sensors 10, 12 and 14 came back at 49, 58 and 41 %, the same as before, with their stored hours kept. Uploads work.
- The three cards said "Uncertain" until 21:14:40, 11 minutes after the restart, although the receiver had already worked those numbers out from
  its stored hours. A card needs a reading heard since the restart, and the next calculation comes 10 minutes after the first. Not new here.
- Its source was not committed by itself. To go back: check out 3637c7f (`ble-20dbm-v1`) and flash it. The files on the receiver keep their
  layout.

**FLASHED 2026-12-26 ~17:02 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, brightness, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-26 ble-20dbm-v1`. The parents' receiver still
runs `card-redesign-v2`.

- Bluetooth is sent at +20 dBm in place of +9 ([why](BLE_REPEATER.md#making-it-stronger)). It is the only change from `second-review-v1`.
- `ble-beacon 20` printed `txPowerDbm=20 rawLevel=15`, and the PC heard it at a median of -27 dBm. There is no reading at +9 from the same spot,
  so the gain itself is not measured.
- Sensors 1, 10, 12 and 14 all reported within 7 minutes. The three MSV4 cards had their percent back after 11 minutes, within a point of
  before, with their stored hours kept.
- Reading the serial port for that test made the receiver slow afterwards: web answers took 2 to 4 seconds until a restart at 17:17. The build is
  not the cause ([why](#restart-after-the-serial-monitor)).
- To go back: check out 3658d83 and flash it. The files on the receiver keep their layout.

**FLASHED 2026-12-26 ~00:16 PST, main receiver** (time worked out from its uptime at 17:01; no record was made then): `Treebeard runtime build
2026-12-26 second-review-v1`, commit 3658d83, with the [six fixes](MSV4_LOCAL_WATER_LEFT.md#fixed-2026-12-26-main-receiver-only) and the two
days timer fixes.

**FLASHED 2026-12-25 ~22:32 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, brightness, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-25 phone-page-files-v1`, commit ea032f1. The
parents' receiver still runs `card-redesign-v2`.

- The phone page is built from [ui/phone_page](../ui/phone_page/README.md). It looks and works as before.
- After a restart, a card can show no percent for up to about 10 minutes. The receiver works the cards out every 10 minutes, and a probe
  first heard in between waits for the next time. Earlier builds do the same.
- To go back: check out a428cd5 and flash it. The files on the receiver keep their layout.

**FLASHED 2026-12-25 ~22:17 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-25 sketch-split-v1`, commit a428cd5. The parents'
receiver still runs `card-redesign-v2`.

- The sketch is split into [modules](RECEIVER_MODULES.md), and probe packets are read in one place, `src/ble/PacketDecoder.h`. No change to
  what the receiver does.
- To go back: check out 06dcf48 and flash it. The files on the receiver keep their layout.

**FLASHED 2026-12-25 ~21:25 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; layout, brightness and rotation unchanged): `Treebeard runtime build 2026-12-25 own-verdict-v1`, commit 06dcf48 plus this build tag.
The parents' receiver still runs `card-redesign-v2`.

- An MSV4 plant's answer is sent as `autoCal.verdict` and `autoCal.waterLeft`. The days timer has its own file and the retired
  drying-speed rule is gone. No change to what a card says, except a days-timer card in the minutes after a restart
  ([What the receiver sends](MSV4_LOCAL_WATER_LEFT.md#what-the-receiver-sends)).
- `plant-dashboard` v42 was deployed the same evening: the drying-speed series carries only its time and ratio.
- To go back: the `card-redesign-v2` image in `.arduino-build/parents-card-redesign-v2/` (local only). The files on the receiver keep their layout.

**FLASHED 2026-12-25 ~00:17 PST, main receiver** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device` reports
it; cards, brightness, rotation and sound settings unchanged): `Treebeard runtime build 2026-12-25 card-redesign-v2`, the same image as
build two below. Both receivers now run one build.

**FLASHED 2026-12-25 ~00:11 PST, build two** (COM4, MAC `28:84:85:27:9a:d8` read before the write; hash verified; `/device` reports it;
cards, sound off and brightness unchanged): `Treebeard runtime build 2026-12-25 card-redesign-v2`, commit 0c9a7fd plus the then-uncommitted
card redesign. No home WiFi details in the image. Exact source and image: `.arduino-build/parents-card-redesign-v2/` (local only). It heard both
of its probes in local-only mode (sensor 11 at -58 dBm, sensor 13 at -62 dBm, both shown out of the soil), then went back to its WiFi setup page at 00:31.

- Over `card-redesign-v1` it adds the fixes in 3ecf347 and 0aa69ae: gradual drying no longer reads as a pulled probe,
  a missed first day no longer leaves the card at 100 %, a days timer survives a switch to soil and back, and the phone page says when a
  "Learn this pot again" is saved on the receiver. `/data` shows `autoCal.receiverSlope.waterRuleVersion` 4 once a probe is heard.

**FLASHED 2026-12-24 ~23:25 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified; `/device`
reports it; cards, title, theme, brightness and touch calibration kept): `Treebeard runtime build 2026-12-24 card-redesign-v1`, commit
06c9f27 (so it includes simple-water-rule-v1 below) plus the then-uncommitted card redesign. Build two does not have the redesign: the maintainer
sees it on the main receiver first.

- New plant cards and title bar: [DISPLAY_CARD_REDESIGN_2026-12-24.md](DISPLAY_CARD_REDESIGN_2026-12-24.md). Smooth text, a large number, the battery
  as icon and percent, art of one height, an amber card when a plant needs water, and which plant that is in the title bar.
- Fixed on the way: names cut at 7 or more plants, a full bar on a plant that needs water at 13 or more, and overlapping text on a tapped card.
- 2,357,346 bytes, 111 KB less than the build before it: the art is stored at the sizes it is drawn.

**FLASHED 2026-12-24 ~23:14 PST, build two** (COM4, MAC `28:84:85:27:9a:d8` read before the write; hash verified; `/device` reports
it): `Treebeard runtime build 2026-12-24 simple-water-rule-v1`, commit 06c9f27. No home WiFi details in the image; settings kept; still on
its WiFi setup page. On that page it does not listen for probes, so its two cards have not been seen with the new rule. The same rule
runs on the main receiver, where the five cards came back within 8 minutes with their stored hours, 0.2 to 0.4 points from the numbers
before the flash (sensor 14: 100 before, 94 now, because the old rule had moved that pot's scale for bumps it thought it saw).

- One plain watering rule on the plant cards: a watering or rain is soil resistance under 60 % of its highest in the last day. Knocks
  and moved blades are no longer told apart from water, which took real rain out of the card
  ([HISTORY_WATERING_LINES_2026-12-24.md](../../cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md)). plant-dashboard v40 has the same rule.
- Each probe's stored hours are kept, and water left is worked out from them again once.
- On this chip `int32_t` is `long`, so `std::max(m.hour + 1, some_int)` passes the host tests and fails here. Compile the firmware
  before calling a header change done.

**FLASHED 2026-12-24, both receivers** (main ~14:52 PST on COM16, MAC `28:84:85:46:70:d8`; build two ~14:53 PST on COM4, MAC
`28:84:85:27:9a:d8`; each MAC read before the write, hash verified, `/device` reports it, settings kept): `Treebeard runtime build
2026-12-24 dashboard-cleanup-v1`. The phone page only, rebuilt at the maintainer's request ("clean up the whole dashboard"). The
physical screen and every rule are unchanged. The Netlify copy of the History page is regenerated but not deployed.

- History lost its experimental charts (soil-coupled capacitance, temperature-compensated FDC, bare-reference normalized FDC) and
  the ones Water left replaced or nobody reads: the MSV4 moisture number, fit residual, Cp, raw FDC counts and bare tank. Every
  column behind them is still stored.
- Measured resistance and resistance at 25 °C (2 %/°C, tip temperature) share one chart in a closed group, "Temperature correction",
  under Soil temperature, for the maintainer to watch the correction. Do not tune the coefficient to flatten a single day there:
  soil really does dry fastest around midday (`MSV4/docs/MSV4_SENSOR10_TEMPCO_CHECK_2026-10-27.md`).
- Charts are drawn at the screen's real width, so their text stays readable on a phone. Pointing at one chart marks the same moment on all.
- Status names the plants that need water. On an MSV4 card the bar is water left from 0 to 100 % with a mark at that plant's reminder.
  The physical screen still draws the older bar, where 0 % sits 30 % in from the left, so the two bars differ in length.
- Setup starts with the plants, saves only when something changed, and has Undo. Saving with a number
  out of range opens that plant and says so.
- Bench moved from the tab bar to a link in Diagnostics.

**FLASHED 2026-12-24, both receivers** (main ~12:51 PST on COM16, MAC `28:84:85:46:70:d8`; build two ~12:52 PST on COM4, MAC
`28:84:85:27:9a:d8`; each MAC read before the write, hash verified, `/device` reports it): `Treebeard runtime build 2026-12-24
history-as-measured-v1`. Changes to the phone page only:

- Setup, plant, Watering reminders: a choice between **Soil moisture** and **Number of days**. It is stored as
  `moisture.waterDays` alone (set = days, absent = soil), so the firmware and cloud rules are unchanged.
- History takes the reminder line from the card's setting (blank = 10 %, none on a days timer). It used to wait for the probe's
  live reading, so for up to 10 minutes after a restart, and always on timer cards, it drew the retired drying-speed rule's 25 % lines.
- History no longer smooths anything: moisture and battery percent are per reading, and the 12 h trend line, the Smoothing
  panel and the Hide smoothed / Hide raw buttons are gone.

Settings were kept on both. Build two's two cards were then moved from the 10-day timer to the 10 % soil rule; it still waits on
the WiFi setup page with its sound off. The Netlify copy of the History page is regenerated but not deployed.

**FLASHED 2026-12-24 ~12:14 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-24 shared-time-axis-v1`. It is water-left-local-v2 with one change to
the phone page: every History chart draws on the same time axis, from the first reading in the selected range to the end of
the range. Before, Water left and Drying speed used the selected range and the other charts their own first and last reading,
so the dates did not line up. UI settings were kept. The Netlify copy of the History page is regenerated but not deployed, and
the parents' unit was not flashed with it.

**FLASHED 2026-12-24 ~12:01 PST, build two** (COM4, MAC `28:84:85:27:9a:d8` read before the write; hash verified; `/device`
reports it): `water-left-local-v2`, the main receiver's build (next entry), because it will be on WiFi at the parents'.
Home SSID absent from the image. Cards, sound off, brightness and the flipped screen were kept. Home WiFi removed at 12:13
(`DELETE /wifi`); it now waits on the WiFi setup page.

- After any restart an MSV4 card can read "Timing uncertain" for up to 10 minutes after its probe's first packet: the
  receiver recalculates every 10 minutes and the first pass can run before that packet. Seen here on sensor 11, clear at
  the next pass (12:11:34).

**FLASHED 2026-12-24 ~09:59 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-24 water-left-local-v2`. Two changes:

- MSV4 cards show WATER NOW at 10 % water left, worked out on the receiver
  ([MSV4_LOCAL_WATER_LEFT.md](MSV4_LOCAL_WATER_LEFT.md)). Migration 048, receiver-snapshot v58 and plant-dashboard v37 went
  live first.
- A Bluetooth scan that has used up memory ends early, so uploads are no longer skipped
  ([RECEIVER_UPLOAD_STALL_BLE_HEAP_2026-12-24.md](RECEIVER_UPLOAD_STALL_BLE_HEAP_2026-12-24.md)).

UI settings, WiFi and the stored hours of every MSV4 probe were kept.

**FLASHED 2026-12-24 ~00:25 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-24 water-shows-at-once-v1`. A watering fills an MSV4 card in the hour
it happens, even after a false "knock" (`SlopeRule.h`, `SlopeLocal.h`; the cloud has the same, receiver-snapshot v57 and
plant-dashboard v36), plus the larger tapped card for one or two plants. Cards, WiFi, sound and brightness kept.
Record: `MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md`, last section.

**FLASHED 2026-12-24 ~00:12 PST, build two only** (COM4, MAC `28:84:85:27:9a:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-24 timer-wifi-v3-menu`. It is timer-wifi-v2 plus one display
change: with one or two plants, a tapped card uses size-2 text over the whole sprite band (`drawDetailLargeRows`). Before,
the size-1 rows sat in the top half and "Raw osc" ran into its value. Three or more plants draw as before. Checked by
drawing the firmware's own functions on a PC; not yet confirmed on the panel. Source:
`.arduino-build/parents-timer-wifi-v3-menu/`. Its cards are now Plant 1 and Plant 2. The working tree has the same change.

**FLASHED 2026-12-23 ~22:41 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-23 slow-phase-v2-wifi`. It is slow-phase-v2 plus the WiFi setup fix
described in the next entry. WiFi, cards and sound kept. The fix was benched on build two, not on this receiver.

**FLASHED 2026-12-23 ~22:28 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; flash hash
verified; `/device` reports it): `Treebeard runtime build 2026-12-23 slow-phase-v2`. It is slow-phase-v1 with two fixes in
`SlopeRule.h`: a large fall in ln(R/C) is always a watering, and a watering is still seen when a restart loses the hour
after it. Both cloud functions have the same fixes (receiver-snapshot v56, plant-dashboard v35).

- **It does not have the WiFi-setup fix of timer-wifi-v2.** That was in the working tree by then, but not approved for this
  receiver, so the image was built from `.arduino-build/main-slow-phase-v2/`, the tree without it. The working tree's own
  build tag also reads slow-phase-v2: give the next main build a new tag.
- Record: `MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md`.

**FLASHED 2026-12-23 ~22:18 PST, build two only** (COM4, MAC `28:84:85:27:9a:d8` read before the write; hash verified;
`/device` reports it): `Treebeard runtime build 2026-12-23 timer-wifi-v2`. It is simple-timer-v1 (below) with the WiFi
setup fixed. Source: 177fbdb plus `.arduino-build/parents-timer-wifi-v2/source-on-177fbdb.patch`. The same fix is in the
working tree's source. The main receiver got it at 22:41 PST.

- **Fault (maintainer):** after a mistyped network name or password, the screen stayed on WiFi Setup and the hotspot
  could not be found.
- **Cause:** the setup hotspot shares one radio with the retries of the saved network. The first retry, 60 s after the
  hotspot opened, called `WiFi.begin()` with auto-reconnect on. For "network not found" and most password failures the
  ESP32 core then starts the next attempt at once, so the radio scanned other channels without a pause.
- **Fix:** auto-reconnect is off while the hotspot is up; one attempt a minute, stopped after 12 s. A network that has
  never joined skips the two retry restarts, so the hotspot opens in about 20 s instead of 62 s, and the screen says
  whether to check the name or the password.
- **Second fault, found while testing:** retries stopped while any phone was on the hotspot. A phone that rejoins by
  itself after a power cut would have kept the receiver offline. They now wait only while the setup page is open.

Bench on build two, a PC joining the hotspot as the phone, bad network faked in RAM:

| Case | Old | Fixed |
|---|---|---|
| Joining after the first retry | never in 35 s, 12 tries | 2 s, first try (no retry had run) |
| Wrong name | - | hotspot at 20 s; "check the name" |
| Wrong password | - | hotspot at 20 s; "check the password"; 39 of 40 pings |
| Idle phone through a retry | - | 162 of 187 pings |
| Setup page open at retry time | - | retry held off; 21 of 21 page loads |
| Network back after an outage, phone counted on the hotspot | not tested | rejoined on retry 2, no restart |

Not tested: a real router power cut. The settings lock 15 minutes after a restart still applies on the hotspot.

**FLASHED 2026-12-23 ~21:53 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; flash hash
verified; `/device` reports it): `Treebeard runtime build 2026-12-23 slow-phase-v1`. On top of simple-timer-v1: WATER NOW
after 3 days at or under 25 % of the cycle's fastest drying speed with little water left, the 14-day reminder only when
dry, water left read from the watering on, and an alert that outlives the 30-day record. Both cloud functions and the
Netlify History page were deployed the same evening. Build two NOT updated: it runs on the timer.
Record: `MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md`.

**FLASHED 2026-12-23 ~20:07 PST, build two only** (COM4, MAC `28:84:85:27:9a:d8` read before the write; flash hash
verified; boot serial printed the tag): `Treebeard runtime build 2026-12-23 simple-timer-v1`. On top of
plant-setup-v1, a card on the watering timer restarts on any watering, starts at insertion, and holds at full while
soaking rain keeps the moisture number up. The slope rule is unchanged. The main receiver still runs plant-setup-v1;
online it gets the new timer from the cloud. Record: `PARENTS_UNIT_HANDOVER_PLAN_2026-12-23.md`.

**FLASHED 2026-12-16 ~22:20 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write;
flash hash verified; `/device` reports it): `Treebeard runtime build 2026-12-16 page-gzip-v1`. It is tempk-033-v1
with two changes:

- **Phone page gzip + ETag.** Refreshing the page over IP froze the panel for 5-10 s, sometimes a fraction
  of a second: `GET /` runs in `loop()`, which also draws the display, and `send_P()` returns only after
  the whole 227 KB page is on the wire (measured here: 0.5 s curl, 1.1 s Chrome; longer on a weaker link).
  Now `/` and `/app` send a generated gzip copy (`MobileAppPageGz.h`, 74 KB, from
  `scripts/gzip_mobile_page.py`, which `arduino_display.ps1` runs before every compile) with
  `Cache-Control: no-cache` and an ETag from the page's FNV-1a hash, so a refresh revalidates to a 304.
  The firmware hashes its page at boot and serves the gzip copy only if it was made from that source;
  otherwise raw, with a serial warning. Measured after the flash: first load 73,944 B in 0.17-0.23 s;
  a refresh with the ETag 304 / 0 B in 0.12 s; Chrome reload 300 B over the wire, HTML done at 179 ms;
  decompressed page byte-identical to the old one.
- **9f0985e `SlopeRule.h`** (calibrated heat excursions kept in Water Left history), committed earlier
  the same day but not flashed until this build. `verify_slope_rule_cpp.mjs` and `verify_slope_local.mjs`
  passed before the write.

Also measured, not changed: the web server serves one connection at a time and waits up to 5 s
(`HTTP_MAX_DATA_WAIT`, an unguarded `#define` in core 3.3.11) on a connection that sends nothing; three
such idle sockets delayed `/ping` 14.9 s. That delays web requests, not the panel (`handleClient()`
returns while it waits). Internal free heap after boot swings 16-60 KB, largest block 5-31 KB, as on
earlier builds; config pull is gated at 40 KB and succeeded at 337 s uptime.

**FLASHED 2026-12-16, both receivers** (MAC read before each write: main `28:84:85:46:70:d8` on COM16,
build two `28:84:85:27:9a:d8` on COM4; both verified the flash hash; boot serial on each printed the tag):
`Treebeard runtime build 2026-12-16 tempk-033-v1`. It is settle-floor-v1 with two changes:

- The local slope rule's R/C temperature coefficient goes from 0.012 to 0.033, the same as `slope.ts`. Record:
  `MSV4/docs/MSV4_RC_TEMPCO_VS_SCALE_2026-12-16.md`.
- The phone page's learning text now reads "Learning · water once to start". The physical display still says
  LEARNING.

Main receiver: back on Wi-Fi with the cloud. Build two: local-only mode, as before. Compiles at 2,409,402 B (76 %).

**December 15, build two.** USB serial and `esptool read-mac` both matched
`28:84:85:27:9a:d8` on COM4. The standard upload wrapper passed its pre-flash checks, compiled
2,409,386 bytes, and verified the application flash hash. After reboot, `/device` over the receiver's
own Display-Center access point reported `MSV2D89A27858428`, `settle-floor-v1`, and local-only
mode. `/sound` still reported disabled. Both receivers now run this build including quiet hours,
the water beacon, the December 14 pot-move/dry-soil changes and the six-hour wet-floor rule.

Use this when reflashing the wall-powered ESP32-S3 display receiver.

Builds omit the private `WiFiCredentials.h` by default. Pass `-IncludeWifiCredentials` to
`arduino_display.ps1` to embed the local header deliberately. Phone-provisioned WiFi continues
to come from the receiver's saved settings. Private builds use a separate build directory.

**FLASHED 2026-12-15, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write; `/device` reports it; checked in a browser on sensor 14, 30 days): `Treebeard runtime build 2026-12-15 settle-floor-v1`. It is
history-top3-v1 plus the local rule's water-left floor ignoring the first 6 h after a watering (`settleH`, same in
`slope.ts` and `msv4_slope_rule.py`) and a new water-left hint (one scale per pot; the cloud draws the history
rebased). Record: `MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md`, "One scale per pot ...". Build two NOT updated.

**FLASHED 2026-12-15, main receiver only, superseded the same day by settle-floor-v1** (COM16, MAC `28:84:85:46:70:d8` read before the write; `/device` reports it; checked in a browser on sensor 14, 7 days): `Treebeard runtime build 2026-12-15 history-top3-v1`. It is
water-left-days-v1 with the History tab reordered (maintainer: "make watering rate metric a different color and have
it at the top with the water left level as the top 2 things and then take temp out and put that as 3rd"): water left,
drying rate (now violet `#a78bfa`), then the temperature chart (blade-tip NTC on MSV4, die on MSV3), all three above
and outside the dropdowns. Build two NOT updated.

**FLASHED 2026-12-15, main receiver only, superseded the same day by history-top3-v1** (COM16, MAC `28:84:85:46:70:d8` read before the write; `/device` reports it; checked in a browser on sensor 14, 7 days): `Treebeard runtime build 2026-12-15 water-left-days-v1`. It is
cycle-marks-v1 plus (1) the local slope rule's water-left wet floor now also follows the shown 6 h median, so the
curve reads 100 % right after a watering instead of over 100 % for ~10 h (same change in `slope.ts`, cloud
receiver-snapshot and plant-dashboard redeployed the same day; record in
`MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md`, "The wet floor follows the curve"); (2) a "days" row under the
History water-left chart, one tick per whole day after each cycle mark (maintainer: "add like ticks on the bottom
that show days since detected waterings"). `verify_slope_rule_cpp.mjs` and `verify_slope_local.mjs` pass on the
regenerated fixtures. Build two NOT updated.

**FLASHED 2026-12-15, main receiver only, superseded the same day by water-left-days-v1** (COM16, MAC `28:84:85:46:70:d8` read before the write; `/device` reports it; checked in a browser on sensor 14, 7 days): `Treebeard runtime build 2026-12-15 cycle-marks-v1`. It is
history-groups-v1 plus vertical cycle marks on the water-left and drying-rate charts (maintainer: "add a vertical
'watering detected' line so its easier for me tosee whats going on"). Solid green = a watering the slope rule counts
(a depth step that `keepClockThroughDepth` removes is not marked); dashed grey = the probe went into soil (segment
start that is not a watering). The marks come from the cloud (`plant-dashboard` `cycleMarks`, from
`water-left-history.ts`, redeployed the same day), so this needs the cloud; a receiver without it shows the charts
without lines. The water-left chart is no longer clamped to 0-100, so the post-watering peak above 100 % (wetter than
the wet floor) is visible; the card still clamps. Build two NOT updated.

**FLASHED 2026-12-15, main receiver only, superseded the same day by cycle-marks-v1** (COM16, MAC `28:84:85:46:70:d8` read before the write; `/device` reports it, the served page has the three groups): `Treebeard runtime build 2026-12-15 history-groups-v1`. It is
water-left-history-v1 with the History tab's charts in three dropdowns (maintainer: "can we orginize them into
dropdowns, like raw and metrics?"). Water left stays on top. **Metrics** (open by default): moisture, drying rate,
Rsoil at 25 °C, the MSV3 temperature-compensated and bare-reference charts, the soil-coupled reading. **Raw
signals** (closed): Rsoil as measured, Cd, Cm, fit residual, Cp, raw FDC, bare-tank FDC. **Device** (closed):
battery, die temperatures, signal. A group with no chart for the selected probe hides itself; open/closed is kept
per browser. Every element id is unchanged; it compiles at 2,403,486 B (76 %).

**FLASHED 2026-12-15 ~13:00 PST, main receiver only** (COM16, MAC `28:84:85:46:70:d8` read before the write):
`Treebeard runtime build 2026-12-15 water-left-history-v1`. `/device` reports that build with the cloud enabled.
It is depth-clock-v1 below plus a History-tab chart at the top: "Water left · from soil R/C (the card's
number)", served by plant-dashboard v21 with the drying rate (`water-left-history.ts`). The same minute the cloud
went to receiver-snapshot v48 (water-left hold and card percent, depth-step clock, per-card lines, NOT IN SOIL flag)
and plant-dashboard v21. Checked on the receiver at ~13:10: sensor 14's card 63.7 % (water left; 88 % on the
slope rule before), sensors 10/11/12 LEARNING (Dugtrio, unwatered). Build two was not connected and keeps its old
build. The History chart itself was not opened by me (a direct API test would mint a new share token).
Compiles at 2,400,270 B (76 %).

**Built 2026-12-15, superseded by the line above:** `Treebeard runtime build 2026-12-15 depth-clock-v1`. It is
water-left-v1 below plus the depth-step clock: a rise that the water-left classifier labels a wetward depth
step (R·C steady, the blade pushed deeper) no longer restarts the slope rule's watering clock
(`keepClockThroughDepth`; record in `MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md`, "Outside review").
Checks: `verify_slope_rule_cpp.mjs` matches slope.ts on 14 records + 48 disturbed copies (101,268 hours,
21,801 statuses), including two simulated-push fixtures; `verify_slope_local.mjs` passes; it compiles at
2,397,806 B (76 %) with the regression gate passing.

water-left-v1 (superseded by the line above, never flashed) carries everything
built since the last flash (water-card-v3 and earlier) plus the water-left check on the MSV4 slope rule
(`MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md`, "Built, December 15"):
- `SlopeRule.h`: water left from temperature-corrected R/C; WATER NOW also needs water left <= 25 %; the OK
  card percent is water left; the per-plant line (LEVEL).
- The card editor has a "Water-now line" field on auto cards (`moisture.waterLine`, 5-60 %, blank = 20).
  The sketch caches it per sensor for `SlopeLocal.h` and sends it to the cloud as `&lines=11:30` on the
  autocal pull. `/data` `receiverSlope` gains `waterLeft` and `level`.
- Checks: `verify_slope_rule_cpp.mjs` matches slope.ts on 12 records + 48 disturbed copies (97,656 hours,
  20,715 statuses, plus the 35 % line); `verify_slope_local.mjs` passes; it compiles at 2,396,442 B (76 %)
  with the regression gate passing.

## Build-two receiver (second DisplayCenter, V2 enclosure)

There are now two receivers. Identify them by chip MAC (`esptool read-mac`), not by COM port:
the main receiver is `28:84:85:46:70:D8` (historically `COM16`); the build-two board is
`28:84:85:27:9a:d8`.

**2026-12-08 ~20:00 PST: main receiver only** (MAC `28:84:85:46:70:d8`, COM16, checked before the
write) runs `Treebeard runtime build 2026-12-08 slope-local-v2`. `/device` reports that build; cloud
uploads return 200. At 20:22 its own rule took sensor 14's air Cd from the cloud (23.7825 pF) and
said "waiting for a watering", as it must with a record that starts at the flash. The cards still
show the cloud's answer. Build two is still on water-balance-v1.

**Flashed 2026-12-08 ~21:50 to both receivers:** `slope-local-v3`, with four fixes from a review the same
night (each reproduced on the host first, then fixed; see "Review fixes" below). v1, built earlier and
never flashed, lost a probe's air reference on day 30.

The slope-local builds add the MSV4 slope water-now rule on the receiver itself, for a unit set up in
local-only WiFi mode (which never pulls the cloud's answer) or one whose cloud answer is stale.
- **Files:**
  - `SlopeRule.h` is a C++ port of receiver-snapshot's `slope.ts` and the parts of `runBalance` it
    reads.
  - `SlopeLocal.h` holds the hourly record, the clock and the publishing.
- **Parity:** checked on the host by `DisplayCenter/tests/verify_slope_rule_cpp.mjs` (g++, every
  cloud fixture, hour by hour and at cut-off statuses with bounds). It matches.
- **What a card shows:** `copyAutoCalState()` shows the receiver's own answer for an MSV4 sensor when
  the cloud's is not fresh (no successful pull in 40 min). Otherwise the cloud's stays.
- **`/data`:**
  - `autoCal.fromReceiver`
  - `autoCal.receiverSlope`: the receiver's own reason, verdict, percent, ratio, air Cd, hours
    stored and clock state, even while the cloud's answer is shown.
- **Storage:** LittleFS `/slope-<id>.bin` (30 days of hours, 16 B each, up to 8 MSV4 sensors) and
  `/slope-clock.bin`.
- **The clock:**
  - The receiver has no wall clock, so the rule runs on its own.
  - After a restart, the time it was off is measured from the first known probe's wake counter x that
    probe's learned ms per wake.
  - If no probe can tell within 30 min, the time off counts as zero. That can only make WATER NOW
    later.
- **Air reference:**
  - The cloud row now carries `airCdPf` (receiver-snapshot v43), which the receiver keeps.
  - Otherwise a probe needs 3 h powered in air in range of the receiver before its first insertion.
    The rule learns the air Cd from those hours, and since v2 the receiver keeps it in the sensor's
    file. In v1 it was lost when those hours left the 30-day record, and an OVERDUE pot then read
    UNCERTAIN "no air reference".
  - A value the cloud sends later replaces the learned one.
  - `/data` `receiverSlope.cdAirSource` is one of:
    - `auto`: from air hours still in the record;
    - `learned`: kept from those hours after they left the record;
    - `cloud`: sent by the cloud;
    - `none`.
- **A watering older than the record:** when the last watering it saw leaves the 30-day record with
  none since, the receiver keeps saying OVERDUE (the cloud, keeping every hour, says the same). v1
  showed "waiting for a watering" for a day while the hours before that watering left the record.
- **Over time, on the host:** `DisplayCenter/tests/verify_slope_local.mjs` runs `SlopeLocal.h` with
  an in-memory LittleFS against a simulated probe for 50 days: 6 h in air, three weekly waterings,
  then none. It checks:
  - WATER NOW, then OVERDUE, and OVERDUE through day 50;
  - the learned air Cd kept past day 30 and through a restart;
  - a 2 h restart measured from the probe's wake counter (119 min);
  - a watering after the restart reading OK;
  - a cloud air Cd replacing the learned one.

  Each v1 behaviour, put back, fails it.
- **Build checks:** v3 compiles at 2,363,666 B (75 %); all receiver regression checks pass.
- **Review fixes (v3):**
  - **A watering from before a long absence:** with the probe silent 100 h after day 35, v2 said
    OVERDUE from the watering before the silence; the rule (and the cloud) says "waiting for a
    watering" in the new period. v3 forgets a remembered watering once the period's start is in the
    record, and answers exactly as the rule does for two weeks after.
  - **Air reference kept too early:** v2 kept the first value it could form (3 air hours). With 3 h at
    13 pF then 7 h at 15 pF it kept 13; the rule's median is 15. v3 keeps it only once the probe is in
    soil (`SlopeRule.h` `autoAirCdFinal`).
  - **A save cut short:** v2 removed the good file before renaming the new one, and deleted the new
    one if the rename failed: a power cut there, or a failed rename, lost the whole record (0 of 120
    hours after a restart). v3 writes the new file first, the loader takes a complete `.tmp` over the
    main file, and a leftover `.tmp` is put in place before it could be overwritten. Same for the clock
    file.
  - Host test: `verify_slope_local.mjs` adds the three cases; each v2 behaviour, put back, fails it.
    `verify_slope_rule_cpp.mjs` still matches `slope.ts` on all 33,360 hours.
- **Flash of v3 (2026-12-08 ~21:50):** main receiver (COM16, MAC 28:84:85:46:70:d8) first: `/device`
  reports the v3 build; first upload HTTP 200 about 29 s after boot, through `receiver-snapshot` with
  the 047 change. The v2 record survived: sensor 14's slot loaded and its wake counter measured the
  time off (`clock: probe`, `timeOffMin: 4`), which needs the stored slot; air Cd 23.7825 pF (cloud),
  "waiting for a watering". Then build two (COM4, MAC 28:84:85:27:9a:d8, default build without
  `WiFiCredentials.h`): boot log shows the v3 build, `0 stored sensor(s)`, still in first-time setup
  with BLE deferred, as it was left. Its local-only test needs setup finished in local-only mode.
- **`default-air-v1` (2026-12-09):** the global default air Cd (see MSV4_WATERING_MODEL_TEST_2026-12-07.md,
  "Default air Cd"). Flashed to build two only, as the FORCED first-time setup build, at the
  maintainer's request to return it to setup mode. Boot log: `forced setup mode; no saved phone setup
  choice found`, BLE deferred. Its storage still holds sensor 14's test record (`1 stored
  sensor(s)`). Later on 12-09 (maintainer's go) `receiver-snapshot` with the default was deployed, and
  the main receiver (COM16, MAC 28:84:85:46:70:d8) was flashed with the normal `default-air-v1`
  build: `/device` reports it and uploads return HTTP 200.
- **`unsmoothed-v1` (2026-12-11):** display moisture is no longer smoothed (maintainer's request; see
  DISPLAY_MOISTURE_UNSMOOTHED_2026-12-11.md). Main receiver (COM16, MAC 28:84:85:46:70:d8), normal
  build: `/device` reports it and `/data` shows `moisture == measuredMoisture`. Build two (COM4, MAC
  28:84:85:27:9a:d8), FORCED first-time setup build without `WiFiCredentials.h`: boot log shows
  `unsmoothed-v1`, `forced setup mode; no saved phone setup choice found`, BLE deferred.
- **`brightness-steps-v1` (2026-12-11):** hold window rebuilt (- / + steps instead of the slider,
  value and level bar between them, Flip no longer overlapped by the percentage, even bottom
  buttons); expanded card shows signal bars and no Range row. Main receiver only (COM16, MAC
  28:84:85:46:70:d8): `/device` reports it. Build two stays on `unsmoothed-v1` until the
  maintainer has the kinks worked out.
- **`review-fixes-v1` (2026-12-11):** from an outside code review, each claim checked against the
  source first. A touch press needs real pressure (XPT2046 1.4 keeps the last X/Y when pressure
  is 0), retries are bounded at 4, and then the touch is ignored until the finger lifts. A
  long-press no longer swallows a slow tap inside the hold window. The water alert is served
  while the hold window is open. The animation tick marks the display busy only when it drew a
  frame, and an age-due history commit waits at most 15 s for display quiet. Adds the temporary
  `GET /backlight-test?hz=N`. Main receiver only (COM16, MAC 28:84:85:46:70:d8): `/device`
  reports it.
- **`backlight-levels-v1`, `backlight-suspects-v1`, `backlight-1khz-v2` (2026-12-11):**
  - The maintainer clarified that the stripes stay while the saved brightness is below 100%,
    everywhere on screen. They start at the first press of -.
  - Sweeps run after the receiver had been up a while, all showing stripes:
    - Levels 90 to 5% at 600 Hz.
    - Bluetooth scan paused.
    - Wi-Fi modem sleep off.
    - Both together.
  - The earlier "clean at 300/600 Hz" sweep began 12 s after a boot, and only its first ~36 s were
    clean. That result does not hold, so 600 Hz was reverted.
  - `backlight-1khz-v2`: 1000 Hz again, plus the test endpoints `?levels=1` and `?suspects=1`.
  - Main receiver only.
- **`backlight-600hz-v1` (2026-12-11):** the backlight PWM went from 1000 to 600 Hz.
  - In the on-screen sweep at 10% (`/backlight-test?cycle=1&pct=10`, now able to dim for the cycle
    only), the maintainer saw no stripes at 300 or 600 Hz. Stripes appeared from 1500 Hz up.
  - `/backlight-probe` measured 600.0 Hz (period 1666.7 µs). High time is 4.87 µs at 5%, 16.2 µs at
    10% and 416.6 µs at 50%.
  - Main receiver only. Build two still runs 1 kHz on `unsmoothed-v1`.
- **A/B, 2026-12-11:** the main receiver was put back on `default-air-v1`, built from commit
  7a0c71a in a separate worktree, which is the firmware from before any 12-11 change. This tests
  the maintainer's report that dimming had no lines before. The 12-11 work stays in the working tree
  (`backlight-probe-v1`) and goes back on afterwards.
  - **Result:** the maintainer saw the same stripes on `default-air-v1`, so they predate every
    12-11 change.
  - The main receiver went back on `backlight-probe-v1`, verified on `/device`.
- **`backlight-probe-v1` (2026-12-11):** `backlight-cycle-v1` plus a temporary
  `GET /backlight-probe[?pct=N]`. It reads GPIO11's own pad against the CPU cycle counter for 20 ms
  (~140 ns per sample).
  - Measured on the main receiver:

    | pct | high time (µs) | period (µs) |
    |---|---|---|
    | 5 | 2.81-2.95 | 1000.0 ± 0.1 |
    | 10 | 9.7-9.9 | 1000.0 ± 0.1 |
    | 20 | 39.9-40.1 | 1000.0 ± 0.1 |
    | 50 | 249.9-250.1 | 1000.0 ± 0.1 |

    No stray edges. This is exactly the curve in `brightnessPercentToDuty()`, which is unchanged
    since 2026-08-12, so the gate signal is what the August firmware produced.
  - The lines are vertical stripes travelling left to right, along the panel's scan in landscape.
    That points at the slow turn-off of the light pulse (R8 = 100k) beating against the panel's
    refresh, not at the firmware signal.

  Main receiver only.
- **`backlight-cycle-v1` (2026-12-11):** `reliability-v1` plus a temporary
  `GET /backlight-test?cycle=1`. It steps the backlight PWM through A 1000, B 300, C 600, D 1500,
  E 2000, F 3000, G 5000 and H 10000 Hz, 8 s each, with the letter drawn top-left, then returns to
  1 kHz. Nothing is saved.
  - Unchanged since August: the backlight drive (1 kHz, 10-bit, squared curve, 1% floor), the
    display init and library, and the 32 ms touch polling.
  - Working hypothesis: the lines are the slow Q1 turn-off strobe (R8 = 100k) beating against the
    panel refresh.

  Main receiver only (COM16, MAC 28:84:85:46:70:d8).
- **`reliability-v1` (2026-12-11):** fixes from a second outside review, every claim checked
  first. See [RECEIVER_RELIABILITY_REVIEW_2026-12-11.md](RECEIVER_RELIABILITY_REVIEW_2026-12-11.md).
  - A router outage at boot no longer stops collection. The setup AP runs as AP+station with BLE
    on, retries the saved network every minute, and switches back in place.
  - Journal recovery keeps every valid record.
  - LittleFS never auto-formats a partition that holds data. `POST /format-storage` does it on
    purpose.
  - The stall reboot threshold is 3 sync intervals.
  - The admin window uses a 64-bit deadline.
  - Compact uploads carry freshness and fault fields.
  - Settings files are written atomically.
  - The bench view ignores end-of-scan re-reports.
  - A failed slope save is retried.
  - Cards redraw when a reading goes stale.

  Main receiver only (COM16, MAC 28:84:85:46:70:d8): `/device` reports it.
- **`slope-local-v4`, built 2026-12-08 ~23:40.** On build two (COM4, MAC 28:84:85:27:9a:d8, local-only
  mode) since ~23:50; the main receiver stays on v3, which already has the title it wants.
  - Local-only restart, measured 12-09 on build two:
    - After boot the rule ran at once (no 30-minute wait).
    - First try (reset after one sensor-14 reading, mid-hour): 0 stored sensors. As designed, only
      finished hours are kept.
    - Second try:
      - Sensor 14 heard at 00:16:57 and 00:26:57; the hour closed at local 7,200,000 ms.
      - Reset at 00:33. Boot: `1 stored sensor(s); clock waiting for a probe to measure the time off`.
      - The rule ran 3 s after sensor 14's next wake (00:36:57), i.e. the clock was measured by the
        stored probe.
    - Not yet seen: an air reference learned and kept by a local-only unit. Sensor 14 went into soil
      before this unit's record started, so this unit has no air hours for it.
  - Default title "Plant Monitoring Center" (maintainer). It replaces "Display Center", which stays the
    app's name on the setup screen and the phone manifest. On boot a saved title still at an earlier
    factory default ("MSV2 Garden" or "Display Center") is moved to the new default and the ui
    version is bumped. A title someone typed is not touched. Checked on the host against ArduinoJson
    7.4.3 (four cases).
  - Seen on build two after setup in local-only mode: it had a saved clock but no stored probe, and
    then held every reading for the full 30-minute timeout, because only a stored probe can measure
    the time off. With no stored probe the clock now starts at once. A new host case covers this and
    fails with the old line.

**Status 2026-12-07 night: both receivers** (main on COM16) runs `Treebeard runtime build 2026-12-07
water-balance-v1`: window-states-v2 plus the cloud row's `soonerThanUsual` (the MSV4 water-balance
model's soft failsafe, receiver-snapshot `water-balance.ts`). When set, the card's watered row reads
"Only Nd since water" and an overdue card is shown in a steady colour with no blink or buzzer; the
advice is unchanged. `/data` carries `autoCal.soonerThanUsual`. The MSV4 model itself needs no
receiver change (the cloud places dryBound/wetBound around the latest reading), so build two runs it
too. Build two (parents, MAC 28:84:85:27:9a:d8, on COM4 that night) was flashed with the same
water-balance-v1 the same night, from the default build without `WiFiCredentials.h`; its serial boot
log showed the build tag and first-time setup (open `Display-Center` AP), as it was left on 11-21.

Before that, **2026-12-07 ~19:50 PST: main receiver only** (COM16; identified by its sensor 1 traffic) runs
`Treebeard runtime build 2026-12-07 window-states-v2`. A card advises only from a recent valid
MEASUREMENT (`moistureStale()`; fault packets no longer keep an old blink alive), and says
LEARNING until the cloud has learned the pot and UNCERTAIN after a disturbance (the cloud row's new
`uncertain`); neither gives a percent, colour or blink. Below the learned line it says WATER NOW,
with the warning colour and blink. (v1, flashed ~18:25, said WINDOW OPEN there; the maintainer read
it as a physical window being open, so v2 went back to WATER NOW.) `/data` now carries `moistureAgeMs`, `sensorFault`, `moistureStale`
and `autoCal.uncertain`; verified on the live page after the flash. Build two (parents) not flashed.

**Status 2026-12-07 ~11:30 PST: main receiver only** (COM16; its page at 10.0.0.35 reported the
new tag after the flash) runs `Treebeard runtime build 2026-12-07 msv4-battery-4080-v1`:
`MSV4_BATTERY_FULL_MV` 3820 -> 4080 in the firmware and `MobileAppPage.h`, for the R13 4.42 M
rework (VBAT_OV ~4.1 V) on every MSV4 board. Board 5 / sensor 14 at 4117 mV reads 100 %; the old
3820 mV plateau now reads 52 %. Build two still runs `no-clear-history-v1` (3820); it only
matters there if MSV4 probes report to it.

**Status 2026-11-21 ~20:30 PST: ready to hand over to the maintainer's parents.** Cloud receiver
ID `MSV2D89A27858428`, its own household. Both receivers now run `Treebeard runtime build
2026-11-21 no-clear-history-v1` (the History tab's "Clear All History" button is gone). Build two's
copy was compiled with the gitignored `WiFiCredentials.h` set aside, so it carries no home WiFi and
sits in the first-time setup portal with its identity and cloud token kept. Tested alongside the
main receiver first: see [MULTI_RECEIVER_TEST_2026-11-21.md](MULTI_RECEIVER_TEST_2026-11-21.md).

**Earlier, 2026-11-21 ~17:55 PST: working.** Its USB connector broke off the board while being
plugged in (roughly the 50th insertion). The maintainer resoldered it with more reinforcement. Checked
afterwards on `COM3`:

- The display comes up.
- It enumerates as `VID_303A&PID_1001` with serial `28:84:85:27:9A:D8`, as both the serial port and
  the JTAG unit.
- The boot log arrived clean at 115200.
- A line sent from the PC (`ping`) got the firmware's unknown-command reply, so data moves both ways.

Opening the port reset the board once (`rst:0x15 USB_UART_CHIP_RESET`), which is normal for the
native USB. Firmware (`boot-repaint-v2`), flip (on) and touch calibration are unchanged. It is
still in the first-time WiFi setup portal, so it is not yet scanning for probes. The connector's
strength under cable strain was not tested.

**Firmware confirmed current, 2026-11-21 ~18:45 PST, before commissioning.** `origin/main`
(`6e6c0b7`) had no receiver firmware change after `24a3ee0`. A clean `arduino_display.ps1 -Action
compile` of that source was byte-identical to the 11-20 `boot-repaint-v2` image (app SHA-256
`28bc414b…`, plus the same bootloader and partition table). `esptool verify-flash` on `COM3` (MAC
`28:84:85:27:9a:d8`) then matched the board's own MD5 for the bootloader, partition table,
boot_app0 and application. The check was read-only, so LittleFS was untouched. Afterwards the
firmware answered `ping` over serial.

As of 2026-11-20 ~14:35 PST the build-two board runs `Treebeard runtime build 2026-11-20
boot-repaint-v2`, flashed the same way. Hash verified. It is `screen-flip-v2` plus the single
boot repaint described under the open issue below. Serial showed `boot repaint at 10001 ms` on
its first boot. Its flip setting (on) carried over in LittleFS. (`boot-repaint-v1`, flashed
~14:26, repainted at 10 s, 30 s, 2 min and 5 min; the maintainer asked for the 10 s one only.)

As of 2026-11-19 ~13:45 PST the build-two board, on `COM3` over its native USB, ran
`Treebeard runtime build 2026-11-19 screen-flip-v2`, flashed with `arduino_display.ps1 -Action
upload -Port COM3`. Hash verified. Before the first flash (`screen-flip-v1`, ~13:20) its
partition table was read back and matched the build's `huge_app` 4 MB layout, so LittleFS
(including its touch calibration) was kept. It is in the first-time WiFi setup portal, with the
flip set on through `flip on` over serial.

What the build adds:

- **Screen flip**, for the V2 enclosure, which holds the panel upside down relative to the board.
  You can set it in five places: the **Flip screen** button at the bottom right of the WiFi
  setup screen; long-press the dashboard and tap **Flip screen**; the phone app's Setup page
  under **Screen Orientation**; `POST /orientation {"flipped":true}`; or `flip on` / `flip off`
  over USB serial. It is stored in `/orientation.json` on the receiver only
  and is never written to the cloud-synced ui.json `rotation`, because that config is shared
  between receivers. Touch calibration stays in the physical rotation-1 frame, so a flip does
  not need a recalibration. A calibration run while flipped puts each target at the matching
  rotation-1 corner.
- **Boot screen diagnostics.** Until the first real screen is drawn, the "MSV2 booting" screen
  shows the current boot step and the reset reason, so a board on a wall charger that stops
  there shows where it stopped.
- **Boot watchdog.** If `setup()` has not returned 180 s after it starts, an `esp_timer` calls
  `abort()`. The panic writes a core dump with loopTask's backtrace to the coredump partition,
  then reboots, and the boot screen then shows `reset: panic`. Decode the dump against the
  build's ELF in `.arduino-build/display-normal/`. Not yet exercised on hardware.
- **USB serial commands** (115200, newline-terminated): `flip on`, `flip off`, and
  `ble-beacon <1-600>`. The last advertises a non-connectable `MSV2-DISPLAY` beacon for that many
  seconds so a PC can measure this board's BLE signal. The receiver otherwise never transmits
  over BLE. In the setup portal this is also the first BLE init, and BLE then stays up until
  the next reboot. From build `ble-20dbm-v1` (2026-12-26) it sends at +20 dBm, 12 dB louder than a probe.

BLE signal from the board to the PC, measured 2026-11-19 ~13:45 PST. The antenna was inside the
V2 enclosure and the board was next to the maintainer's computer (not its final location). The
PC heard 48 reports in 70 s from `28:84:85:27:9a:d9` at +9 dBm TX (`esp_ble_tx_power_get` raw
level 11): median −35 dBm, range −41 to −33. The board's WiFi AP beacon (same antenna, 2412 MHz)
read −39 dBm on the PC's WiFi adapter in five scans out of five. At this distance the reading
says the antenna is connected and radiating, but nothing about loss at range.

Open issue, reported 2026-11-19: the maintainer has seen this board stay on "MSV2 booting"
indefinitely after being plugged in. Measured on 2026-11-19:

- A reset over USB, and a real unplug/replug (reset reason `power-on`) with a serial reader
  attached, both reached the setup portal in about 3 s.
- The coredump partition (0x3F0000) was blank before the flash. Core dumps to flash are enabled
  in this core (`CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH 1`), so the board had not panicked. Panics
  include the task and interrupt watchdog resets. Brownout resets write no core dump.
- While it was stuck, the serial port was enumerated and silent for 12 s with the port open,
  and showed no reset or re-enumeration.

Not yet reproduced. On `screen-flip-v2`, the maintainer unplugged and replugged it a few more
times with no serial reader attached, and it booted normally every time (2026-11-19 ~13:55 PST).
No firmware change targeted a cause, so treat the issue as intermittent and unexplained, not
fixed. If it recurs, read the boot screen's step line, then the coredump partition once the
boot watchdog has fired. ~~In first-time setup mode, the setup screen is painted before anything slow
runs, so a stall that keeps "MSV2 booting" visible has to come before `setupWifi()`, or from
local-only mode, which paints nothing until after BLE init. That is inferred from the code
path, not measured.~~ **Wrong, see 2026-11-20: the firmware was not stalled at all.**

**Recurred 2026-11-20, and it is not a hang.** The maintainer plugged the board into the PC
after it had been unplugged for a while ("the first time in a while") and it stayed on "MSV2
booting". The maintainer's hypothesis is that it only happens after the board has been
unpowered for some time, which is why replugging it straight away on 11-19 never reproduced it.
Measured, in order (times PST, session clock):

- Windows `DEVPKEY_Device_LastArrivalDate` for the composite device: 13:37:33. It did not
  change for the rest of the session, so the board never reset or re-enumerated.
- The boot screen read `initializing XPT2046 touch` on the step line and `reset: power-on`
  (maintainer, read off the panel).
- COM3 opened with DTR and RTS both deasserted (asserting RTS resets an ESP32-S3 over
  USB-Serial-JTAG): silent for 8 s.
- ~13:45: sending the unknown word `ping` over COM3 returned `[Treebeard cmd] unknown; ...`
  within 4 s. Only `loop()` calls `serviceSerialCommands()`, so `setup()` had returned and the
  loop was running. That is also why the boot watchdog never fired: `setup()` returning
  disarms it.
- 13:51:01: `flip off` printed `[Treebeard display] flipped=false`, which runs a full repaint.
  The maintainer confirmed the screen then showed the right content. `flip on` at 13:53:39
  restored the setting.

So every display write after the `initializing XPT2046 touch` step line was lost: the next
`bootLog()` (drawn unconditionally after the first `touched()` check) and the setup or
dashboard paint. By 13:51 writes landed again. A static screen is never repainted, so the stale
boot screen stayed up indefinitely. Not established: whether the panel recovered on its own
before 13:51 or was recovered by the repaint, and whether the touch controller was also
unreachable during the window.

**Third occurrence, same day.** After another long unplug the maintainer plugged it in at
14:12:17 (`LastArrivalDate`), and it showed the same symptom (step line not read this time).
`ping` was answered at 14:14:06. A `flip off` + `flip on` pair at 14:14:17-14:14:23 (two full
repaints, final setting unchanged) brought up the correct screen, which the maintainer
confirmed. So the panel was accepting writes again less than 2 minutes after plug-in. The lost
window starts after the `initializing XPT2046 touch` step line is drawn, a few seconds into
boot, and ends at some point within those 2 minutes. Its exact length is not measured.

**Mitigation, `boot-repaint-v2` (2026-11-20).** `serviceBootRepaint()` in `loop()` repaints the
current full screen once, at 10 s of uptime, and never again that boot. 10 s alone is the
maintainer's choice. It uses `repaintCurrentScreen()`, the same repaint the flip uses (renamed
from `repaintAfterOrientationChange()`). It runs ahead of the overlay and setup-portal early
returns, and it holds off while a finger is down or a touch read is pending. It logs
`[Treebeard display] boot repaint at <ms> ms`. This hides the symptom; it does not explain it.
~~Not yet tested against a real cold plug-in: the next one needs the board unplugged for a while
first.~~ The dead window was measured only as under 2 minutes. If the screen is still stale after
10 s, the window outlasted the repaint, and later repaints (as `boot-repaint-v1` had) are the
next step.

**The repaint worked, reported 2026-11-21 ~18:45 PST.** The maintainer: "the loading screen hung
earlier and the 10s repaint caught it." So on that boot the screen stuck as before, and the
display was accepting writes again by 10 s of uptime. That narrows the lost window to under 10 s
for that boot. This was observed by the maintainer, not captured: no serial log or step line was
recorded. The maintainer did not say which boot it was. The likely one is the first plug-in after
the USB connector was resoldered, since the board was unpowered during the repair, but that is
inferred. The cause of the lost display writes is still unknown. If a later boot's window runs
past 10 s, the screen will stay stale again.

Flashing it needed `DisplayCenter/tests/verify_msv4_packet_abi.mjs` brought up to date with
MSV4 commit `0b97b6b` (2026-11-19), which had broken the receiver's pre-flash gate. The mask
check is now counted in minutes (`g_minutesSinceMaskCheck`/`MASK_CHECK_MINUTES = 1440`). There is
a new report-only `measureCp(g_bootOpenCp)` in `MSV4_REPORT_BOOT_OPEN_CP` bench builds. The
"one caller" count became the rule it stood for: only `calibrateCpAfterOpenReading()` writes
`g_specCp`/`g_cpCalibrated`, and the boot call stays bench-only. Mutation-tested: a boot call that
writes the applied Cp, an ungated boot call, an extra caller and a second writer on a shared
line are all caught.

Ruled out:

- **The touch library re-routing the bus.** `XPT2046_Touchscreen::begin()` (library 1.4)
  calls `SPIClass::begin()` with no pins, but in core 3.3.12 that returns at once when the bus
  is already started (`if (_spi) return true;`), and `Arduino_HWSPI::begin()` (GFX 1.6.9) has
  already started it with the display's pins. Read from source, not measured.
- **The 32 kHz crystal pads.** `TFT_RST` (GPIO15) and `TFT_CS` (GPIO16) are the S3's
  XTAL_32K_P/N pins, but this build uses `CONFIG_RTC_CLK_SRC_INT_RC=y`, so those pads are never
  enabled.
- **A corrupted touch calibration from a phantom press.** The library's pressure is
  `z1 + 4095 - z2`, so a touch controller that does not answer (both reads equal, all zeros or
  all ones) reads as pressure 4095, a hard press. That would start `runTouchCalibration()`
  unseen, but four identical points fail its accuracy check and the previous calibration is
  restored. Read from source.

Instruments that would separate the remaining causes (panel ignoring writes vs. the shared SPI
bus not reaching either chip): record the raw XPT2046 pressure from the boot `touched()` check
(4095 would mean the touch controller was not answering either), and read the ST7796S back over
the wired `TFT_MISO`/GPIO10 (`RDDPM` 0Ah, `RDDMADCTL` 0Bh, `RDDCOLMOD` 0Ch) after each boot
stage. Neither exists yet. JTAG over the built-in USB was not available: the JTAG interface
(`MI_02`) is bound to Microsoft's generic `winusb.inf` with no `DeviceInterfaceGUIDs`, so
OpenOCD's libusb fails with `LIBUSB_ERROR_NOT_FOUND`. Fixing that needs an admin driver
install (Espressif's driver or Zadig).

Separately, the "previous checkpoint before reset" line cannot do its job. `lastCheckpoint*`
are `RTC_DATA_ATTR` with initializers, and the ESP-IDF bootloader reloads initialized RTC data
on every reset except a deep-sleep wake. So the line reads "fresh boot" after an ordinary reset
too, and it read exactly that after every reset on 2026-11-19. Moving the checkpoints to
`RTC_NOINIT_ATTR` with a validity magic, like `rtcCloudStallRestartMagic`, would make them
survive.

## Current Known-Good Status (main receiver)

As of 2026-11-10 ~00:45 PST, the receiver on `COM16` runs
`Treebeard runtime build 2026-11-10 tls-psram-v1`, flashed with `arduino_display.ps1 -Action
upload`: mbedTLS allocates from PSRAM (`installTlsPsramAllocator()`; `/device`
`health.tlsAllocator` reads `psram`). Before it, on `msv4-display-hold-v1` after 11.6 h: 104
TLS connects failed with -32512 (MBEDTLS_ERR_SSL_ALLOC_FAILED), largest internal block 31,732
on nearly every reading, free-heap low-water 7,680 bytes, reset reason `panic/exception` twice
running. First reading after the flash: largest internal block 51,188, free 93,244.

Before that, as of 2026-10-27 ~23:25 PDT, the receiver on `COM16` runs
`Treebeard runtime build 2026-10-28 msv4-display-hold-v1` (the tag's date is the next day's), flashed
with `arduino_display.ps1 -Action upload`: the MSV4 drying hold in the presentation filter
(`MSV4_DISPLAY_DRYING_HOLD_2026-10-27.md`). Cloud uploads returned HTTP 200 after the flash.

Before that, as of 2026-10-25 16:22 PDT, the receiver on `COM16` (chip MAC `28:84:85:46:70:D8`) runs
`Treebeard runtime build 2026-10-15 msv4-raw-sweep-v3`, rebuilt from `main` and reflashed with
`arduino_display.ps1 -Action upload`. Another agent session had flashed a microphone-array test
sketch onto it; that sketch carried an 8 MB partition table (app0 0x10000-0x340000, spiffs at
0x670000). The receiver's 4 MB `huge_app` LittleFS at 0x310000 was read back before the restore
and was intact (superblock, receiver ID `MSV2088A3104A7AC`, `/wifi.json`, `/cloud.json`,
`/ui.json`, history outbox), so no setup was needed. After the flash: hash verified, upload
`HTTP 200` with nothing queued, sensors 4, 7, 10 and 11 received, and `/device` reporting the
build above with the same receiver ID. Sensor 10's cloud history has one gap, 16:13-16:23 PDT.

**Before flashing any ESP32 here, check which board is on the port.** The mic-array board also
enumerates as an `ESP32 Family Device` (it was on `COM3`). Its serial output is `mic0..mic7` level
lines, not `[Treebeard ...]` lines.

Before that, the last flash recorded here was on 2026-10-15 at 20:57 PDT (`msv4-raw-sweep-v3`, see
`MSV4/docs/MSV4_BOARD2_RAW_SWEEP_MODELS_2026-10-15.md`). As of 2026-10-14 10:47 PDT, the display receiver was reflashed on `COM16` with the normal
production build:

```text
Treebeard runtime build 2026-10-14 tls-stall-restart
```

It follows a 6.7 h upload stall (`DisplayCenter/docs/RECEIVER_TLS_STALL_2026-10-14.md`).
- **Error capture:** each failed upload connect now records its real `lastError()` code, shown in
  `/cloud` under `upload.lastTlsFailure`.
- **Stall restart:** after 30 min with no successful upload while WiFi stays up, the receiver
  restarts itself. After such a restart it waits 6 h before another, and that boot has no chime.
- **Checks:** all twelve `DisplayCenter/tests/verify_*.mjs` checks passed and the flash hash
  verified. `/device` reports the build above, and the first upload returned `HTTP 200` at 27 s
  of uptime with the queue empty.

Inferred from timing: the build below also carries commit `e048a60` (battery percent scaled to
the charge plateau). It was committed at 22:29:37 PDT on 10-11, and the receiver booted at
~22:29 PDT under the unchanged `-262166` tag, which ran until the stall.

The 2026-10-11 20:48 PDT flash on `COM16` used this production build:

```text
Treebeard runtime build 2026-10-11 water-now-region-v2-msv4-262166
```

It keeps `water-now-region-v2` unchanged and adds the 20:39:37 boot of MSV4 board 1 application
262166 to the History page's air-baseline table. Before flashing, a 75-second no-reset capture
proved `COM16` was the receiver: `[Treebeard web]` and `[Treebeard cloud]` logs, sensor 10 wake 8,
and a successful `HTTP 200` upload. The guarded upload passed all eleven receiver checks and the
flash hash verified. Afterward, WiFi and BLE came up, sensor 10 was received at wakes 10 and 11,
uploads returned `HTTP 200` with no queued rows, and `/device` reported the exact build above.

The build before it, at 19:58 PDT, was:

```text
Treebeard runtime build 2026-10-11 water-now-region-v2
```

One change from `water-now-region-v1` below: a region-calibrated card gets a small yellow
bracket under its meter, from the overdue line (−21 %) to the watering line (0 %, the meter's
dotted marker). It marks the stretch of the meter in which the card says `WATER NOW`. The
maintainer picked it from two mock-ups ("I like the right one the bar under looks great",
`WATER_NOW_METER_MOCKUP_2026-10-11.png`); `WATER_NOW_DISPLAY_AS_BUILT_2026-10-11.png` is the
screen drawn from the sketch's geometry and that evening's values.

- `drawWaterNowRange()` draws it wholly below `drawBar()`'s rectangle, so a bar repaint never
  touches it. It is drawn in the two full draws of a regular card and inside the two
  value-changed clears, which now reach three rows further down to cover it.
- Regular cards only: a compact card (thirteen cards and up) has no rows under its bar.
- The receiver's page and the dashboard (`app.v17.js`, deployed) draw the same bracket.

Measured: before the flash `COM16` showed `[Treebeard ...]` lines, sensor 4 and an upload.
After it: `auto-calibration updated` at 19:58:26, sensor 10 received at wakes 416 and 417 (the
probe did not restart), uploads `HTTP 200` at 19:58:44 and 19:59:47, `/device` reporting the
build tag above, the served page carrying the bracket's markup, and the live dashboard serving
`app.v17.js`. **Not seen:** the display itself.

The build before it, 19:23 PDT the same day, at the maintainer's word ("yeah lets build this
now into the receiver"):

```text
Treebeard runtime build 2026-10-11 water-now-region-v1
```

It takes each sensor's 0 % and 100 % from the cloud's "water now" region and says `WATER NOW`
on a card below 0 % (`cloud/docs/MOISTURE_PERCENT_RANGE_AND_FERTILIZER_2026-10-11.md`, "Built").
What changed in the sketch:

- The calibration pull asks for `autocal=1&region=1`. The answer keeps the field names
  (`ready`, `dryBound`, `wetBound`) and adds `region`; `dryBound` is the top of the region and
  `wetBound` the level the pot settled at.
- A region-calibrated card prints `WATER NOW` where it printed a negative percent, and drops the
  row's "Moisture" label while it does (the two do not fit on a four-column card).
- The red, blinking, buzzing threshold moved from −10 % to −21 %, on the display, the
  receiver's page and the dashboard bundle (`app.v16.js`, **not deployed**: the live dashboard
  still runs `app.v15.js` at −10 %).
- A sensor with no region yet (`ready` false) shows its manual range, as "learning" did before.

Measured: before the flash `COM16` showed `[Treebeard ...]` lines, sensors 4, 7 and 10 and an
upload `HTTP 200`. After it: `auto-calibration updated` at 19:23:24, sensor 10 received at wakes
381 and 382 (the probe did not restart), uploads `HTTP 200` at 19:23:42 and 19:24:45, `/device`
reporting the build tag above, and `/data` giving sensor 10 `region` true with 14,640 and 20,778
(96 % at a reading of 20,521) and sensors 1 and 4 not ready. **Not seen:** the display itself,
and `WATER NOW` on any card (no sensor is below its line).

The build before it, 13:09 PDT the same day:

```text
Treebeard runtime build 2026-10-11 msv4-air-baseline-262165
```

One change: the History page's air-value table gains the boot of MSV4 board 1 that began at
13:03:43 that day (probe application 262165). Measured: before the flash `COM16` showed
`[Treebeard ...]` lines; after it, WiFi came up at 13:09:44, sensor 10 was received at wake 8
(13:10:39), snapshot uploads returned `HTTP 200` at 13:09:47 and 13:11:05, and the page served
at the receiver's address carries the new entry. Wake 7 fell in the flash and was not received.
Not captured: the boot line with the build tag. Not seen: the cards in a browser.

The build before it, 11:59 PDT the same day:

```text
Treebeard runtime build 2026-10-11 msv4-air-baseline-262163
```

One change: the History page's air-value table gains the boot of MSV4 board 1 that began at
11:52:48 that day (probe application 262163), so the two experimental cards keep their values
across the probe update. Measured: before the flash `COM16` showed `[Treebeard ...]` lines and
sensor 10 at wake 6 of the new boot; after it, WiFi came up at 11:59:32, sensor 10 was received
at wakes 8 and 9, snapshot uploads returned `HTTP 200` at 11:59:54 and 12:00:58, and the page
served at the receiver's address carries the new entry. Wake 7 fell in the flash and was not
received. Not captured: the boot line with the build tag. Not seen: the cards in a browser.

The build before it, 2026-10-10 21:01 PDT:

```text
Treebeard runtime build 2026-10-10 msv4-relative-residual-v3
```

It removes the raw fit-residual History card at the maintainer's word ("remove the fit residual
raw from history"); the card "Fit residual as a share of the electrode signal" replaces it.
Measured: before the flash `COM16` showed `[Treebeard ...]` lines; after it, snapshot uploads
returned `HTTP 200` at 21:01:19 and 21:02:34, sensor 10 was received at wake 2815 (the probe did
not restart), and the page served at the receiver's address has no raw residual card and has
the relative one and the experimental one. Not captured: the boot line with the build tag.

The build before it, 20:43 PDT the same day, `msv4-relative-residual-v2`, added that relative
card and kept the raw one relabelled. Measured then: sensor 10 at wakes 2797 and 2798, an upload
`HTTP 200` at 20:44:30, the new card and its function in the served page.

The build before it, 14:19 PDT the same day:

```text
Treebeard runtime build 2026-10-10 msv4-soil-coupled-v1
```

That one added the History card "EXPERIMENTAL moisture reading: soil-coupled
capacitance" (`MSV4/docs/MSV4_EXPERIMENTAL_MOISTURE_2026-10-10.md`); the moisture number, the
plant percentage and the alerts are unchanged. Measured: before the flash `COM16` showed
`[Treebeard ...]` lines, a sensor 7 packet and an upload; after it, WiFi and the BLE scanner
came up at 14:19:10, sensor 10 was received at wakes 2413, 2414 and 2415 (the probe did not
restart), snapshot uploads returned `HTTP 200` at 14:19:37, 14:20:41 and 14:21:43, and the page
served at the receiver's address contains the new card and its air-value table. The boot line
with the build tag was not captured (the log was attached five seconds after the reset).
**Not seen:** the card rendered in a browser. A page that was already open keeps the old script
until it is reloaded.

The build before it, 2026-10-06 21:53 PDT:

```text
Treebeard runtime build 2026-10-06 msv4-layout-b-v4
```

That was the fourth build flashed that evening (`msv4-conductance-scale4` at 20:02,
`msv4-history-charts` at 21:10, `msv4-die-temp-v3` at 21:19); each added to the one before.

It adds MSV4 conductance probes (flag bit7, moisture scale 4); see
`MSV4/docs/MSV4_PRODUCTION_FIRMWARE_2026-10-06.md`. Measured after the flash: WiFi and the BLE
scanner came up, sensors 1, 4, 7 and 10 were received, and a snapshot upload returned `HTTP 200`
with seven history rows and an empty queue.

`COM16` follows the USB socket, not the board: this receiver and the ESP32-S3 SWD flasher share
the same USB identifiers and carry no serial number, so either one shows up as `COM16` there.
Before flashing, confirm it is the receiver by its `[Treebeard ...]` log lines
(`python scripts/serial_capture.py --port COM16 --duration 75 --no-reset --out <file>`).

Earlier known-good build, 2026-09-02:

```text
Treebeard runtime build 2026-09-02 treebeard-rename-v1
```

The learned-percentage, periodic-freeze, and cloud-upload incident is resolved. The enforced
architecture and live evidence are in
`RECEIVER_PERCENT_RANGES_DISPLAY_FREEZE_AND_UPLOAD_FIX_2026-09-01.md`.

Notable behavior changes from the 2026-07-07 flash (see `docs/STATUS_HANDOFF.md` for the full writeup):

- Outbound cloud calls (bootstrap, config-pull, snapshot upload) now validate the server's TLS certificate against real root CAs instead of accepting anything. Verified live — snapshot uploads still return `HTTP 200`.
- `POST`/`DELETE` on `/ui`, `/cloud`, `/wifi` now only work within 15 minutes of boot (`adminUnlockUntilMs`). After that window, they return `401` until the device is power-cycled. This applies in every mode, including local-only AP mode, which previously stayed open to unauthenticated local admin requests forever.
- **Caution:** `POST /ui` does a full replace, not a merge. Posting `{}` (or any payload missing `cards`) wipes the plant card config, not a no-op. Read `GET /ui` first if testing against a live device with real configured cards.

Known-good behavior from bench testing (pre-2026-07-07, still holds):

- First-time setup can be tested with `-ForceWifiSetup` without erasing identity, plant setup, or cloud config.
- After saving home WiFi or local-only mode, resets should return to that saved mode.
- Local-only mode should keep broadcasting the open `Display-Center` network and show the dashboard.
- The save/reboot screen now clears animated plant art and stays clean while restart is pending.

## Known Good Command

From the repo root:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action upload -Port COM16
```

The `upload` action runs the receiver cloud/display regression gate, compiles, then flashes. Do
not bypass a failed gate: it protects RTC staging, auto-calibration scheduling/cache recovery,
outage-only journal writes, TLS-first streaming, acknowledgement ordering, and the 10-16 sensor
capacity assumptions.

The helper uses Arduino IDE's bundled `arduino-cli.exe` at:

```text
C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe
```

It uploads:

```text
DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime
```

with this board profile:

```text
esp32:esp32:esp32s3
USBMode=hwcdc
CDCOnBoot=cdc
PartitionScheme=huge_app
FlashSize=4M
PSRAM=opi
EraseFlash=none
```

`PSRAM=opi` is required for the receiver's ESP32-S3-WROOM-1U-N16R8 module. Keep `FlashSize=4M`
until the persisted LittleFS data has an explicit partition migration; changing that setting can
relocate the filesystem even though the physical module has 16 MB of flash.

## Useful Commands

List ports:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action board-list
```

Compile only:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action compile
```

Upload to a different port:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action upload -Port COM16
```

### Restart after the serial monitor

After anything has read the serial port and closed it, restart the receiver if it stays plugged into the computer. The ESP32 library still
takes the computer for a reader, so once its buffer is full each `Serial.print` waits 20 times 100 ms, 2 seconds. That holds up the main loop,
and with it the web pages and probably touch. Measured on 2026-12-26: `/ping` took 0.02 to 0.35 s with the port open and read, and up to 4.3 s
after it was closed. After a restart, 73 of 74 requests took about half a second or less. On a wall charger it should not happen (from the
library's source, not tried).

Serial monitor:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action monitor -Port COM16
```

## First-Boot Verification

To verify the first-time setup path without erasing identity, cloud config, or plant setup:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action upload -Port COM16 -ForceWifiSetup
```

This build ignores saved WiFi and `WiFiCredentials.h` until you save a choice from the setup app. The TFT should stay on the setup instructions and the receiver should keep broadcasting the open `Display-Center` setup network.

If your phone sees `Display-Center` but cannot join it, forget/remove the saved network on the phone and join it again. Firmware before `rename-pass2-v3` (2026-11-20) broadcast the same open setup network as `MSV2-Display`, and older firmware than that used a password for it; phones can keep trying stale saved security settings, so forget either old entry.

After you save home WiFi or local-only mode from the setup app, the receiver writes that choice to `/wifi.json`. Future resets should use that saved choice again:

1. Flash with `-ForceWifiSetup`.
2. Join `Display-Center`.
3. Open the setup app.
4. Save home WiFi, or check `Use without home WiFi` and save local-only mode.
5. Let the receiver reboot into either home WiFi or the local `Display-Center` dashboard.

The forced setup build writes `/wifi-setup-unlock-v2.flag` when you save home WiFi or local-only mode. After that, manual resets should return to the saved state instead of setup. Use `Forget WiFi` from the local dashboard when you intentionally want to clear the saved choice and return to first-time setup.

To restore normal behavior:

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action upload -Port COM16
```

The underlying firmware switch lives near the top of
`DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/Treebeard_ESP32_Display_Runtime.ino` and defaults to normal mode:

```cpp
#ifndef TREEBEARD_FORCE_WIFI_SETUP
#define TREEBEARD_FORCE_WIFI_SETUP 0
#endif
```

## Codex/Sandbox Note

Arduino CLI stores cores, tools, and temp extraction files under:

```text
C:\Users\samca\AppData\Local\Arduino15
```

That directory is outside the workspace sandbox. If a Codex command reports `Access is denied`, rerun the same helper command with escalated permissions instead of changing the build path. The repo helper already has the right FQBN and sketch path.

## Port Notes

Current common ports:

- `COM16`: ESP32-S3 display receiver at the 2026-09-01 deployment (the number can change after
  USB re-enumeration; use `-Action board-list` rather than assuming it permanently).
- `COM5`: XIAO/nRF moisture probe helper default.
- `COM11`: another serial device may appear depending on what is plugged in.
