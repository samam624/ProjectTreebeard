# Why the Begonia line looks cleaner than the Alocasia line (2026-11-04)

**Question (maintainer, 2026-11-04):** sensor 11's moisture reading looks much cleaner than
sensor 10's. Is that board 2's 3.3 kohm R15 doing its job?

**Answer: no, it comes from the pot size.** Per reading, both boards are equally noisy. The
Begonia pot is small, so each gram of water moves its reading about twice as far as it moves the
Alocasia's. The same sensor noise therefore shows up as about half as many grams.

Script: `MSV4/research/impedance/msv4_r15_noise_compare.py` (reads the two caches). Window: 10-28 00:00 PDT to
11-04 12:00 PST, with the 24 h after each watering left out (Alocasia watered 10-30 15:37). Both
pots were on the same shelf over this window (maintainer, 11-01).

## Measured

| | sensor 10 (board 1, R15 1k, Alocasia) | sensor 11 (board 2, R15 3.3k, Begonia) |
|---|---|---|
| readings in window | 9371 (1-min test cadence) | 990 (every 10th minute) |
| median Rsoil / Cm / Cd | 10,991 ohm / 53.1 pF / 22.13 pF | 8,828 ohm / 90.4 pF / 23.66 pF |
| tip daily range | 0.5 to 7.0 C | 1.2 to 6.5 C |
| **per-reading noise, Rsoil** | **0.68 %** (0.65 % on every 10th wake) | **0.62 %** |
| per-reading noise, Cm | 0.52 pF | 0.42 pF |
| per-reading noise, Cd | 0.063 pF | 0.105 pF |
| per-reading noise, stored number | 30 units | 27 units |
| **sensitivity to water, stored number** | **16.9 units/g** (16 weighings) | **28.1 units/g** (9 weighings) |
| sensitivity to water, Rsoil | -0.30 %/g | -0.65 %/g |
| per-reading noise in grams (stored) | 1.80 g | 0.97 g |
| white noise left in an hourly median, as plotted | ~0.29 g (60 readings/h) | ~0.49 g (6 readings/h) |
| within-day swing of hourly medians about a 24 h trend (stored) | 3.41 g rms (58 units) | 1.61 g rms (45 units) |

Per-reading noise is the scatter between successive readings (robust sigma divided by sqrt 2),
so slow drying and daily swings cancel out of it. Board 1 gives the same result on every tenth wake,
so its 1-minute cadence does not change the per-reading figure.

## What R15 should have done, and did not

Model of the front-end divider: how far it moves for a 1 % change in Rsoil, rms over the 8 sweep
frequencies, at each pot's own median soil values:

| | R15 1k | R15 3.3k |
|---|---|---|
| sensor 10's soil | 6.12e-4 of drive | 11.41e-4 |
| sensor 11's soil | 7.80e-4 | 13.86e-4 |

With 3.3k the divider moves about 1.8x further per percent of Rsoil. If the noise were a fixed
floor in the readout, board 2's Rsoil noise would be about 1.8x lower. It is 1.09x lower.
Expressed as a fraction of the drive, board 2's noise is about twice board 1's: 0.62 x 13.86e-4 =
8.6e-4, against 0.68 x 6.12e-4 = 4.1e-4.

**Inferred, not measured:** at these soil values the per-reading noise is not set by the
readout's resolution. It grows along with the signal, which points to gain or phase jitter in the
front end, or to real fluctuation at the soil contact, rather than to ADC noise. This is one
board of each type. The boards also differ in more than R15: Cm is 53 pF against 90 pF, and board
2 went through the salt and hot-water cup tests. So this is not a controlled R15 test. A 3.3k could
still help in drier soil (higher Rsoil), where a 1k divider barely moves. That range was not
covered here.

## Why the plots still look different

- **Pot size.** Each gram of water moves the Begonia's stored number 1.7x as far as the
  Alocasia's, and its Rsoil 2.2x as far. Every noise source shrinks by that factor once it is
  converted to grams.
- **The within-day swing,** in units, is 1.3x larger on the Alocasia (58 against 45 units). This
  swing includes real daytime-concentrated drying as well as any temperature leftover, so it is
  not all error.
- **White noise is not what is visible.** The Alocasia's 60 readings per hour average its white
  noise down below the Begonia's (0.29 g against 0.49 g).
- **The Alocasia figure draws seven candidate lines** and three post-watering overshoots. The
  Begonia figure draws one line, and its only watering sits before the first weighing.

## Update 2026-11-15: same processing for both, over every cycle

