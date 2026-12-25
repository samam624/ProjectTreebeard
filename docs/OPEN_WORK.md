# Open work and target layout

What still needs fixing, and where files belong from now on. The list comes from the Codex review of 2026-12-24, with every item
checked again against the code on 2026-12-25. Rows marked + were added in that check.

Keep this file current: delete a row when its "Done when" is true, and add a line to [Done](#done). For where a probe is and what it
runs, read [fleet.json](../MSV3/fleet.json), not this file.

## Order

1. Hand off the parents' unit (H).
2. Save and publish what already works (S), then the small fixes (F).
3. Correct the documents that describe old behavior (D).
4. Move files into the target layout, one folder per commit (M).
5. Larger changes, after the parents' unit has run for a while (R).

Do not start M until S1 is done. Several sessions share this checkout, and moving a file that has uncommitted edits is how work gets lost.

## Open items

### H. Handoff

| ID | What | Done when |
| --- | --- | --- |
| H1 | Set up at the parents' house in the order given in [Moving a probe to another pot](../DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#moving-a-probe-to-another-pot) | Both cards show a believable water left the next day |

### S. Works, but is not saved or not live

| ID | What | Done when |
| --- | --- | --- |
| S1 + | The card redesign on both receivers and the probe LED change on all five boards are not committed | Both are on `main` |
| S2 | Deploy the `receiver-snapshot` cloud function. Until then the hosted page can briefly show the wrong watering advice (fix in 0aa69ae) | The live version contains 0aa69ae |
| S3 | Deploy the `plant-dashboard` cloud function. History still runs the same model three times per request (fix in a399202) | The live version contains a399202 |
| S4 + | The hosted History page is behind the receiver's. A Netlify deploy costs credits, so do it once, when the maintainer asks | One deploy covers all waiting changes |

### F. Small fixes

| ID | What | Where | Done when |
| --- | --- | --- | --- |
| F1 | A July battery debug block still prints about 40 times for every probe reading | Receiver sketch, "2026-07-28: temporary debug print" | It is off unless a debug flag is set at build time |
| F2 | The battery saver test passes while simulating the measurement blink that was removed | [test_msv4_battery_saver.py](../MSV4/scripts/test_msv4_battery_saver.py), the simulated `led` | The simulated LED follows the water-only rule in `WaterStatus.h` |
| F3 | 32 test files never run on GitHub | [portfolio-checks.yml](../.github/workflows/portfolio-checks.yml) | The [16 that passed here](#tests-to-add-to-github) run on every push |
| F4 | Unused functions: `setSoundVolumeLocal()`, `lfclkRunning()`, `cardsBySensor()` | Receiver sketch, MSV4 bring-up sketch, `app.v29.js` | Removed. `test_dashboard_link.mjs` cuts the source at the name `cardsBySensor`, so change that test too |
| F5 + | Backlight test pages marked temporary since 2026-12-11 | Receiver sketch, `/backlight-probe` and `/backlight-test` | Removed, once the maintainer says the screen stripes are settled |

### D. Documents that are wrong today

| ID | File | Problem |
| --- | --- | --- |
| D1 | [AGENTS.md](../AGENTS.md) and [CLAUDE.md](../CLAUDE.md) | The layout section leaves out `MSV4/`, `hardware/`, `data/` and `dumps/`. Replace it with a link to the layout below |
| D2 | [DisplayCenter/README.md](../DisplayCenter/README.md), "Adaptive moisture calibration and alerts" | Describes the older cloud-learned range as how every card works. MSV4 cards use the receiver's own water-left rule |
| D3 | [MSV4/README.md](../MSV4/README.md) | Sends readers to the main README for board locations. Should be `fleet.json` |
| D4 | [msv4_slope_rule.py](../MSV4/scripts/msv4_slope_rule.py) | Says it is the rule the displays run. It is the previous rule, kept to build test data and for replays |
| D5 | New: `docs/CURRENT_BEHAVIOR.md` | One page on what the screen, probe LED, phone page and hosted page do now. The software match for `fleet.json` |
| D6 + | [STATUS_HANDOFF.md](STATUS_HANDOFF.md) | 2,758 lines whose top says it is current as of 2026-09-19. Mark it as history and move it to `docs/archive/` |

### M. File moves

| ID | Move | Watch for |
| --- | --- | --- |
| M1 | `MSV4/scripts/` into `scripts/`, `tests/` and `research/` ([full mapping](#where-each-msv4-script-goes)) | 25 scripts find the repo root by counting parent folders, and most import from their own folder |
| M2 | Tests in `DisplayCenter/scripts/` and `cloud/scripts/` into a `tests/` folder beside each | Paths in the GitHub workflow and in host tests that include the firmware headers |
| M3 | Retired cloud code: `autocal.ts`, and replay scripts in `cloud/scripts/`, into `cloud/research/` | `autocal.ts` is still imported by tests |
| M4 + | `generated/MSV4.csv` into `MSV4/generated/`; `dumps/` into `MSV3/archive/dumps/` | `fleet.json` and `swd_dump.py` name `dumps/` |
| M5 | Large rebuildable CAD exports out of Git: 46 STEP files under `output/` folders, 192 of the repo's 440 MiB | Confirm each can be rebuilt first. Attach release bundles to GitHub releases. This shrinks the checkout, not the Git history |
| M6 + | `DisplayCenter/esp32_plant_sprite_pack/` (44 files): no other file mentions it | Compare with `assets/plant_gifs/`, then remove or move into `assets/` |

### R. Larger changes

| ID | What | Why |
| --- | --- | --- |
| R1 | Give the days timer its own file, `WaterTimer.h`, and remove the old drying-speed rule from the receiver | The timer still runs the whole old rule ([SlopeLocal.h](../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/SlopeLocal.h), the call to `slopeStatus`) to get one number |
| R2 | Send the receiver's verdict and water left as their own fields | They now travel hidden inside a made-up dry/wet range, which is what caused S2 |
| R3 | Trim the drying-speed data the cloud sends to the page | The current chart reads only the time and the ratio. Codex measured 67 to 69 % smaller. Check older receivers first |
| R4 | Split the 12,600-line receiver sketch into the modules below | Start with the watering code and the packet decoder, which already have tests |
| R5 | Make `DisplayCenter/ui/` the source of the phone page | The page is 3,000 lines inside a C++ header, and the hosted copy is cut out of it by text markers |

## Target layout

`NEW` marks a folder that does not exist yet.

```text
ProjectTreebeard/
├── README.md  AGENTS.md  CLAUDE.md
├── docs/                      whole-project documents only
│   ├── OPEN_WORK.md           this file
│   ├── CURRENT_BEHAVIOR.md    NEW, what the system does today
│   ├── KNOWN_ISSUES.md        traps, and the checks that prevent them
│   ├── PRODUCT_ROADMAP.md
│   ├── paper/  portfolio/
│   └── archive/               NEW, finished handoffs and reviews
├── scripts/                   tools used by more than one generation (OTA, SWD)
├── hardware/altium/           shared part libraries, pump controller parts
├── data/sensor_logs/          recorded readings and their plots
│
├── MSV1/  MSV2/               finished; leave as they are
├── MSV3/                      finished; keep recovery tools and release images
│   ├── fleet.json             the truth about every probe and receiver
│   └── archive/dumps/         NEW
│
├── MSV4/                      the current probe
│   ├── arduino/               production and bring-up firmware
│   ├── scripts/               build, update, scan, lab: 8 files
│   ├── tests/                 NEW, 12 files
│   ├── research/              NEW, 95 files, nothing a device or a release needs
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
│   ├── tests/                 NEW
│   └── assets/  docs/  generated/  hardware/  procurement/
│
└── cloud/
    ├── supabase/              functions, with their .test.ts files beside them, and migrations
    ├── web/                   the hosted page
    ├── scripts/               build and fetch
    ├── tests/                 NEW
    ├── research/              NEW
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

## Tests to add to GitHub

These 16 passed on the maintainer's Windows PC on 2026-12-25. They have not been tried on Linux, which is what GitHub uses.

- `DisplayCenter/scripts/`: `verify_battery_curve_sync`, `verify_bench_packet_abi`, `verify_msv3_capless_policy`, `verify_msv3_temperature_compensation`,
  `verify_msv4_history_decode`, `verify_msv4_packet_abi`, `verify_quiet_hours`, `verify_receiver_cloud_recovery`, `verify_receiver_moisture_filter`, `verify_touch_input`
- `cloud/scripts/`: `verify_history_downsampling`, `verify_supabase_migrations`
- `MSV4/scripts/`: `test_msv4_battery_saver` (after F2), `test_msv4_ble_ota`, `test_msv4_adc_zero`, `test_msv4_water_blink`

The other 16 were not run in this check. Some need hardware, a signing key or a live cloud account and should stay manual.

## Where each MSV4 script goes

All 115 files, each in one place. Names are shortened: `msv4_` and the file ending are left out unless needed.

| Folder in `MSV4/` | Files |
| --- | --- |
| `scripts/` (8) | `Start-MSV4-Lab.ps1`, `arduino_msv4_probe.ps1`, `adv_scan`, `battery_trend`, `ble_console`, `ble_ota`, `lab`, `water_beacon` |
| `tests/` (12) | `msv4_adc_zero_host_test.cpp`, `msv4_water_blink_host_test.cpp`, `test_msv4_adc_zero.py`, `test_msv4_battery_saver.py`, `test_msv4_ble_ota.py`, `test_msv4_cp_calibration.py`, `test_msv4_lab.py`, `test_msv4_lockin_sim.js`, `test_msv4_read_build.py`, `test_msv4_spectrum_fit.py`, `test_msv4_warm_fit.py`, `test_msv4_water_blink.py` |
| `research/common/` (11) | `depth_reset_replay`, `experimental_moisture`, `moisture_competition`, `moisture_tempcorr`, `plot_paths`, `raw_sweep_models`, `slope_rule`, `slope_rule_84h`, `sweep_cycle`, `sweep_record`, `watering_model` |
| `research/moisture/` (25) | `begonia_competition`, `begonia_mass_plot`, `begonia_model_competition`, `daily_staircase`, `dugtrio_channels_vs_scale`, `dugtrio_moisture_compare`, `dugtrio_plot`, `dugtrio_rate_vs_scale`, `fit_snr_figure`, `mass_vs_value_plot`, `moisture_clean_plot`, `moisture_crosscycle`, `moisture_cycles`, `moisture_plot`, `moisture_slope_diagnosis`, `ntc_vs_die`, `rc_tempco_scale`, `soil_thermal_check`, `stored_vs_mass_both`, `tempco_check`, `thermal_refit_plot`, `validation_figure`, `vs_msv3_daily_swing`, `water_left_thermal_replay`, `within_day_wobble` |
| `research/watering/` (32) | `depth_clock_real_test`, `depth_test`, `dry_line_repeat_test`, `drydown_slowdown`, `drying_rate_plot`, `floor_window_test`, `knee_detect_test`, `log_rate_replay`, `new_history_curve_plot`, `peak_ref_replay`, `per_watering_span`, `pot_memory_test`, `probe_gain_vs_scale`, `probe_vs_scale_rate_plot`, `provisional_rate_plot`, `rate_level_check_test`, `rate_level_stall_test`, `rate_signal_vs_scale_plot`, `rebased_history_test`, `ref_window_sweep`, `refill_replay`, `resistance_veto_replay`, `rule_old_vs_new_plot`, `slope_estimator_test`, `slope_rule_replay`, `slope_threshold_plot`, `slope_vs_scale`, `slow_phase_test`, `step_span_test`, `msv4_timer_rewet_test.mjs`, `watering_balance_compare`, `window_sweep` |
| `research/impedance/` (14) | `chopper_load_fit`, `cloud_sweeps`, `cup_test_plot`, `electrode_compare`, `electrode_cross_sections`, `electrode_fieldsolve`, `ion_index`, `msv4_lockin_sim.js`, `phase_jump_check`, `r15_noise_compare`, `raw_signal_independence`, `rawsweep_plot`, `rawsweep_swing`, `single_rc_fit` |
| `research/power/` (3) | `duty_cycle_power`, `power_budget`, `water_blink_power` |
| `research/figures/` (10) | `bode_figure`, `bode_points_figure`, `chopper_figure`, `circuit_fit_figure`, `lockin_fit_figure`, `phase_sum_figure`, `sensing_depth_figure`, `sensor_schematic`, `slide_animations`, `small_signal_iq_figure` |

Two imports to fix during M1: `test_msv4_spectrum_fit.py` is a test that four research scripts import, so move the shared part to `common/`; and
`water_blink_power` imports `battery_trend` from `scripts/`.

## Done

- 2026-12-25: the parents' receiver heard both handoff probes and showed both out of the soil. Not tried in soil on this build.
- 2026-12-24, on both receivers since 2026-12-25: a missed first day no longer leaves a card at 100 % (3ecf347).
- 2026-12-24, on both receivers since 2026-12-25: soil that dries slowly is no longer taken for a pulled probe (3ecf347).
- 2026-12-24, on both receivers since 2026-12-25: a days timer keeps its start when the card switches to soil and back (0aa69ae).
- 2026-12-24: the receiver and cloud watering tests run on GitHub (477ba25, 99860d2).
- 2026-12-24: the main README describes the current watering rule (477ba25).
