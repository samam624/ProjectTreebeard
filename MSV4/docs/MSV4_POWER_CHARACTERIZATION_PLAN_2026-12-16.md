# MSV4 power characterization on board 4: bench plan (2026-12-16)

**No MSV4 supply current has ever been measured.** Every current in `MSV4/scripts/msv4_power_budget.py`
is a datasheet figure or an assumption, and its sleep current (10-15 µA) is borrowed from MSV3
(`MSV4_SLEEP_CURRENT_AUDIT_2026-12-12.md`). Two readings on board 4 replace the two numbers that
matter: the **sleep floor** and the **charge per wake**.

Method: an ammeter **in series with the cell at J1**, as in MSV3's 2026-08-21 sleep test. Board 4 is
unassembled, so J1 is reachable. Physical state is in `MSV3/fleet.json`, board 4,
`physical_state.power_test_2026_12_16`.

## What board 4 does while you measure

It runs **262182** (`fast1-rs5600-2026-11-21`), and it stays on that image for this test. Every 60 s:

1. wakes and measures (sweep and fit, about 1-3 s with the blade in air)
2. **two 30 ms LED blinks**, 120 ms apart, which are your cue
3. connectable advertising window, about 5 s
4. sleeps for the rest of the minute, waking once a second to feed the watchdog

Production (262192) does the same wake once every 10 minutes, so a charge per wake measured here
carries straight over.

- **Ignore the first 5 minutes after plugging in.** The first wake also measures open Cp, the first
  3 wakes always get a long window, and DC/DC switches on only after the first window.
- **Battery saver:** below 3500 mV the board measures every 30th wake and stops blinking. Stay well
  above that.

## Hookup

- **Cell ≥ 3.8 V open circuit.** The BQ25504 switches the load on at VBAT_OK rising 3.73 V
  (3.61-3.79 V) and off at 3.37 V falling (BOM thresholds). Below about 3.75 V the board may not
  start at all.
- Break the **+ lead** between the cell and J1 (PH-2.0) and put the meter in it. Check polarity
  before connecting.
- **Bypass:** a clip lead or a toggle switch across the meter's current terminals.
- **Panel disconnected or covered.** In light, charge current runs backwards through the meter.
- **Manual range only.** Auto-ranging can open the circuit for a moment and reset the board. Set
  the range with the bypass closed, and never change range while the bypass is open.
- Blade in air, untouched, on a dry non-conductive surface. **No BLE connections during the test**
  (no `--read-build`): a connection keeps the radio on.
- Optional proof that nothing reset: from a laptop nearby run
  `python MSV4/scripts/msv4_adv_scan.py --sensor 13 --seconds 1800 --csv board4_power.csv`.
  The wake counter must keep climbing by 1 a minute, and it logs battery mV on every wake.

## Test 1: average over whole minutes (wakes included)

- **Range:** one that carries the ~20-25 mA radio peaks with a small burden voltage. On a bench DMM
  that is normally the **100 mA range**. Don't use the 10 mA range: the radio peaks overload it. The
  burden at 25 mA must stay under about 0.1 V.
- **Bypass open for the whole run.** This range is safe through the wakes.
- First, with the bypass **closed**, read the offset (the meter should read about 0). Subtract it.
- Longest integration the meter offers (NPLC 10-100), autozero off if it has the option. Use
  statistics (mean) or a datalog for **at least 10 minutes** (10 or more wakes).
- Record: mean, min, max, number of readings, duration, cell voltage before and after.

Modelled, not measured: **87-99 µA** (sleep 3-15 µA plus **5.05 mC per wake**: advertising 1.49,
sweep 1.80, fit 1.71, LED 0.06).

## Test 2: sleep floor

- **Range:** the lowest range that holds about 50 µA (for example 100 µA). A µA range has a large
  shunt, so a wake through it can pull the voltage the board sees below the 3.37 V load-off
  threshold and reset the board (inferred from typical shunt values, not measured). **The bypass
  stays closed except inside the sleep gap.**
- Each minute: see the double blink, **wait 10 s**, open the bypass, give it 5 s to settle, read for
  about 20 s, then **close the bypass by 45 s after the blink**. Repeat for 5 or more minutes.
- The once-a-second watchdog wakes belong to sleep, so let each reading average over at least 1 s.
- If the board resets (the counter restarts, or the blinks stop for a minute), the bypass was open
  through a wake. Close it and redo that minute.

What would explain each result (none of these are MSV4 measurements):

| Sleep floor | What it would mean |
|---|---|
| ~3.5-4 µA | the chip's System ON + RTC figure (~3 µA) plus the BQ25504 (0.33 µA) and the LDO (~0.03 µA): nothing extra leaking |
| 10-15 µA | the MSV3 figure the model uses |
| 20-40 µA | still fits the battery history; something is drawing current that the sleep audit did not find |

## Test 3 (only if the meter digitizes)

Some bench DMMs and current analyzers can capture a waveform at 10 kSa/s or faster. If yours can,
capture one wake on the 100 mA range. That gives the measurement time, the LED current (1 mA was
assumed) and the height and count of the advertising events. A scope across a known shunt works
too.

## Turning the readings into the budget

```
Q_wake  [mC]    = (I_avg - I_sleep) [µA] x 60 s / 1000
I_prod  [µA]    = I_sleep + Q_wake x 1000 / 600 s          (production, one wake per 10 min)
mAh/day         = I_prod x 24 / 1000
days, no sun    = 120 mAh / (mAh/day)                       (2 x 60 mAh in parallel)
```

Modelled production: 11-23 µA, 0.27-0.56 mAh/day. The measured values replace `SLEEP_UA` and
calibrate the per-wake terms in `msv4_power_budget.py`.

## Record sheet

| | Range | Bypass | Duration / N | Mean | Min / Max | Cell V before / after | Notes |
|---|---|---|---|---|---|---|---|
| Offset | | closed | | | | | |
| Test 1 | | open | | | | | |
| Test 2, min 1 | | gap only | | | | | |
| Test 2, min 2 | | | | | | | |
| Test 2, min 3 | | | | | | | |
| Test 2, min 4 | | | | | | | |
| Test 2, min 5 | | | | | | | |

Meter make and model: ____________ (send it and its burden-voltage and offset specs can be checked
against this plan)