**Question (maintainer, 2026-11-15):** is the Begonia's number processed differently from the
Alocasia's? The Begonia looks clean and the Alocasia much worse.

**Processing is identical.** Both numbers are made by the receiver's `calibrateMsv4Moisture()`
(log10 of Rsoil, 2 %/C on the tip thermistor), the same code for both probes. The Begonia figure
plots that number as hourly medians through one straight line. The Alocasia figure
(`msv4_moisture_plot.py`) plots seven re-fitted candidates instead, so it was the more processed of
the two. The firmware does differ: board 1 runs 262166 (1-minute test cadence), board 2 runs 262172
(10-minute cadence, raw sweeps, R15 3.3k). Neither changes how the number is calculated.

Figure: `data/sensor_logs/latest/stored_vs_mass_s10_s11.png` from
`MSV4/research/moisture/msv4_stored_vs_mass_both.py`. Both panels use the same processing and the same gram
span. Each pot is fitted on its own weighings, and weighings within 24 h after a watering are left
out.

| | sensor 10, Alocasia | sensor 11, Begonia |
|---|---|---|
| weighings fitted | 46 (10-08..11-15) | 14 (10-27..11-15) |
| sensitivity | 12.0 units/g | 31.2 units/g |
| weighings off the line | 59 g rms, worst 246 g | 13.5 g rms, worst 22 g |
| per-reading noise | 24 units = 2.0 g | 30 units = 1.0 g |
| within-day wobble of hourly medians | 3.6 g rms (~43 units) | 0.44 g rms (~14 units) |

**Measured:**
- Per reading, the Alocasia is not noisier in units (24 against 30).
- Its wobble within a day is about 3x larger in units.
- Its 59 g miss comes mostly from **cycle-to-cycle offsets and overshoot**, not noise. After the
  11-10 watering it read ~+320 g at the peak and still ~+100 g days later, at the same scale
  weight where earlier cycles sat on the line. The Begonia's three cycles line up within 22 g, and
  its overshoot after watering is ~+50 g.
- The single 12.0 units/g line is a compromise across those offsets. The 11-04 figure of 16.9
  units/g came from one window.

