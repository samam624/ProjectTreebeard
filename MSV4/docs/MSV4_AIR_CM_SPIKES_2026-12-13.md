# MSV4: contact capacitance (Cm) spikes in air, December 13, 2026

The maintainer saw Cm spikes on the History page while the probes were in air, and asked for the
cause and a possible fix in the next firmware update. This is a diagnosis from stored sweeps. No
firmware was changed, and nothing here was measured on a bench.

Data: `msv4_raw_sweeps` joined to history, sensors 10, 11 and 12 (boards 1, 2, 3), in air from
2026-12-12 22:30 PST until each went into the soil on December 13. R15 is 5.6 kohm.

## What was seen

| Sensor | Usual Cm in air | Readings above 60 pF | At the packet limit, 6553.5 pF |
| --- | ---: | ---: | ---: |
| 10 | 25 pF | 8 of 115 | 2 |
| 11 | 24 pF | 16 of 118 | 4 |
| 12 | 18 pF | 5 of 121 | 3 |

## Cause 1: the fit has almost no hold on Cm in air

- With the blade in air, going from Cm = 25 pF to infinity moves the modelled sweep by at most 0.0071
  of drive. The firmware model's residual on these sweeps is 0.0085 to 0.0094. In soil (2.9 kohm,
  139 pF) the same change is 0.27, about 39 times more.
- The residual is mostly the switched R18 load, which the firmware model leaves out (see
  MSV4_BOARD5_AIR_AND_CADENCE_2026-11-19.md). In air the "Cm" it reports is largely fitted to that.
- Refitting with the load modelled (`msv4_chopper_load_fit.py`) takes the residual to 0.0033-0.0037.
  Usual Cm becomes 1.8-2.2 pF. All 28 spike sweeps that were stored come out at 1.8-7.9 pF, against
  60-6553 pF.

## Cause 2: one chopper phase reading sometimes goes wrong

- On sensors 11, 12 and 14, single frequencies jump by a fixed step and back. The size and angle of
  the step are the same on all three boards.
- On the current builds it is mostly 667 kHz, 1.33 MHz and 2.67 MHz (sensors 11, 12), and also
  2 MHz on sensor 14. Over all
  stored sweeps of the three, 12-20 % of consecutive pairs have it at each of those four frequencies,
  and at most 1 % at each 16-phase one.
- It is not limited to air. Sensor 11 has it on every day of sweeps since 2026-10-15.
- An error in ONE phase reading explains nearly all of it: the second phase (i = 1), or the one
  opposite it (i = M/2 + 1). Those two cannot be told apart from a sweep. The error is about 35 to
  50 mV in that phase's SENSE reading, with a smaller one of opposite sign in DRV.
  `msv4_phase_jump_check.py` reproduces this.
- Replacing the jumped points: the highest in-air Cm falls to 29 pF (sensor 11) and 30 pF (sensor 12).
- Sensor 10 has its own version of it. See the addendum of December 14.

Cost in soil, scatter about the trend, 2026-12-13 20:30-23:50 PST, 19-20 readings each:

| Sensor | Rsoil as measured | Jumps replaced | Cd as measured | Jumps replaced |
| --- | ---: | ---: | ---: | ---: |
| 10 | 0.44 % | 0.29 % | 0.65 % | 0.36 % |
| 11 | 0.42 % | 0.12 % | 0.92 % | 0.15 % |
| 12 | 0.58 % | 0.13 % | 0.54 % | 0.13 % |

This is an upper estimate of the gain, since the replaced points came from a smooth trend through the
same readings. Cm barely changes (0.11-0.13 % as measured).

## Not established

- Why that phase reading goes wrong. The stored sweep is already summed over the phases, so this
  needs per-phase SENSE and DRV readings from an unsealed board.
- Whether charging or sun adds to it: 16 of the 29 spikes fell in the 08:00-13:00 window test.

## Candidate fixes, none built

1. Firmware: for a symmetric chopper, phase i plus phase i + M/2 must give the same sum at one
   frequency. A pair whose sum is off by tens of mV can be detected on the probe and read again.
   This works on either channel and needs no model. Whether a second reading clears the error is
   what the bench check must show.
