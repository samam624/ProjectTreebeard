# MSV4 sleep current: where 10-15 µA comes from, and the power-saving audit against MSV3

**MSV4 sleep current has never been measured.** The 10-15 µA in every MSV4 power model is MSV3's.

## The MSV3 measurement

2026-08-21, `MSV3/docs/MSV3_BENCH_TEST_PLAN_2026-08-21.md`, Test 2: a meter in series with the battery,
the bring-up sketch's `sleepbench`, BLE off. 65-71 µA before the pin fix, 10-15 µA after. It was not
repeated with BLE on after the fix, nor on the production image.

## Audit of the source of 262196

| MSV3 does this before sleeping | MSV4 |
|---|---|
| Disconnects the battery divider pins (the 65-71 µA fix) | Different circuit: Q1 cuts the divider off VBAT, so its midpoint sits at 0 V. `PIN_VBAT_DIV_EN` is driven LOW (it has no pulldown, so releasing it would be wrong). |
| Disconnects the other sense and status inputs | Sketch never connects an input buffer. The four analog pins keep the reset state, which is disconnected; the bootloader restores it on every pin before starting the application. |
| Disconnects the charger status pins | No such chip |
| FDC2214 in shutdown, I2C off | No such chip or bus. Timer shut down, GPIOTE, PPI and SAADC off. |
| Mux parked so wet soil cannot leak | Both switches disabled, electrodes floating, `DRV` and `TEMP_READ` driven LOW |
| High-frequency crystal released | Same |
| LED off, connection LED off, no serial | Same |
| Sleeps in 1 s steps to feed the watchdog | Same |
| FPU flags cleared before idle (core) | Same core |

All of it runs in `allSafe()`, before the radio window on every wake. The water blink adds only the
scanner, stopped before sleep, and the LED, switched off.

MSV4 also has a 32 kHz crystal (no RC recalibration), DC/DC on, and a cycle counter switched off for sleep.
New on MSV4: the two FSUSB42 switches, at most 1 µA each.

Nothing was missing, so the image was not changed.

## What the battery history says (rough)

The 2026-10-07 burn fell 47.3 mV/h at about 7 mA (modelled: CPU on the linear regulator plus LED), so about
6.8 mV per mAh on board 1's cell. Nights at about 3.82-3.84 V on the old one-minute-radio pattern, modelled at
0.63 mAh/day of which 0.33 is not sleep:

| | Fall | Total draw | Sleep left over |
|---|---|---|---|
| Board 1, night of 2026-10-06 | 4.1 mV/day | 0.60 mAh/day | 11 µA |
| Board 2, 35 nights, as read | 4.8 ± 0.6 mV/day | 0.71 mAh/day | 16 µA |
| Board 2, temperature trend removed, 00:00-06:00 | 8.5 mV/day | 1.26 mAh/day | 39 µA |

So 10-15 µA is plausible but not shown: anything from about 10 to 40 µA fits. MSV3's old 65-71 µA would fall
about 13 mV/day, which was not seen. Board 2's cell capacity is not recorded; it is taken to be the same as
board 1's.