**Inferred, not measured:** the size and decay of the overshoot fit water that stays near the blade
in a large pot (the 192-337 g waterings wet a much smaller fraction of the Alocasia's soil than of
the Begonia's) and spreads out over days. The per-cycle offset is the same kind seen on 10-21, when cycle 2 read
wetter than cycle 1 at the same weight. Neither has been tested.

### Was the Alocasia's first calibration worse? (2026-11-15, measured)

No. Each pot was fitted on its first full drying cycle (weighings more than 24 h after a watering),
and that line was carried forward unchanged to the later cycles:

| first-cycle line | Alocasia, 12.8 units/g (19 weighings) | Begonia, 29.6 units/g (10 weighings) |
|---|---|---|
| cycle 1 itself | -18..+9 g | -23..+12 g |
| next cycle | +14 g mean (-11..+44) | +15 g mean (-3..+27) |
| cycle after | +30 g mean (+18..+46) | +37 g (one weighing, 29 h after watering) |
| fourth (from 11-10) | +101 g mean (+65..+138) | n/a |

Each Alocasia cycle fitted on its own sits within 4-11 g rms. So the first calibration was as good
as the Begonia's, and so is the fit inside each cycle. What goes wrong is that each watering shifts
the line toward "wetter". The shift was the same size as the Begonia's for two cycles and then
jumped in the 11-10 cycle. Inside that cycle the number also fell at 24 units/g, against 12.8 in
cycle 1. The single 12.0 units/g line in the table above is a compromise across these shifts.

### Is the Alocasia's daily wobble thermal? (2026-11-15, measured)

Hourly medians and tip temperatures were each taken about a 24 h running median. The 24 h after
every watering was left out.

| | Alocasia | Begonia |
|---|---|---|
| hours | 738 | 370 |
| daily tip swing | 1.69 C rms | 1.66 C rms |
| wobble of the number | 35 units rms | 18 units rms |
| left over against tip temperature after the receiver's 2 %/C | -8.9 units/C, r -0.43 | +0.4 units/C, r +0.04 |
| wobble with that leftover removed | 32 units (2.7 g) | 18 units (0.6 g) |

Both pots see the same temperature swing, and on the Begonia the 2 %/C correction leaves nothing.
On the Alocasia, a perfect temperature correction would remove only about 10 % of the wobble. Most of it
is not temperature. The 11-15 table above lists 43 units for this wobble; that used the whole record
and included hours without a tip reading. Either way it is under 4 g, against the +101 g shift of the
11-10 cycle.

### Is the moisture number calculated the same way on both probes? (2026-11-16, verified)

**Which source is running.** Each installed image was rebuilt from its source commit with its
recorded build flags. Both came out byte-identical to the hex that was flashed:

| | sensor 10, board 1 | sensor 11, board 2 |
|---|---|---|
| installed (DIS-read) | 262166 `fast1min-ledafter-2026-10-11` | 262172 `prod-rawsweep-rs3300-2026-10-15` |
| source commit | 19a0b4d | 8521275 |
| flags | `-SensorId 10 -MoistureEveryNWakes 1 -CpCentiPf 869` | `-SensorId 11 -RsOhms 3300 -CpCentiPf 874` |
| rebuilt hex sha256 = deployed | c0fda79fd7c7e79e... | c93c92749136ff3e... |

**What differs between the two sources** (`git diff 19a0b4d 8521275`, sketch only):
- `SPEC_RS`: 1000 ohm on board 1 and 3300 ohm on board 2. Each matches that board's real R15.
- `Cp`: 8.69 pF on board 1 and 8.74 pF on board 2, each calibrated on its own board.
- The SAADC zero-acceptance window: -10..0 LSB on 262166 and -15..-1 LSB on 262172. A
  recalibration is oversampled on 262172.
- Measurement cadence: every minute on board 1 (test), every 10th minute on board 2.
- 262172 also sends the raw sweep in the scan response. That code only reads the sweep and does not
  change the fit.

The sweep, the electrode model, the fit and the way Rsoil is produced are the same code on both.
Every difference is a constant per board. A constant error in Rs or Cp scales Rsoil by a fixed
factor, so it shifts the log number by a fixed amount and cannot grow over time.

**Receiver.** `calibrateMsv4Moisture()` takes no sensor ID: 10000 x log10(400 kohm / Rsoil
corrected to 25 C at 2 %/C on the tip NTC). Recomputing it from each stored row's Rsoil and tip
temperature reproduces the stored number in **every row**: sensor 10, 57,405 rows (57,375 exact,
30 off by 1); sensor 11, 46,613 rows (46,590 exact, 23 off by 1). The 1-unit misses are float
rounding in the Python recomputation.

**Grams.** Neither probe nor receiver converts to grams. That conversion exists only in the plotting
scripts, and they apply it the same way to both pots.

So the Alocasia's upward trend is in the Rsoil its probe measures, or in the weight it is compared
against. It is not in the processing.

### Firmware sources of non-symmetric drive (2026-11-16, read from the verified sources)

Asked as a check of MSV4 board 1 (sensor 10). That was a misreading: the maintainer's report of
large polarization despite plate swapping was about **sensor 1**, the MSV2 swapping probe, which
is checked separately. The findings below still describe board 1's drive. Everything below is read from 19a0b4d and 8521275, the sources proven above, and from
`MSV4/hardware/reference/PIN_NET_REFERENCE.md`.

**How the drive works.** DRV is a unipolar 0/3.3 V, 50 % square wave through R15, with no blocking
capacitor. U3 makes one plate hot (on SENSE) and grounds the other, then swaps. The guard ring is
GND on both layers and is never switched. `runSpectrumFit()` sweeps A-hot, then B-hot: 8 frequencies,
102 phase steps per orientation. Each step is `FE_SETTLE_MS` 2 plus two 64x ADC reads, so an
orientation takes roughly 0.3 s. That figure is estimated from the code, not timed.

Asymmetries found:
1. **Plates against the guard are not cancelled by the swap.** While hot, a plate sits at a mean
   +1.65 V; while cold it is at 0 V. The swap cancels A against B. The guard, though, is at 0 V the
   whole time, so averaged over a measurement both plates sit about +0.83 V above it. Both boards
   run the same code here.
2. **Board 1 measures 10x as often.** 262166 is built with `-MoistureEveryNWakes 1`, so it sweeps
   every minute: 1440 measurements a day, against 144 on board 2 (production default, 10). Its daily
   drive time, and so its DC dose against the guard, is 10x board 2's. This is the only firmware
   difference between the two boards that bears on polarization.
3. **The order is fixed: A, then B, every time.** And if the B sweep fails after A succeeded
   (`if (!specSweep(s)) return false;`), A was driven with no B to balance it.
4. **Each orientation is a DC block of about 0.3 s.** The hot plate holds its +1.65 V mean for the
   whole orientation. A and B balance only across the full measurement, never within one cycle.
5. **The mask check** holds DRV at DC 3.3 V for 5 ms plus a read on A, then on B, once a day. That
   is small next to 1 to 3.

**Measured 2026-11-16 (DIS over BLE, board 1):** build 262166 `fast1min-ledafter-2026-10-11`. Mask
check 36 of this boot: A -0.9 mV, B -1.8 mV, both within the switch's own 2 mV. No DC path to
ground shows on either plate. One check cannot see a path above about 500 kohm.

**Inferred:** with the mask whole, item 1 cannot drive Faradaic current through a measurable path
to copper, so any polarization from it would build up as charge at the mask and soil interface.
Item 2 is the clean test: production cadence on board 1 gives it the same dose as board 2. Items 1
and 4 can only be removed in hardware: a series blocking capacitor, or a mid-rail cold plate and
guard. Item 3 can be fixed in firmware by alternating the starting orientation and by not counting
an unbalanced sweep. None of this has been acted on.

### Testing the polarization theory against the record (2026-11-16, measured)

**Prediction.** If the drive dose polarizes the soil around board 1, the moisture number should
climb against the scale continuously, about in proportion to sweeps (1440 a day on board 1, 144 on
board 2), and keep climbing between waterings.

**Method.** I froze each pot's line (option A: Alocasia 10-19 cycle, 14.75 units/g; Begonia
10-27 cycle, 29.61 units/g). At every weighing taken 48 h or more after a watering, I took the
moisture number minus that line, in units. Units are 10000 x log10 of Rsoil, so they compare
directly between pots.

