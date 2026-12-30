# Open work and target layout

What still needs fixing, and where files belong from now on. The list comes from the Codex review of 2026-12-24, with every item
checked again against the code on 2026-12-25. Rows marked + were added in that check.

Keep this file current: delete a row when its "Done when" is true, and add a line to [Done](#done). For where a probe is and what it
runs, read [fleet.json](../MSV3/fleet.json), not this file.

## Order

The larger changes are done. What is left needs someone at the hardware, or the maintainer's word for a deploy.

The parents have had their receiver and boards 2 and 4 since 2026-12-25. They set it up with the maintainer: no home WiFi,
the days reminder, sound off.

Several sessions share this checkout. Before moving a file, check that nobody has uncommitted edits in it: that is how work gets lost.

## Open items

### H. Handoff

| ID | What | Done when |
| --- | --- | --- |
| H1 | The parents' receiver was set up with the maintainer by 2026-12-28: no home WiFi, days reminder, sound off. The probes are in soil. The card said Learning when the maintainer left, right after the first soil reading; their build does that for 10 to 40 minutes (simulated). Nobody has said yet that it now shows days, or that a real watering restarted the count there | Both cards show the full number of days after a watering |

### T. Fixed in the source, not running yet

| ID | What | Done when |
| --- | --- | --- |
| T1 | Flash the parents' receiver (the main one has all of this since 2026-12-26): the two [days timer fixes](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#how-the-days-timer-counts) of 2026-12-25, which affect only plants on the days reminder, and the [six fixes](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#fixed-2026-12-26-main-receiver-only) of 2026-12-26, and Bluetooth sent [at +20 dBm](../DisplayCenter/docs/BLE_REPEATER.md#making-it-stronger) in place of +9. Build `first-reading-v1` has all of them, and T4 | The parents' receiver runs a build that has them, and the notes about the old build are out of [CURRENT_BEHAVIOR.md](CURRENT_BEHAVIOR.md) and that document |
| T2 | Deploy `receiver-snapshot` and `plant-dashboard` to Supabase. A silent probe's reading keeps getting older after a receiver restart, and History no longer takes an hour of repeated packets for air. Both functions carry the rule, so both are needed | Both run the code in this repo, and the note about it is out of [CURRENT_BEHAVIOR.md](CURRENT_BEHAVIOR.md) |
| T4 | Flash the parents' receiver with `first-reading-v1` (the main one has it since 2026-12-28): [a watering ends an alert at the first wet reading](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#how-fast-a-watering-ends-an-alert), and [a card gets its number at the first reading](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#when-a-card-gets-its-number) after a restart or in a new pot. No real watering seen on it yet | Both run it, and a real watering was seen to end the card's alert and the LED within one report |
| T3 | Try the [Bluetooth repeater](../DisplayCenter/docs/BLE_REPEATER.md) on an ESP32-S3 board. It is written and tested on the PC, and has not run on hardware. An M5Stack AtomS3U was ordered on 2026-12-26, due 2027-01-02 to 01-04 | The first trial in that document has been done and its result written there |
| T5 | Flash the receivers with the plant type field and its watering advice ([data/plant_moisture](../data/plant_moisture/README.md)), then deploy the hosted app to Netlify when the maintainer asks. Push first: the "Links to every source" link in Setup opens the list on GitHub | A card on each receiver and in the hosted app shows the advice for its type, and the note about it is out of [CURRENT_BEHAVIOR.md](CURRENT_BEHAVIOR.md) |

### P. Planned

| ID | What | Done when |
| --- | --- | --- |
| P1 | Program the pump board. When it may water is written down: [moisture decides, days back it up](../DisplayCenter/docs/PUMP_WATERING_RULE.md). It is replayed on recorded pots and in no firmware | A pump waters a real pot by that rule, and stops and tells someone when the probe sees no water arrive |

## Target layout

`NEW` marks a folder that does not exist yet.

```text
ProjectTreebeard/
├── README.md  AGENTS.md  CLAUDE.md  CONTRIBUTIONS.md
├── netlify.toml  requirements.txt     both are looked for here; no other loose files in the root
├── docs/                      whole-project documents only
│   ├── OPEN_WORK.md           this file
│   ├── CURRENT_BEHAVIOR.md    what the system does today
│   ├── KNOWN_ISSUES.md        traps, and the checks that prevent them
│   ├── PRODUCT_ROADMAP.md
│   ├── paper/  portfolio/
│   └── archive/               finished handoffs and reviews
├── scripts/                   tools used by more than one generation (OTA, SWD)
├── hardware/altium/           shared part libraries, pump controller parts
├── data/
│   ├── sensor_logs/           recorded readings and their plots
│   └── plant_moisture/        when to water, by plant type: the published sources and the list made from them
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
│   │   └── src/               one module per subject; see DisplayCenter/docs/RECEIVER_MODULES.md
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
| A datasheet | `reference/datasheets/` under the board's hardware folder. Git keeps the extracted text, not the PDF |
| A generated file | The owning folder's `generated/`, if it is small and something reads it. Otherwise keep it out of Git |

### Rules for a move

1. One folder per commit, with `git mv`, and no behavior change in that commit.
2. Keep these paths, because instructions and other tools name them: `MSV4/scripts/arduino_msv4_probe.ps1`, `msv4_ble_ota.py`, `msv4_adv_scan.py`,
   and `DisplayCenter/scripts/arduino_display.ps1`.
3. Search the whole repo for the old path, including `.claude/skills/`, the workflow and `fleet.json`.
4. Run the tests, and rerun one script from each moved research folder.
5. Do not rewrite Git history.

**Leave alone:** MSV3 recovery tools and signed releases, the update safety checks, database migrations, and support for older probes' packets.

## Tests not on GitHub

17 test files are not in [the workflow](../.github/workflows/portfolio-checks.yml) and were not run in the 2026-12-25 check. Some need
hardware, a signing key or a live cloud account and should stay manual.

## Done

- 2026-12-26, still to go to the parents' receiver (T1) and the cloud (T2): seven faults from a second review, each with a test that fails without its fix. A reset could
  go to the wrong probe, a silent probe could look freshly heard, and the receiver could misjudge the time it was off, lose a new pot's
  watering to a late reset, show a changed setting up to 10 minutes late, take repeated packets for air, and answer for only eight probes.
- 2026-12-25, from the review of the reorganization: the phone page is rebuilt before the checks that read it, not after. The compile
  script and GitHub run the same receiver checks, every `verify_*.mjs` in `DisplayCenter/tests`; five had been missing from the first and
  one from the second. No receiver check reads `MSV4/research` any more. `build_phone_page.py` rebuilds a missing compressed copy.
- 2026-12-25: the loose files in the root are filed: the TMUX1574 datasheet with the MSV3 ones, two old slide deck copies in `docs/archive/`
  (local only).
- 2026-12-25: closed, not fixed: stripes on the main receiver's screen below 100 % brightness. The maintainer does not expect to use
  dimming and takes it as a hardware fault on that unit.
  [What was tried](../DisplayCenter/docs/DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md#stripes-another-cable-and-outlet-2026-12-25). The
  brightness window and the `/backlight-probe` and `/backlight-test` pages stay, at the maintainer's word.
- 2026-12-25: the phone page is edited in [ui/phone_page](../DisplayCenter/ui/phone_page/README.md), one file per view. The receiver's
  headers and the hosted pages are both built from those files. In a browser, on the same recorded data, the old and new pages show the
  same thing on all 35 screens tried. On the main receiver since 22:32 (`phone-page-files-v1`), not on the
  parents'. The hosted copy is not deployed.
- 2026-12-25: the receiver's 12,600-line sketch is about 700 lines. The rest is in
  [modules by subject](../DisplayCenter/docs/RECEIVER_MODULES.md). The compiled functions are the same as before the split, except the
  packet reader below. On the main receiver since 22:17 (`sketch-split-v1`), not on the parents'.
- 2026-12-25: the receiver reads probe packets in one place, `ble/PacketDecoder.h`, which a test runs on the PC with packets from every
  probe generation. Old and new gave the same reading on 3 million random packets. On the main receiver with the split.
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