2. Display: do not plot Cm when the reading is an in-air one. No probe update needed.
3. Firmware: add the R18 load to the fit. It removes the air spikes at the source, but it also
   shifts soil readings (up to about 8 % at 15 kohm) and so breaks comparison with stored history.

## Addendum, December 14: outside review, checked

The maintainer passed on a review by another model. Checked here against the code and the stored sweeps:

- **Board 1's step, CONFIRMED.** It is at 250, 333, 500 and 1000 kHz, the four 16-phase frequencies, at
  63-68 degrees and 5.4-7.2 counts of 1/2048 (18 to 28 of 138 sweep pairs each). The detector above
  missed it: it starts at 10 counts and 95 degrees. One phase explains it here too: i = 5 (or 13) of
  16, SENSE off by 30-37 mV. Board 3 shows the same step at 1 MHz (8 of 140 pairs).
- **A third cause, CONFIRMED: the warm fit can keep a saturated Cm.** fitNearAnchor() compares only Rsoil
  and Cd with the last full fit, so a Cm at the limit is carried on. Sensor 10 wake 78 was sent as
  6553.5 pF, and its own sweep fits best at or below 25 pF (residual 88.1e-4, against 89.7e-4 at the limit).
  The review's replay of the production code gives 17.9 pF from a cold start. Sensor 12 at 08:44 and
  09:24 are the same kind.
- The bench test should capture both channels and both orientations per phase, re-read a bad pair with
  the timer running, then again after a timer restart, and also run the phases in reverse order.

Firmware findings from the same review, all present in the code, none fixed yet:

| Finding | Effect |
| --- | --- |
| millis() wraps with the 1024 Hz tick after 48.5 days and jumps by 28 h, so the advertising-stall guard resets a healthy probe | one reboot per 48.5 days, in the installed builds too; first due about 2027-01-30 on boards 1-3 |
| frontEndStop() runs without the ownership check frontEndStart() makes | only if another component ever claims those PPI or GPIOTE channels |
| saadcCalibrateAndReadZero() ignores a calibration timeout | battery and temperature only |
| The receiver's water beacon ignores a card's auto-calibration switch | a probe could blink while its card shows a raw number; the blink is not flashed yet |

## Board 5 trial of candidate fix 1, December 16