| | Alocasia (board 1) | Begonia (board 2) |
|---|---|---|
| offset drift over the whole record | +59 +/- 6 units/day (Rsoil -1.35 %/day at fixed weight) | +8 +/- 27 units/day |

Over the whole record, that looks like the dose theory. Split the Alocasia by cycle and it does not
hold:

| Alocasia cycle (watering) | weighings, span | slope inside the cycle | mean offset |
|---|---|---|---|
| 10-10 (461 g, first after insertion) | 16, 6.2 d | +86 +/- 8 units/day | -279 |
| 10-19 (2 cups, ~463 g) | 13, 9.1 d | **+2 +/- 10 units/day** | -7 (the fit cycle) |
| 10-30 (192 g) | 5, 8.2 d | +45 +/- 29 units/day | **+506** |
| 11-10 (219.5 g) | 3, 3.2 d | -137 +/- 51 units/day | **+1339** |

- In the 10-19 cycle, about 13,000 one-minute sweeps over 9 days moved the offset by +2 +/- 10
  units/day. Continuous dose would have given +59. That is rejected by about 5.7 sigma.
- The rise arrives as **steps at the waterings**: +513 units across 10-30 (~35 g on this line) and
  +833 across 11-10 (~56 g). Inside a cycle the offset holds, or falls as the cycle goes on.
- The 10-10 cycle's +86 units/day is the first week after insertion, when the soil was still
  closing on the blade.

**Inferred, not tested:** the steps come after the two SMALL waterings (192 and 219.5 g, after the
maintainer cut back on 10-30 to avoid overwatering). They do not come after the 2-cup ones. In a pot
this size, a small watering re-wets the soil around the blade but not the lower soil, which keeps
drying. The blade then reads wetter than the pot's average, by more after every small watering.
Water moving downward through a cycle would explain the gap shrinking inside the 11-10 cycle. The
Begonia's pot is small enough that 279-337 g wets most of it.

**Check:** the 11-15 watering was 337 g. A full soak (about 2 cups, as on 10-19) should bring the
offset back toward the 10-19 line once it settles; another small watering should step it up again.

**December 15 follow-up on the November 15 cycle.** One matched weighing qualifies at least 48 h after
the pour and before removal: November 19 at 22:36 PST, 4642 g. On the fixed 14.75 units/g line it
reads **+1214 units (82 g equivalent)** after centring the intercept on the 13 qualifying October 19
cycle weighings. Using that identical intercept, the cycle means are 0, +513, +1346 and +1214 units
from October 19 onward. The last point is 132 units below the preceding cycle mean and 105 above its
last point. The offset persisted after the 337 g watering. One settled weighing cannot establish a
new step at the pour or a within-cycle slope. Calculation uses `pot_truth(10)`, the existing
weighing-to-readings `pair()`, and the median non-open stored number at each weighing.

## Update 2026-11-18: what the within-day wobble is made of (measured)

