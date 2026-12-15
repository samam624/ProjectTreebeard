# MSV4: raising VBAT_OV to ~4.1 V for a larger cell (2026-12-04)

> **FITTED 2026-12-04 on all five boards (1-5).** The maintainer said "Ok all 5 resistors replaced,
> all solders look clean". **Board 5 (sensor 14) capped at 4108-4115 mV telemetry on 2026-12-05**, in direct sun
> on 2 parallel cells: K = 1857-1860 mV, inside the predicted 4080-4125 mV. Boards 1-4 are not yet measured (section 4). Current
> per-board state is in `MSV3/fleet.json` (`msv4_boards.boards[].physical_state.r13`).

## PLAN (maintainer chose 2026-12-04)

**R13: 4.99 MΩ → 4.42 MΩ.** R11 stays 5.36 MΩ.

- Part: 4.42 MΩ 1 %, LCSC C332857, marking `4424`. It is the same value as R2 (MPPT top), so it
  should already be in stock. Meter it before fitting.
- R13 is the VBAT_OV leg from BQ25504 pin 6 (`VBAT_OV`) to GND
  (`hardware/reference/PIN_NET_REFERENCE.md`, `VBAT_OV` = R11-1, R13-2, U-6).
- Which boards: NOT STATED. New cell: capacity and type NOT STATED. This plan assumes a standard
  4.20 V LiPo with its own protection board.
- Clean the flux under R11 and R13. Leakage across R13 raises the cap.
- Boards 1-4 were planned for conformal coat and epoxy sealing on 2026-11-22. Whether that was done
  is not recorded. If it was, strip the coat locally around R13.

The maintainer's reasoning: no MSV4 board has been seen charged up to 3.9 V, so a nominal ~4.1 V
ceiling is the useful one. MSV3 probes are being retired, so this plan covers MSV4 only. The
MSV3 probe 4 plan is a separate document (`MSV3/docs/MSV3_PROBE4_VBAT_OV_TO_4V1_2026-12-02.md`),
and its divider naming differs.

## 1. Calibration: board 1's real ceiling, measured

```
VBAT_OV = 1.5 · VBIAS · (1 + R11/R13)        R11 top (VRDIV), R13 bottom (GND)
as built: 1 + 5.36/4.99 = 2.0742
```

Board 1 (sensor 10) charged up to the same reading on two days
(`MSV4_OUTDOOR_SOLAR_CHARGE_TEST_2026-10-06.md`): it held at 3820-3829 mV in sun at 27-28 °C, then
at 3836-3839 mV once the board cooled. Taking 3825-3839 mV telemetry as the cap:

```
K = 1.5 · VBIAS (telemetry units) = 3825-3839 / 2.0742 = 1844-1851 mV
```

That is VBIAS ≈ 1.229-1.234 V in telemetry units, the low half of the datasheet's 1.21-1.27 V.
MSV3 probe 4 measured K = 1864 mV the same way. Neither board's battery ADC has been checked
against a DMM.

Boards 2-5 have never been seen held at their cap, so only the datasheet range applies to them.
Their 3.96-4.01 V console readings (boards 2, 3, 5) say nothing about it. Board 2's was a fresh
cell (`MSV4_BOARD2_BRINGUP_2026-10-13.md`). For boards 3 and 5, whether anything was on SP is not
recorded. A cell above VBAT_OV draws no charge, so its reading carries no information about the
cap.

## 2. Options from stock (single-part swaps)

| swap | divider sum | board 1 (calibrated) | unmeasured board, VBIAS 1.21-1.27 V and ±1 % |
|---|---:|---:|---:|
| none (as built) | 10.35 MΩ | 3825-3839 mV (measured) | 3.77-3.95 V |
| R11 → 5.9 MΩ | 10.89 MΩ | ~4025-4040 mV | 3.92-4.20 V |
| **R13 → 4.42 MΩ (chosen)** | **9.78 MΩ** | **~4080-4095 mV** | **3.97-4.26 V** |
| R13 → 4.12 MΩ | 9.48 MΩ | ~4245-4260 mV | too high |

The swap to 4.42 MΩ was chosen over 5.9 MΩ for ~60 mV more storage. Its datasheet worst case,
4.26 V, can only occur on a board whose cap has not been measured. Both chips measured so far
would land at ~4080-4125 mV.

Stocked values searched: 1.00, 3.48, 4.12, 4.42, 4.99, 5.36, 5.6, 5.62, 5.9 and 10 MΩ, singly and
as a part stacked in parallel on the existing one. No other single swap lands between 4.0 and 4.2 V.

## 3. Ratings re-checked at the 4.26 V worst case

| part | limit | at 4.26 V |
|---|---|---|
| BQ25504 VBAT | 5.5 V | ✓ |
| TPS7A0233 IN (U2) | 6.0 V | ✓ |
| Q1 NTZD3155 V_GS (`COMPONENT_INDEX.md` asks for this re-check) | ±6 V | −4.26 V ✓ |
| nRF52840 AIN0 through R5/R9 (100k/100k) | ≤ VDD 3.3 V | 2.13 V ✓ |
| TI threshold order `OV ≥ OK_HYST > OK_PROG ≥ UV` | | 4.09 ≥ 3.728 > 3.369 ≥ 3.040 ✓ |

VBIAS moves all four thresholds together, so the order survives its tolerance.

## 4. Verify, per board

1. Put it in strong sun until it caps. The hourly median should flatten at ~4.08-4.13 V on the
   dashboard (board 1: ~4.09 V).
2. If any board climbs past ~4.15 V, take it off the panel and check that board's R13.
3. Record the measured plateau, then move this rework into that board's
   `physical_state.mods` in `MSV3/fleet.json`.

The body-diode overcharge path seen on MSV3 does not exist here. The 2 V panel reads 2.11 V
loaded, well below the cell, so VBAT_OV is the only limit.

**Measured on the sealed boards, 2026-12-13, in window sun (telemetry mV):**

| Board | Sensor | Start (09:15 PST) | Plateau | Flat since |
|---|---|---:|---:|---|
| 1 | 10 | 3952 | 4075-4083, median 4080 | 11:20 |
| 2 | 11 | 3956 | 4068-4076, median 4073 | 11:10 |
| 3 | 12 | 3861 | at least 4090, still rising ~3 mV per reading at 12:44 | not yet |

## 5. What it buys (inferred)

On a generic LiPo open-circuit curve, the present ~3.83 V cap is about 45 % state of charge. The
load switches off at VBAT_OK falling (3.369 V nominal), which is about 0-2 %. A ~4.09 V cap is
about 85 %, so each cell gives about 1.8x as much usable charge, on top of the larger cell. None of
this is measured on MSV4. The cap is reached while charge current is still flowing, so the
resting state of charge will be somewhat lower.

## 6. Follow-up after fitting

- The receiver's `MSV4_BATTERY_FULL_MV = 3820` (`Treebeard_ESP32_Display_Runtime.ino` and
  `MobileAppPage.h`) shows 100 % for everything above 3.82 V. Raise it to the newly measured
  plateau.
- `hardware/reference/COMPONENT_INDEX.md` "As populated" OV row: change it once the part is fitted.