The maintainer asked to try the fix on board 5 (sensor 14, unsealed, in the Begonia). Image 262203,
`MSV4-BUILD:prod10-v2-pc-b5-2026-12-16`: 262198's options (`-SensorId 14 -RsOhms 5600
-MoistureEveryNWakes 10 -FreshOnly -ReportBootOpenCp -AllowUncalibratedCp -WaterBlink`) plus
`-PhaseCheck` (`MSV4_PHASE_CHECK`). Without that flag a build makes the same reads in the same order
with the same arithmetic as before.

What the check does, in `specMeasure()`: the m phase readings of a frequency are kept; phase i and
phase i + M/2 read complementary halves of the period, so each pair's sum is the period's average and
must match the other pairs'. A pair more than 15 mV off the median sum, on SENSE or DRV, has both phases
read again (up to twice); a re-read that agrees replaces them. The phase that changed more was the
wrong one; if its wrong value sits within 5 mV of the other phase's value, it counts as "inverted"
(its chopper ran upside down).

Suspicion it tests (inferred from the code, not measured): the bad phases are the ones whose chopper
toggle is due 1-4 timer ticks after `TASKS_START` (k = n/M for i = 1, and b = n/M for i = M/2 + 1). A
missed first toggle would run that whole phase inverted, a fixed-size error, as seen.

Readout: a service of its own (`4d535634-adc0-4e52-a001-000000000020`, characteristic ...0021), begun
after every other service so no existing handle moves. Text
`s<sweeps> <N>:<flagged>/<cleared>/<stuck>/<inverted>~<worst clean mV> ... L<N>p<phase><error mV>`,
read by `msv4_adv_scan.py --read-build` (parser self-tested).

Baseline, sensor 14 on 262198, last 120 h before the update (`msv4_phase_jump_check.py --sensors 14
--since-hours 120`): jumps in 678 sweep pairs at 2 MHz 99 (14.6 %), 667 kHz 72 (10.6 %), 1.33 MHz 67
(9.9 %), 2.67 MHz 40 (5.9 %); the 16-phase frequencies 15, 13, 7 and 1 (at most 2.2 %). Best phase at
each affected frequency i = 1 or its opposite.

Pass condition: the stored sweeps after the update show the jump rate at those four frequencies near
the 16-phase level, and the readout shows the flagged pairs cleared by the re-read.

### Result, December 24: the jumps are gone, but not because of the check

Measured on board 5 (sensor 14, in soil) over the 169 h after the update.

| Frequency | Jumps before, 120 h | After, 934 sweep pairs |
|---|---|---|
| 2 MHz | 14.6 % | 0 |
| 667 kHz | 10.6 % | 0 |
| 1.33 MHz | 9.9 % | 0 |
| 2.67 MHz | 5.9 % | 0 |

- The checker itself still works: over a window that includes the time before the update it finds the
  old jumps (99, 72, 67, 40), and on boards 2 and 3, still on 262192, it finds 52 to 519 per frequency
  in 1,839 pairs.
- Wake-to-wake noise, 30 h before against 30 h after: Rsoil 0.85 % to 0.32 %, moisture value 33.5 to 14.7.
- No step at the update: the 3 h median moisture value went from 11523 to 11501. Rsoil rose 3 % while the
  tip cooled 1 C, the way it was already moving.
- No restart; 1,016 readings stored from 1,018 wakes.
- **The check never fired.** Read over BLE at 00:57 PST on December 24, wake 1022 of the same boot: 2,044
  sweeps, 0 pairs flagged at every frequency, clean pairs within 7.0 to 11.0 mV (tolerance 15). So the
  re-read did not remove the jumps. What did is NOT known. The same build also changed when the arithmetic
  runs (after all the phases are read, not between them); whether that matters is untested.
- **The re-read code has therefore never run on hardware.** Boards 2 and 3 still show the jumps, so it
  could run for the first time on a sealed probe. Make it run on board 5 first.

### The re-read exercised on board 5, December 24

`MSV4_PHASE_TOL_DECI_MV` sets the tolerance at build time (default 150, which is 15.0 mV; the wrapper's
`-PhaseTolDeciMv` accepts it only with `-PhaseCheck` and a build tag starting with `test`). With the
default the image is byte-identical to one built before the option existed.

Board 5 ran 262205, `MSV4-BUILD:test-reread-b5-2026-12-24`, with a tolerance of 2.0 mV, so ordinary noise
gets flagged. Read over BLE after its first wake:

- 2 sweeps, 20 pairs flagged at 8 frequencies, 12 cleared by the re-read, 8 left as first read, 0 called
  inverted. Every branch except "inverted" has now run on hardware.
- The readings were normal on both wakes heard, 09:49:30 and 09:59:27 PST: Rsoil 5387 and 5386 ohm, Cd 39.90
  and 39.93 pF, 4109 and 4111 mV. No restart.

All five boards run 262206 (`prod10-v5-b<N>-2026-12-24`) since 11:32 PST on December 24: the same source with
the normal 15 mV tolerance. 262204 was never flashed. Order 5, 4, 2, 3, 1; each build string was read back and two
wakes heard. First wake on each: 2 sweeps, 0 pairs flagged.

| Board | Rsoil at 25 C before, 00:40-00:47 PST | After, second wake | Cd before | Cd after |
|---|---:|---:|---:|---:|
| 1 (sensor 10) | 3523 | 3596 | 36.10 | 35.24 |
| 2 (sensor 11) | 5583 | 5648 | 29.84 | 29.11 |
| 3 (sensor 12) | 6602 | 6612 | 26.26 | 25.75 |

The boards are in soil that dried for about 10 hours between the two readings. Still to check: the jump rate on boards
1, 2 and 3 from the stored sweeps after a few days (`msv4_phase_jump_check.py`).
