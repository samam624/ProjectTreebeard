# MSV4 water blink, 2026-12-12

While the display's card says WATER NOW, the probe blinks its own LED three times every 15 seconds,
except from 10 pm to 8 am. Needs more than 3800 mV on that wake.

**Status: built, signed, host-tested. NOT flashed anywhere, so nothing below has run on hardware
except where it says so.**

## How it works

1. The probe wakes, measures and advertises for 5 s, exactly as application 262192 does.
2. The receiver hears it and broadcasts its answers for every MSV4 sensor for 8 s.
3. The probe listens for up to 1.5 s and stops at the first answer for its own sensor ID.
4. WATER NOW (overdue included): three 50 ms blinks every 15 s through the sleep that follows, 37
   groups a wake, the last at least 30 s before the next wake. Since 262208 these are the only blinks
   in normal running; before it, a wake without WATER NOW flashed twice after its reading.
5. From 10 pm to 8 am US Pacific the answer carries a quiet flag and the LED stays dark. The probe has
   no clock; it learns of either edge at its next wake. If nobody has ever told the receiver
   the time, the LED may blink.

The answer is the one on the card: the cloud's, or the receiver's own rule when there is no cloud,
so it also works in local-only mode. The receiver stays off the air while it has no answer (card at
`--`, LEARNING or UNCERTAIN).

**Why not on the probe:** the slope rule needs weeks of hourly medians. A restart or update would
lose them, the LED could disagree with the display, and every change to the rule would mean updating
sealed probes.

| Case | What the probe does |
|---|---|
| One answer missed | Keeps blinking; a WATER NOW is believed for 6 wakes (about an hour) |
| Receiver gone | Blinking ends within the hour; after 3 silent listens it listens every 6th wake |
| Battery at or below 3800 mV | Neither listens nor blinks |
| First wake after a boot | Neither, so an updater always gets one full window first |
| Probe resets while listening | No listening for 144 wakes (a day); otherwise the plain production probe |

The beacon is not authenticated: anyone in radio range could make the LED blink. It can do nothing
else.

## Decisions worth knowing before changing this

- Bluefruit's `parseReportByType()` (used by its `filterMSD()`) subtracts an unchecked length, so a
  malformed advertisement from any nearby device can walk it past its buffer. The probe uses its own
  bounds-checked parser and installs no library filter.
- `Bluefruit.begin(1, 1)` is needed for the scanner. The MSV3 bring-up image runs the same call with
  the same linker script on hardware.
- The fault mark is `GPREGRET2`. Bootloader 1.0.3 and the Arduino core do not use it.
- Added charge, modelled and not measured: listening 0.033 mAh/day on today's modelled 0.50 (0.060 with
  no receiver, 0.13 if answers take 0.4 s with the CPU awake), and the pattern about 0.13 more while
  WATER NOW stands. From `MSV4/research/power/msv4_duty_cycle_power.py`. `msv4_water_blink_power.py` replays the
  first version, with blinks only on the wake itself, over the stored history.
- The maintainer approved the 10-minute cadence with a check-in on every wake on 2026-12-12, after
  comparing wakes every 1 to 60 minutes (`MSV4/research/power/msv4_duty_cycle_power.py`).

## Checks done

- `test_msv4_water_blink.py`: the two shipped headers against each other, 2 million random packets
  against a guard page, and the wake-by-wake rules above.
- Built without `-WaterBlink`, the source gives the flashed 262193 image except for two bytes, a
  register swap in one equality test.
- Existing probe tests and the receiver's regression gate pass.

## Images

