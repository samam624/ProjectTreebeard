# Open work and target layout

What still needs fixing, and where files belong from now on. The list comes from the Codex review of 2026-12-24, with every item
checked again against the code on 2026-12-25. Rows marked + were added in that check.

Keep this file current: delete a row when its "Done when" is true, and add a line to [Done](#done). For where a probe is and what it
runs, read [fleet.json](../MSV3/fleet.json), not this file.

## Order

1. Finish the file moves: two deletions wait for an OK (M).
2. Small fixes (F).
3. Larger changes, after the parents' unit has run for a while (R).

The parents have had their receiver since 2026-12-25. It is not set up yet and is treated as working until then (H).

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

### M. File moves

| ID | Move | Watch for |
| --- | --- | --- |
| M5 | The nine largest CAD exports out of Git: fit-check and reference assemblies of 13 to 37 MiB each, 179 of the repo's 440 MiB. All nine are under `output/` folders | Tested 2026-12-25: the three generators rebuild all nine with the same geometry in under half a minute; only the order of the colour records changes. They need `npm install` in `MSV3/hardware/MSV3_Probe_PCB_Enclosure/tools/node`. Waiting for the maintainer's OK to delete. In the same commit: ignore the nine files, and say how to rebuild them in the three READMEs, because the validators and the MSV4 Fusion script read them. This shrinks the checkout, not the Git history |
| M6 + | Delete `DisplayCenter/esp32_plant_sprite_pack/` (44 files), which no other file mentions | Compared 2026-12-25: its four GIFs are the ones in `assets/plant_gifs/`, and its full-size PNG frames match those GIFs pixel for pixel. The rest is the old half-size sprite header, its previews and an example sketch, replaced by `generate_plant_sprites.py`. Waiting for the maintainer's OK to delete |

### R. Larger changes

| ID | What | Why |
| --- | --- | --- |
| R1 | Give the days timer its own file, `WaterTimer.h`, and remove the old drying-speed rule from the receiver | The timer still runs the whole old rule ([SlopeLocal.h](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/SlopeLocal.h), the call to `slopeStatus`) to get one number |
| R2 | Send the receiver's verdict and water left as their own fields | They now travel hidden inside a made-up dry/wet range, which is how the hosted page came to show the wrong watering advice (fixed in 0aa69ae) |
| R3 | Trim the drying-speed data the cloud sends to the page | The current chart reads only the time and the ratio. Codex measured 67 to 69 % smaller. Check older receivers first |
| R4 | Split the 12,600-line receiver sketch into the modules below | Start with the watering code and the packet decoder, which already have tests |
| R5 | Make `DisplayCenter/ui/` the source of the phone page | The page is 3,000 lines inside a C++ header, and the hosted copy is cut out of it by text markers. Two comments in it still say `scripts/` for tests that are now in `tests/`; they wait for the next page change, because any edit renames the hosted files |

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
│   │   └── src/               NEW, the modules below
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

The Arduino build only compiles subfolders that sit under `src/`, so modules go there.

| Module | Owns |
| --- | --- |
| `watering/` | Hourly record, soil or air, watering detection, water left, days timer, the final verdict |
| `BleReceiver` | Scanning, decoding, dropping duplicates |
| `SensorStore` | Latest readings and how fresh they are |
| `WaterBeacon` | Sending the watering state back to the probes |
| `HistoryStore` | Upload queue and saving to flash |
| `CloudClient` | Uploads, settings from the cloud, recovery |
| `CardRenderer` | Screen layout and painting (`CardUi.h` is the start of this) |
| `LocalWebServer` | Phone page, setup and diagnostics |
| `SoundController` | Alerts and quiet hours |
| `WifiProvisioning` | First setup and reconnecting |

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
