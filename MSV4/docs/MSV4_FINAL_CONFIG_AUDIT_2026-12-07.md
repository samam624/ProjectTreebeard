# MSV4 final configuration: firmware and software audit (2026-12-07)

The final MSV4 configuration (maintainer, 2026-12-07): R15 = 5.6 kohm on all five boards (the
netlist says 1 kohm), R13 = 4.42 Mohm, two 60 mAh cells in parallel, coated. Physical state is in
`MSV3/fleet.json` `msv4_boards`; this records what in the code still assumed an older resistor
and what was changed. Deployed the same evening at the maintainer's approval: see the end.

## What assumed the old R15, and what it does now

| Where | Before | Now |
|---|---|---|
| `MSV4_Moisture_BLE_Sleep.ino`, `MSV4_Probe_Bringup_BLE.ino` | `MSV4_RS_OHMS` default 1000; comments "R15 (1k)" | default 5600, range-checked 500-20000 at compile time; comments say 5.6 k fitted, 1 k in the netlist |
| Moisture sketch, Cp | built with no `-CpCentiPf` it calibrates Cp at boot on an open reading (Rsoil >= 400 kohm), which never happens at 5.6 kohm (air reads 120-137 kohm), so such an image reports Cp 0 and every Cd reads high by ~8.9 pF | refuses to compile above 1 kohm without `MSV4_CP_CENTI_PF`, unless `MSV4_ALLOW_UNCALIBRATED_CP` is defined |
| `arduino_msv4_probe.ps1` | `-RsOhms` default 0 ("leaves 1000") | default 5600, always passed; new `-AllowUncalibratedCp`; a moisture build above 1 kohm without `-CpCentiPf` is refused before compiling |
| `msv4_adv_scan.py` | `--rs-ohms` required for `--read-build`; function defaults 1000 | default 5600; self-test keeps its 1 kohm cases explicit and adds 5.6 kohm ones (11.2 mV switch floor, 33 mV = 554 kohm path) |
| `msv4_experimental_moisture.py` | one `SWEEP_RS_OHM = 1000` for every boot | R15 per boot: board 1's entries 1 kohm, board 2's 3.3 kohm, any other boot (sensor 14's) 5.6 kohm (`FITTED_RS_OHM`); a self-test refuses an older value on a boot after 2026-11-20 |
| `msv4_bode_figure.py` | Rs 1000, Cp from the sensor's first entry | Rs and Cp from the plotted boot; refuses a file spanning boots |
| Receiver `MobileAppPage.h` (History page) | `MSV4_SWEEP_RS_OHM = 1000`; no sensor 14 entry; one 60 s wake period | `rsOhm` per baseline entry, default 5600; sensor 14 entry with its 600 s wake period; `verify_msv4_history_decode.mjs` now takes the table from the Python script itself |
| Receiver `.ino` comment | "its 1 kohm source resistor" | 5.6 kohm since 2026-11-21 |
| `test_msv4_warm_fit.py` | read `SPEC_RS = <number>` from the sketch | reads `MSV4_RS_OHMS`; 13/13 pass at 5600 |
| `test_msv4_cp_calibration.py` | ran at the sketch's Rs | pinned to its 1 kohm design (the rule cannot run at 5.6 kohm) and checks the sketch's compile guard; 13/13 pass |
| `PIN_NET_REFERENCE.md` | R15 = 1 kohm | annotated: 5.6 kohm fitted on every board |
| Cloud hourly series (migration 045) | an MSV4 in air read moisture 0 only at 1 kohm (open) | Rsoil >= 60 kohm on scale 4 is "nothing conducting" (0), so region.ts sees an insertion, not a watering; see below |

Left as they are, because they describe the data they were run on: `msv4_r15_noise_compare.py`,
`msv4_circuit_fit_figure.py` (board 2 at 3.3 kohm), `msv4_electrode_compare.py` (the 1 kohm design),
the 3300 self-test values in `msv4_cloud_sweeps.py` and `msv4_raw_sweep_models.py`,
`test_msv4_spectrum_fit.py` (the 1 kohm fit design harness) and the procurement CSVs.

Compile checks, through `arduino_msv4_probe.ps1` only: the moisture sketch with `-CpCentiPf 896`,
with `-AllowUncalibratedCp`, and the bring-up console all build; the moisture sketch with neither is
refused. The receiver builds (2,329,750 bytes) and its build-time verifiers pass.

## The cloud read board 5's insertion as a watering

At 17:27 PST on 2026-12-07 the snapshot served sensor 14 as calibrated, last watered 12-04 22:00
PST (the insertion hour, fleet.json), dry bound 5,769. Replaying region.ts on sensor 14's hourly
medians reproduces it: the 12-04 22:00 rise from an air level of 5,102 is booked as a watering
("first scale", settled 14,000). region.ts tells an insertion from "nothing conducting" (hourly
median 0); at 1 kohm air was open and stored 0, at 5.6 kohm it stores ~5,100. With migration 045's
rule the same replay books no watering ("no watering has settled yet").

The threshold, from every MSV4 reading on record: >= 60 kohm only on known in-air stretches
(sensor 11 on the desk 10-14/15 and at the 11-20 pull: 1,927 readings; sensor 14 on 12-04: 32);
no soil reading of any board has reached 40 kohm. Sensor 14 had no stored line yet, so nothing
needs clearing once the migration is applied.

## Per-board firmware still owed (nothing flashed)

Every field image: moisture sketch, `-RsOhms 5600` (now the default), the board's own
`-CpCentiPf`, the cadence the maintainer chooses.

| Board | Sensor | Running (fleet.json) | Cp for its build |
|---|---|---|---|
| 1 | 10 | bring-up console 262177 | 895 (spectrum open, 2026-11-20) |
| 2 | 11 | bring-up console 262177 | 892 (spectrum open, 2026-11-20) |
| 3 | 12 | fast1 262181 (1-min test cadence) | 886 |
| 4 | 13 | fast1 262182 (1-min test cadence) | 891 |
| 5 | 14 | fresh1 262176, Cp 0 (fleet; its 10-minute wakes suggest a later image, not read over DIS) | 894 (DIS 'boot open 8.94 pF' in air, coated) or 896 (bring-up refit at 5.6 kohm) |

Sensor 14 on Cp 0 is consistent within its boot: Cd and its air value both include the node Cp,
so the soil-coupled reading cancels it; only the absolute Cd and the residual-of-signal differ.

## Deployed 2026-12-07 evening (maintainer: "approve")

- Migration 045 applied with `supabase db push --linked`. Live check (`cloud/scripts/region_live_check.mjs`):
  sensor 14 "not ready: no watering has settled yet", 0 waterings (was a 5,769 dry bound from its insertion).
- `receiver-snapshot` deployed: its row also carries `uncertain` (region.ts rule 6, a disturbed probe).
- Phone dashboard v23 deployed to Netlify (v22 said "Watering window open"; renamed to "Water now" the same evening): no advice on a stale or fault-only reading, and the same
  Learning this pot / Timing uncertain / Water now states as the receiver.
- Main receiver flashed `window-states-v2` (v1 said WINDOW OPEN; v2 says WATER NOW) (DisplayCenter/docs/ESP32_DISPLAY_FLASHING.md).
- Final probe images built and signed, version 262190, every board's preflight passed (not transferred):
  `MSV4/.arduino-build/msv4-out/MSV4_Moisture_BLE_Sleep-v262190-prod-final-b<N>-2026-12-07-signed-ota.zip`,
  production recipe (10-minute moisture cadence), `-SensorId` 10-14 and `-CpCentiPf` 895 / 892 / 886 / 891 / 894.
  Boards 1-4 were not advertising (last stated: unplugged for coating, 2026-11-21). Board 5 is held
  until its half-pull test is classified: the update reboots it in soil, and its new boot needs an
  air entry carried from the old one, Cd in air 23.97 - 8.94 = 15.03 pF on the built-in Cp.
