# MSV4 power characterization on board 4: bench plan (2026-12-16)

**No MSV4 supply current has ever been measured.** Every current in `MSV4/research/power/msv4_power_budget.py`
is a datasheet figure or an assumption, and its sleep current (10-15 µA) is borrowed from MSV3
(`MSV4_SLEEP_CURRENT_AUDIT_2026-12-12.md`). Two readings on board 4 replace the two numbers that
matter: the **sleep floor** and the **charge per wake**.

Method: an ammeter **in series with the cell at J1**, as in MSV3's 2026-08-21 sleep test. Board 4 is
unassembled, so J1 is reachable. Physical state is in `MSV3/fleet.json`, board 4,
`physical_state.power_test_2026_12_16`.

## The meter: Keysight EDU34450A

From the EDU34450A User's Guide ("Measuring DC Current", "Statistics", "Data Log"):

- DC current ranges **10.0000 mA, 100.000 mA**, 1.00000 A, 3.0000 A. **There is no µA range.**
- Shunt **1 Ω on both the 10 mA and 100 mA ranges** (0.1 Ω on 1 A and 3 A). Front-panel 4 A fuse.
- `[–]` / `[+]` select a range manually. `[Range]` turns autorange back on, so don't press it during
  the test.
- Statistics: `[Shift] > [Null] | Math > Function Statistics > Statistics ON`. It shows min, max,
  average and the number of readings, and **turning it on clears it**.
- Data Log holds up to 5000 readings, but they come off only over USB/LAN (`DATA:DATA? NVMEM`)
  or 12 at a time on screen, so this plan uses Statistics instead.
- The accuracy table is in the datasheet, not the user guide, and the datasheet could not be
  downloaded. The open-lead zero below removes the offset; check the datasheet if the result is
  close to a decision.

The 1 Ω shunt drops only about 25 mV at the ~25 mA radio peaks, so **the board can run straight
through the meter on either range**. The bypass switch an earlier version of this plan needed for a
µA range is not needed with this meter.

## What board 4 does while you measure

It runs **262182** (`fast1-rs5600-2026-11-21`), and it stays on that image for this test. Every 60 s:

1. wakes and measures (sweep and fit, about 1-3 s with the blade in air)
2. **two 30 ms LED blinks**, 120 ms apart, which are your cue
3. connectable advertising window, about 5 s
4. sleeps for the rest of the minute, waking once a second to feed the watchdog

Production (262192) does the same wake once every 10 minutes, so a charge per wake measured here
carries straight over.

- **Ignore the first 5 minutes after the cell is connected.** The first wake also measures open
  Cp, the first 3 wakes always get a long window, and DC/DC switches on only after the first
  window.
- **Battery saver:** below 3500 mV the board measures every 30th wake and stops blinking. Test with
  the cells at about 4.0 V.

## Hookup

- **Cells at about 4.0 V, already paralleled.** The BQ25504 switches the load on at VBAT_OK rising
  3.73 V (3.61-3.79 V) and off at 3.37 V falling (BOM thresholds).
- **Supply off and disconnected from SP.** Anything on SP charges the cell, and that current runs
  backwards through the meter.
- Meter on **DCI**, cell **+ to the `3A` jack**, **`LO` to J1 +**. Cell − goes straight to J1 −.
  With this polarity the board's draw reads positive; a negative reading means charge current.
- **Zero first, with the cell unplugged:** set the 100 mA range, read it with nothing flowing, write
  it down; do the same on the 10 mA range. Subtract each zero from that range's results.
- Blade in air, untouched, on a dry non-conductive surface. **No BLE connections during the test**
  (no `--read-build`): a connection keeps the radio on.
- Optional proof that nothing reset: from a laptop nearby run
  `python MSV4/scripts/msv4_adv_scan.py --sensor 13 --seconds 1800 --csv board4_power.csv`.
  The wake counter must keep climbing by 1 a minute, and it logs battery mV on every wake.

## Test 1: average over whole minutes (wakes included)

- **100 mA range** (no overload at the radio peaks; 1 µA resolution), Resolution Slow.
- Connect the cell, wait out the first 5 minutes, then turn **Statistics ON**.
- Leave it at least **10 minutes** (10 or more wakes). Record average, min, max, N and the elapsed
  time, and the cell voltage before and after.

Modelled, not measured: **87-99 µA** (sleep 3-15 µA plus **5.05 mC per wake**: advertising 1.49,
sweep 1.80, fit 1.71, LED 0.06).

## Test 2: sleep floor

- **10 mA range** (0.1 µA resolution). The radio peaks overload this range during a wake. That is
  harmless, but it ruins the statistics, so each average covers one sleep gap only.
- If the board resets on the range change (the blinks stop and a fresh boot starts), wait 5 minutes
  again before reading.
- Each minute: see the double blink, **wait 10 s**, turn **Statistics ON** (this clears it), and at
  **about 45 s after the blink** write down average, max and N, then turn Statistics OFF before the
  next wake. Repeat for 5 or more minutes.
- **Max is the check:** it should stay in the µA. An overload or a mA-sized max means a wake got
  into the window, so discard that minute.
- The once-a-second watchdog wakes belong to sleep and are meant to be in the average.

What would explain each result (none of these are MSV4 measurements):

| Sleep floor | What it would mean |
|---|---|
| ~3.5-4 µA | the chip's System ON + RTC figure (~3 µA) plus the BQ25504 (0.33 µA) and the LDO (~0.03 µA): nothing extra leaking |
| 10-15 µA | the MSV3 figure the model uses |
| 20-40 µA | still fits the battery history; something is drawing current that the sleep audit did not find |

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

| | Range | Zero | Elapsed / N | Average | Min / Max | Cell V before / after | Notes |
|---|---|---|---|---|---|---|---|
| Test 1 | 100 mA | | | | | | |
| Test 2, gap 1 | 10 mA | | | | | | |
| Test 2, gap 2 | 10 mA | | | | | | |
| Test 2, gap 3 | 10 mA | | | | | | |
| Test 2, gap 4 | 10 mA | | | | | | |
| Test 2, gap 5 | 10 mA | | | | | | |
