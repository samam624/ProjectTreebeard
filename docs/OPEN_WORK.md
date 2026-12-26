# Open work and target layout

What still needs fixing, and where files belong from now on. The list comes from the Codex review of 2026-12-24, with every item
checked again against the code on 2026-12-25. Rows marked + were added in that check.

Keep this file current: delete a row when its "Done when" is true, and add a line to [Done](#done). For where a probe is and what it
runs, read [fleet.json](../MSV3/fleet.json), not this file.

## Order

1. Small fixes (F).
2. Larger changes, after the parents' unit has run for a while (R).

The parents have had their receiver and boards 2 and 4 since 2026-12-25. They are not set up yet and are treated as working until
then (H).

Several sessions share this checkout. Before moving a file, check that nobody has uncommitted edits in it: that is how work gets lost.

## Open items

### H. Handoff

| ID | What | Done when |
| --- | --- | --- |
| H1 | Set up at the parents' house in the order given in [Moving a probe to another pot](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#moving-a-probe-to-another-pot) | Both cards show a believable water left the next day |

### F. Small fixes

| ID | What | Where | Done when |
| --- | --- | --- | --- |
| F5 | Stripes roll across the older receiver's dimmed screen, still there on 2026-12-25. The parents' unit has the same R8 value on paper and was clean at 10 %, so suspect this unit's power supply or its own parts first | [Earlier tests](../DisplayCenter/docs/DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md). Next: run it from the other receiver's supply and cable | No stripes at 10 %. Then remove the temporary `/backlight-probe` and `/backlight-test` pages |

### R. Larger changes

| ID | What | Why |
| --- | --- | --- |
| R4 | Split the 12,600-line receiver sketch into [the modules below](#receiver-modules-r4). The ones with a link there are out | One file held everything, so a change to one part meant reading all of it |
| R5 | Make `DisplayCenter/ui/` the source of the phone page | The page is 3,000 lines inside a C++ header, and the hosted copy is cut out of it by text markers |

## Target layout

`NEW` marks a folder that does not exist yet.

```text
ProjectTreebeard/
├── README.md  AGENTS.md  CLAUDE.md
├── docs/                      whole-project documents only
│   ├── OPEN_WORK.md           this file
│   ├── CURRENT_BEHAVIOR.md    what the system does today
│   ├── KNOWN_ISSUES.md        traps, and the checks that prevent them
│   ├── PRODUCT_ROADMAP.md
│   ├── paper/  portfolio/
│   └── archive/               finished handoffs and reviews
├── scripts/                   tools used by more than one generation (OTA, SWD)
├── hardware/altium/           shared part libraries, pump controller parts
├── data/sensor_logs/          recorded readings and their plots
│
├── MSV1/  MSV2/               finished; leave as they are
├── MSV3/                      finished; keep recovery tools and release images
│   ├── fleet.json             the truth about every probe and receiver
│   └── archive/dumps/         flash and scan captures from the recovery tests
│
├── MSV4/                      the current probe
│   ├── arduino/               production and bring-up firmware
│   ├── scripts/               build, update, scan, lab
│   ├── tests/
│   ├── research/              nothing a device or a release needs
│   │   ├── common/            modules that several research folders import
│   │   ├── moisture/          readings against the scale and temperature
│   │   ├── watering/          past watering rules and their replays
│   │   ├── impedance/         sweeps, electrode models, noise
│   │   ├── power/
│   │   └── figures/           slide and write-up drawings
│   └── docs/  hardware/  procurement/  generated/  ui/
│
├── DisplayCenter/             the receiver
│   ├── arduino/Treebeard_ESP32_Display_Runtime/
│   │   ├── Treebeard_ESP32_Display_Runtime.ino    start-up and wiring between modules
│   │   └── src/               the modules below
│   ├── ui/                    phone page source
│   ├── scripts/               build, flash, generate
│   ├── tests/
│   └── assets/  docs/  generated/  hardware/  procurement/
│
└── cloud/
    ├── supabase/              functions, with their .test.ts files beside them, and migrations
    ├── web/                   the hosted page
    ├── scripts/               build and fetch
    ├── tests/
    ├── research/              replays, and the retired calibration
    └── docs/
```

### Where a new file goes

| It is | Put it in |
| --- | --- |
| A physical fact: location, pot, power, installed firmware | `MSV3/fleet.json`, for every generation |
| Something to fix later | A row in this file |
| What the system does now | `docs/CURRENT_BEHAVIOR.md` |
| A test result or investigation | The owning folder's `docs/`, with the date in the name. Never edited later to match the present |
| A tool someone runs on a device or for a release | The owning folder's `scripts/` |
| A check that can fail | The owning folder's `tests/`, and the GitHub workflow if it needs no hardware or keys |
| An experiment, replay or one-off plot | `research/`. Production code never imports from it |
| A generated file | The owning folder's `generated/`, if it is small and something reads it. Otherwise keep it out of Git |

### Receiver modules (R4)

The Arduino build only compiles subfolders that sit under `src/`, so modules go there. Each is a header the `.ino` includes at the
place its code came from, so the build is still one program. Code moves unchanged, and the compiled result is compared function by
function with the build before it. A module that is out has a link:

| Module | Owns |
| --- | --- |
| [`watering/`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering) | Hourly record, soil or air, watering detection, water left, days timer, the final verdict |
| [`SensorStore`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/SensorStore.h) | Latest readings and how fresh they are |
| [`ble/BleReceiver`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/BleReceiver.h) | Scanning, dropping duplicates, storing what was heard |
| [`ble/PacketDecoder`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/PacketDecoder.h) | Bytes in, reading out. Runs on the PC in [its test](../DisplayCenter/tests/verify_packet_decoder.mjs) |
| [`ble/ProbePacket`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/ProbePacket.h), [`ReadingCalibration`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/ReadingCalibration.h) | What each probe sends, and turning it into moisture and battery percent |
| [`ble/Beacons`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/Beacons.h) | Sending the watering state back to the probes, bench commands, the signal-strength beacon |
| [`ble/BenchProbes`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/BenchProbes.h) | Boards on a bench: shown on the Bench page, never a plant's record |
| [`HistoryStore`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/HistoryStore.h) | Upload queue and saving to flash |
| [`cloud/CloudClient`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudClient.h) | Sign-up, settings from the cloud, uploads, recovery |
| [`cloud/SnapshotJson`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/cloud/SnapshotJson.h) | What an upload says |
| [`cloud/CloudSettings`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudSettings.h), [`CloudState`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/cloud/CloudState.h) | The saved address and key, the timing, and what the last attempts did |
| [`Storage`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/Storage.h) | The settings files, mounting without erasing, writing safely through a power cut |
| [`UiConfig`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/UiConfig.h), [`DeviceIdentity`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/DeviceIdentity.h) | The title, layout and cards (`/ui.json`); this receiver's id and claim code |
| [`BootDiagnostics`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/BootDiagnostics.h) | Why it last restarted, the start-up watchdog, lowest memory seen |
| [`display/Panel`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/display/Panel.h) | The panel's pins, colors, rotation and text |
| [`display/DisplaySettings`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/display/DisplaySettings.h), [`BacklightTest`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/display/BacklightTest.h) | Brightness and screen on/off; the bench tool for the stripes |
| `CardRenderer` | Screen layout and painting (`CardUi.h` is the start of this) |
| [`web/LocalWebServer`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/web/LocalWebServer.h) | Phone page, setup, and every address the receiver answers |
| [`web/StatusJson`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/web/StatusJson.h) | What the page and the tools read: `/data`, `/device`, `/claim` |
| [`SoundController`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/SoundController.h) | The buzzer, its settings and the hourly reminder |
| [`LiveClock`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/LiveClock.h) | The time across restarts, and the quiet hours |
| [`TemperatureCompensation`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/TemperatureCompensation.h) | The MSV3 probes' learned temperature correction |
| [`touch/TouchInput`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchInput.h), [`TouchState`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchState.h) | Taps and holds; the timing rules and what the current touch is doing |
| [`touch/BrightnessWindow`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/touch/BrightnessWindow.h), [`TouchCalibration`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/touch/TouchCalibration.h) | The window a hold opens; turning a raw touch into a place on the screen |
| [`wifi/WifiConnection`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiConnection.h) | Joining at start-up, the setup hotspot, reconnecting |
| [`wifi/WifiSettings`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiSettings.h), [`WifiScreens`](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/wifi/WifiScreens.h) | The saved network; the setup screens on the panel |

### Rules for a move

1. One folder per commit, with `git mv`, and no behavior change in that commit.
2. Keep these paths, because instructions and other tools name them: `MSV4/scripts/arduino_msv4_probe.ps1`, `msv4_ble_ota.py`, `msv4_adv_scan.py`,
   and `DisplayCenter/scripts/arduino_display.ps1`.
3. Search the whole repo for the old path, including `.claude/skills/`, the workflow and `fleet.json`.
4. Run the tests, and rerun one script from each moved research folder.
5. Do not rewrite Git history.

**Leave alone:** MSV3 recovery tools and signed releases, the update safety checks, database migrations, and support for older probes' packets.

## Tests not on GitHub

16 test files are not in [the workflow](../.github/workflows/portfolio-checks.yml) and were not run in the 2026-12-25 check. Some need
hardware, a signing key or a live cloud account and should stay manual.

## Done

- 2026-12-25: the receiver reads probe packets in one place, `ble/PacketDecoder.h`, which a test runs on the PC with packets from every
  probe generation. Old and new gave the same reading on 3 million random packets. Not on a receiver yet.
- 2026-12-25: the receiver sends an MSV4 plant's `verdict` and `waterLeft` as their own fields. The card, the blink, the buzzer, the
  probe's LED and both pages read those, no longer a dry/wet range made up to give the right answer. The hosted page can now show the
  number beside "Water now". On the main receiver since that evening. The parents' receiver and the hosted page do not have it yet.
- 2026-12-25: the days timer is its own 78-line file, `WaterTimer.h`, and the retired drying-speed rule is out of the receiver (about
  1,000 lines). On every recorded pot it counts from the same hour as before or notices a watering up to 4 hours sooner. Two records
  with an artificial bump added differ by 3 and 15 hours. On the main receiver since that evening, not on the parents'.
- 2026-12-25: the drying-speed series carries only its time and ratio, about 76 % smaller, with the same points as before. Both
  receivers and the hosted page already read only those two. Live since that evening (`plant-dashboard` v42).
- 2026-12-25: nine rebuildable fit-check STEP files (179 MiB) and the unused `DisplayCenter/esp32_plant_sprite_pack/` are out of Git. The
  enclosure READMEs say how to rebuild the STEP files; both are still in the Git history.
- 2026-12-25: `MSV4/scripts/` split into `scripts/` (8 files), `tests/` (12) and `research/` (95, plus the shared spectrum fit).
  What is where: [MSV4/research/README.md](../MSV4/research/README.md). Every script ran before and after the move with the same result.
- 2026-12-25: the Dugtrio and signal-to-noise scripts run on current data. The Dugtrio ones stop at the last weighing with all three
  probes in, and the Alocasia and Begonia fit stops on 2026-11-20, when those probes were pulled.
- 2026-12-25: receiver tests are in `DisplayCenter/tests/` and cloud tests in `cloud/tests/`. `replay_water_left.py` went to
  `MSV4/research/watering/`, since it replays recorded pots.
- 2026-12-25: the display drawing skill describes the painter in `CardUi.h` instead of functions that are gone.
- 2026-12-25: `dumps/` is now `MSV3/archive/dumps/`, and the MSV4 parts export is `MSV4/generated/MSV4.csv`.
- 2026-12-25: seven cloud replay scripts and the retired `autocal.ts` with its test are in `cloud/research/`.
- 2026-12-25: the hosted app has the receiver's new cards and History, both built from the receiver page (906b510, Netlify deploy `6b2e2e25`).
  Opened on a linked browser. Linking a new phone by QR code was tested only against a stand-in for the cloud.
- 2026-12-25: `receiver-snapshot` and `plant-dashboard` run the code in this repo, and an upload from a receiver was stored afterwards.
- 2026-12-25: the card redesign and the water-only probe LED are on `main` (90787a7, e18e81d).
- 2026-12-25: the 16 tests that passed on Windows run on GitHub too, plus a check that the packed phone page is up to date.
- 2026-12-25: the battery debug print is off unless built with `-DebugReadings`, and two unused functions are gone. In the code only: no
  receiver has been flashed with it.
- 2026-12-25: the battery saver test follows the water-only LED rule.
- 2026-12-25: documents corrected: layout section, receiver and MSV4 READMEs, the header of `msv4_slope_rule.py`,
  [CURRENT_BEHAVIOR.md](CURRENT_BEHAVIOR.md) added, status handoff moved to the archive.
- 2026-12-25: the parents' receiver heard both handoff probes and showed both out of the soil. Not tried in soil on this build.
- 2026-12-24, on both receivers since 2026-12-25: a missed first day no longer leaves a card at 100 % (3ecf347).
- 2026-12-24, on both receivers since 2026-12-25: soil that dries slowly is no longer taken for a pulled probe (3ecf347).
- 2026-12-24, on both receivers since 2026-12-25: a days timer keeps its start when the card switches to soil and back (0aa69ae).
- 2026-12-24: the receiver and cloud watering tests run on GitHub (477ba25, 99860d2).
- 2026-12-24: the main README describes the current watering rule (477ba25).