**Question (maintainer, 2026-11-18):** the within-day wobble of hourly medians (3.6 g Alocasia
against 0.4 g Begonia in `stored_vs_mass_s10_s11.png`) is the number that makes the Begonia look
so much better. What is it?

Script: `MSV4/research/moisture/msv4_within_day_wobble.py`, figure
`data/sensor_logs/latest/within_day_wobble_s10_s11.png`. Data to 11-15, the caches above, each pot
through its own 12.0 / 31.2 units/g line.

**Method correction.** The 3.6 / 0.44 g figures take hourly medians about a 24 h running median
whose window is one-sided near a watering, so the drying slope or the post-watering overshoot leaks
in. Counting only hours whose full +-12 h window is clean on both sides:

| | Alocasia | Begonia |
|---|---|---|
| wobble, clean windows | **3.00 g rms** (676 h) | **0.28 g rms** (342 h) |
| white floor, per-reading noise / sqrt(readings per hour) | 0.26 g | 0.40 g |
| part that repeats at the same hour every day | 1.24 g | 0.08 g |
| hourly steps up / down (water is never added inside a cycle) | 219 g / 1560 g | 20 g / 595 g |

The Begonia is at its averaging floor. The Alocasia is about 11x its floor.

**It is not a property of the probe. It switches on as the pot dries.** Daily wobble, Alocasia:
under 0.8 g on every day from 10-12 to 10-22 and from 11-11 to 11-15; 2.5-8.5 g on 10-23..10-28 and
11-04..11-09 (11-05: 0.24 g). By watering cycle: 10-10 cycle 0.47 g, 10-19 cycle 3.58 g, 10-30 cycle
3.91 g, 11-10 cycle 0.54 g. Inside the 10-19 and 10-30 cycles it starts on day 4 after the
watering and grows as the pot dries (8.5 g on 10-23, 8.2 g on 11-08). Correlation of daily wobble
with days since watering: Alocasia +0.42, Begonia +0.78; the Begonia's rises the same way, but
only from 0.0 to 0.5 g. The 10-10 cycle (the first after planting) stayed quiet through day 6.
Board 1's firmware did not change in this period (262166 from 10-11).

**What a noisy day looks like.** 10-23: the reading drops about 20 g from 13:00 to 17:00 while the
tip warms from 23 to 28.5 C, then rises back above the day's median by 23:00. 11-08 has the same
shape. On 10-17 the tip made the same 22-28.5 C swing and the reading did not move.

**The scale does not see it.** Consecutive weighings 4-16 h apart, the probe's grams over the
same interval:

| | Alocasia | Begonia |
|---|---|---|
| daytime intervals, scale / probe | -2.78 / -2.75 g/h (14) | -1.57 / -1.24 g/h (2) |
| overnight intervals, scale / probe | -1.04 / -1.46 g/h (16) | -1.64 / -1.72 g/h (2) |
| probe minus scale, per interval | **11.4 g rms** (30 pairs) | 3.8 g rms (4 pairs) |

The Alocasia's real drying is concentrated in the day on the scale too (about 2.8 against 1.0 g/h),
so part of the probe's midday drop is real. The afternoon drop and evening recovery, though, cancel
over a full day: 10-24 10:40 to 00:19, scale -42 g, probe -41 g.

**What it is not**, in the noisy period 10-23..11-09 (Alocasia, 374 h, 4.02 g rms there):
- the tip temperature: a straight line leaves 3.42 g (r -0.52, -14 units/C, i.e. the 2 %/C
  correction would need to be about 1.7 %/C); lagged by -3..+6 h it leaves 3.32-4.01 g; adding the
  warming rate leaves 3.30 g;
- the die temperature (the electronics above the soil): r -0.55; die plus tip leaves 3.31 g;
- the battery: r -0.34; the battery was falling through the 10-23..10-30 noise and rising through
  the 11-04..11-09 noise.
In the quiet periods every one of these is r below 0.2 and the wobble is 0.4-0.5 g. On the
Begonia, over the same 10-23..11-09 window, wobble 0.20 g, r -0.10 against tip and -0.09 against die.

**Inferred, not tested:** a daytime, reversible swing in the soil water right around the
Alocasia's blade that the pot's total weight does not show. One candidate is root uptake near the
blade in the afternoon with water moving back in overnight. That would get worse as the soil
dries, because drier soil passes water much more slowly. The other is that drier soil changes the
reading's real temperature coefficient while the correction stays fixed at 2 %/C. That alone fits
only about 20 % of it here. Either way the wobble is in the soil around the blade, not in the
readout, which matches the 11-04 finding that the two boards' per-reading noise is the same.