`-WaterBlink` added to the production options (`-MoistureEveryNWakes 10 -FreshOnly -ReportBootOpenCp
-RsOhms 5600`), in `MSV4/.arduino-build/msv4-out/`, tagged `prod10-v2-b<N>-2026-12-12`. They also carry the
learned ADC zero (the battery's 16 mV jumps; `MSV4_PRODUCTION_FIRMWARE_2026-10-06.md`, "Learned ADC
zero"). Do not flash 262194 to 262197: they expect beacon layout 1, which the receiver no longer sends.

| Board | Sensor | Version | Cp |
|---|---|---|---|
| 5 (unsealed, goes first) | 14 | 262198, then 262199 | 0, as now |
| 1, 2, 3 (sealed) | 10, 11, 12 | 262198 | 899, 892, 886 |
| 4 (unassembled) | 13 | 262198 | 891 |

Receiver build tag: `quiet-hours-v2`.

## Receiver silence, 8 pm to 10 am

The receiver makes no sound from 8 pm to 10 am US Pacific (`QuietHours.h`): alerts, the boot chime and the
phone page's Play buttons alike. All sounds start in one function, which holds the check.

- It knows the time from the cloud's replies. With no cloud, a phone sets it, once a minute
  while the receiver's page is open.
- **The time survives a restart, with or without a cloud** (2026-12-13). The receiver already works out how
  long it was off from the first MSV4 probe it hears, by that probe's wake count (`SlopeLocal.h`); it now
  keeps the difference between that clock and real time in `/utc-clock.bin`. So a local-only receiver needs
  a phone to open its page once its first probe has shown up, not after every power cut. Until that first probe reports, up to
  10 minutes, it is silent and tells the probes to keep their LEDs dark.
- The receiver's own restarts (WiFi choice saved, update, crash) need no probe: the time is carried through
  in memory that survives them. A power cut does not count as one.
- If no MSV4 probe it knows reports within 30 minutes of a restart, the time is forgotten rather than
  guessed, and it stays silent until the cloud or a phone gives it.
- Not covered: a probe that itself restarted while the receiver was off, and has since passed its old wake
  count, makes the time off look too short. The next phone or cloud reply corrects it.
- **While it does not know the time it is silent**, so a power cut at 3 am cannot end in a chime. The boot
  chime now waits for the time, and is dropped if none comes within 3 minutes. With no cloud that is the usual outcome, because the first
  probe is often later than that.
- A plant that goes thirsty overnight is announced at 10 am.
- US Pacific is built in, daylight saving included. A receiver in another time zone needs a change.
- `GET /sound` shows `clockKnown`, `clockSource` (cloud, phone, restart, kept, none), `localMinute` and `mutedNow`.
- Checked by `DisplayCenter/scripts/verify_quiet_hours.mjs`: 817,337 times from 2026 to 2044 match
  America/Los_Angeles. `verify_slope_local.mjs` covers the restarts: six in a row, 10 minutes to 3 days off,
  with nobody telling the time again, each back within a minute on a simulated probe with a steady wake rate.
  A real probe's rate moves with temperature, so expect some minutes after a long time off.

## Trial, before any sealed probe

1. Flash the main receiver. `GET /water-beacon` shows what it last told the probes.
2. Update board 5 to 262198 (`msv4_ble_ota.py ... --board 5`). Let it wake a few times.
3. `msv4_adv_scan.py --read-build C8:48:67:8B:9F:A3` prints `water blink: hold H, heard N, silent M`.
   Once the receiver has an answer for sensor 14, N should climb and M stay near zero.
4. `POST /water-beacon` with `{"sensorId":14,"minutes":40}` says WATER NOW for that sensor on the
   beacon only, quiet hours or not. Watch for three blinks every 15 s, then none after it ends.
5. Check the moisture numbers and battery against the hours before. The same `--read-build` prints
   `ADC zero learned:`, the level and how many of 12 calibrations were on it. The battery may step
   once at the flash; after that no wake should sit 10 mV or more from its neighbours.
6. Update board 5 again, to 262199: that proves this image can be replaced over the air.

Without a flashed receiver, `msv4_water_beacon.py --publish 14` on the PC stands in for it.

Not covered by the trial: the day without listening after a fault, which is host-tested only. Board 5
also hardly shows the battery fault (2 low wakes in 1,066), so it proves the learned zero does no harm;
that it ends the jumps will first show on board 3.
