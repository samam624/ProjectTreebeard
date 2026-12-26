# Display, Touch, and Brightness Implementation

Last updated: 2026-08-12

This is the durable hardware and firmware reference for the Treebeard display center. It supersedes
older assumptions that the backlight is permanently wired on or that the touch controller is
unknown.

A real display-corruption issue (stray pixels, torn animation frames, one card's sprite briefly
showing another's) traced to the shared-SPI behavior described below was found and fixed on
2026-08-12 - see `docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md` (status: RESOLVED) for the
full investigation. The "Shared SPI topology" and "Touch calibration and controls" sections below
reflect the fixed, current state, not the original implementation.

## Confirmed module

- Product: Hosyond 4.0-inch TFT Touch Screen LCD module, ASIN `B0CKRJ81B5`
- Physical resolution: 480 x 320 pixels
- LCD controller: ST7796S
- LCD color/interface: 65K RGB over 4-wire SPI
- Touch type: 4-wire resistive
- Touch controller: XPT2046, 12-bit ADC
- Runtime graphics library: Arduino_GFX `Arduino_ST7796`
- Runtime touch library: Paul Stoffregen `XPT2046_Touchscreen` 1.4.0

## Confirmed ESP32-S3 and J1 pin map

| J1 | PCB net | ESP32-S3 GPIO | Function |
|---:|---|---:|---|
| 1 | `T_IRQ` | 7 | XPT2046 interrupt, active low |
| 2 | `T_MISO` | 8 | XPT2046 data out / ESP32 MISO |
| 3 | `TFT_MOSI` | 13 | Shared SPI MOSI; XPT2046 `T_DIN` |
| 4 | `T_CS` | 9 | XPT2046 chip select, active low; 10K pull-up R13 |
| 5 | `TFT_SCK` | 12 | Shared SPI clock; XPT2046 `T_CLK` |
| 6 | `TFT_MISO` | 10 | Optional ST7796S readback; not used by runtime |
| 7 | `BKLED` | 11 via Q2/Q1 | Non-inverted backlight PWM |
| 8 | `TFT_SCK` | 12 | ST7796S SPI clock |
| 9 | `TFT_MOSI` | 13 | ST7796S data in |
| 10 | `TFT_DC` | 14 | ST7796S data/command |
| 11 | `TFT_RST` | 15 | ST7796S reset, active low |
| 12 | `TFT_CS` | 16 | ST7796S chip select, active low; 10K pull-up R14 |
| 13 | `GND` | GND | Module ground |
| 14 | `VBUS` | 5V | Module/backlight supply; C3 10uF + C4 100nF decoupling |

Other confirmed board outputs are buzzer GPIO38 and LEDs GPIO40/GPIO41/GPIO42. Native USB uses
GPIO19 (`D-`) and GPIO20 (`D+`).

## Shared SPI topology

The ST7796S and XPT2046 are separate SPI devices. They share GPIO12 clock and GPIO13 MOSI, but
have separate chip-select and MISO nets. Firmware uses one `SPIClass(FSPI)` and transaction-aware
drivers for both devices. Both CS pins are driven high before bus initialization in addition to
their PCB pull-ups.

The runtime writes but does not read the ST7796S. Therefore the shared hardware SPI peripheral's
MISO input is routed to the touch controller on GPIO8. The separate GPIO10 `TFT_MISO` wire remains
unused unless display-register readback is added later.

`XPT2046_Touchscreen` runs in polling mode with no IRQ pin passed to its `begin()` call
(deliberate - the library's own interrupt-based gating was found unreliable on this board). That
means every `touchScreen.touched()` call used to perform a real SPI transaction unconditionally,
even with no finger on the glass, which is genuinely new bus traffic that didn't exist before
touch was added. Those idle transactions could leak bytes into whatever ST7796S address window
the display's own renderer had last left open, producing visible display corruption. Fixed by
gating `handleTouchInput()` on a passive `digitalRead(TOUCH_IRQ) == HIGH` check (T_IRQ is
active-low) before touching the SPI bus at all while idle - polling still runs normally once a
touch is in progress, so release detection is unaffected. `DISPLAY_SPI_HZ` is also set to 10MHz
rather than Arduino_GFX's ESP32 default of 40MHz, as a signal-integrity margin trade; this alone
did not resolve the corruption but was kept since it isn't shown to cost anything either. See
`docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md` for the full investigation, including the
separate command-volume fix to the sprite renderer itself.

## Backlight behavior

`ESP_BKLED` GPIO11 drives Q2 (2N7002), which pulls down the Q1 DMP3098L-7 P-FET gate. The behavior
is non-inverted: zero duty is off and full duty is full brightness. This was bench-confirmed with
`arduino/Treebeard_ESP32_Backlight_Test`.

Runtime settings:

- LEDC frequency: 1 kHz
- Resolution: 10-bit, duty 0-1023
- User setting: 1-100 percent plus a separate `screenOn` boolean
- Default: 75 percent, screen on
- Mapping: squared perceptual curve from percent to electrical PWM duty
- Persistence: LittleFS `/display.json`

Separating `screenOn` from brightness preserves the last useful nonzero setting. The first touch
while off wakes the display and is consumed so it cannot activate a hidden control.

## Touch calibration and controls

XPT2046 raw readings vary between individual resistive panels. Firmware does not rely on generic
`300..3800` endpoint guesses for normal operation. It collects four corner presses, builds a
three-point affine transform, validates the fourth corner, and stores raw calibration points in
LittleFS `/touch-calibration.json`.

- On first boot without calibration, the receiver waits up to 10 seconds for the first target.
- Hold the screen during boot for about one second to force recalibration.
- The transform supports swapped, inverted, and mildly skewed panel axes.
- Calibration is collected in display rotation 1 and transformed for later rotations.

The dashboard opens its brightness modal on a double tap anywhere on the screen. The old 40x30
sun button and its narrow 48x40 hit target were removed after physical testing showed that the
corner target commonly required repeated attempts. XPT2046 is a single-point resistive controller,
so it cannot implement a real two-finger gesture. Double-tap detection uses completed releases, a
120ms minimum gap to reject contact bounce, and a forgiving 650ms maximum gap. A wake-only first
touch is explicitly excluded from the gesture.

A single tap on a plant card expands it in place into a diagnostics view
(`drawPlantCardDetail()`/`drawPlantCardDetailDataOnly()` in the `.ino`) - signal as phone-style
bars beside the dBm value (4 bars at -65 dBm or better, 3 to -75, 2 to -90, 1 below; since
2026-12-11), age, wake/received/missed counters, packet loss, and (when the probe sends it)
raw oscillator frequency/charging state, laid out to scale with the tapped card's actual size.
Tapping again - the expanded card or anywhere else on the dashboard - collapses it back. Only
one card can be expanded at a time. Because double-tap is a two-release gesture, a tap-up can't
be known to be a genuine single tap until `TOUCH_DOUBLE_TAP_WINDOW_MS` passes with no second tap;
`resolvePendingDashboardTap()`, called every `loop()` iteration rather than only when the touch
controller is polled, resolves this on a plain elapsed-time check so it still fires even if the
panel goes idle with no finger on it for the whole window. Confirmed working on the physical
receiver 2026-08-12.

The hold window (2026-12-11, `brightness-steps-v1`) has a title, a Flip screen button at the top
right, two large `-` / `+` buttons with the percentage and a 10-segment level bar between them,
and three equal buttons along the bottom: Screen off/on, Sound off/on and Close. Brightness steps
through 5, 10, 20 ... 100 %. A value the phone app set between steps moves to the neighbouring
step. The drag slider was removed at the maintainer's request because it was hard to drag on
this resistive panel. Its separate read-then-paint drag path, which needed its own SPI
turnaround guard (`sliderPaintPending`), went with it, so every control is now a plain tap. A
step repaints only the value and the level bar (`drawBrightnessLevelRow()`). The percentage
used to be drawn in the top-right corner over the Flip button; one `brightnessOverlayLayout()`
now feeds both the paint and the touch hit-tests. The moisture Range row was removed from the
expanded card the same day (the maintainer called it a relic).

Open (2026-12-11): the maintainer sees moving vertical lines at low brightness. They are still
there with the - / + buttons, so they are not caused by dragging. The suspect is the backlight
PWM: 1 kHz from GPIO11 through R12 (22 ohm) and Q2 (2N7002H6327XTSA2), which pulls down the gate
of Q1 (DMP3098L-7 high-side P-FET). Q1's gate pull-up R8 is 100 kohm (CRGCQ0805F100K), read from
the receiver's Altium schematic, which is kept outside this repo. Q1 therefore turns on fast but
off slowly, so a much higher PWM frequency would squeeze the dimming range. The temporary
`GET /backlight-test?hz=N` (build `review-fixes-v1`, not saved, a reboot reverts it) retimes the
backlight so frequencies can be compared by eye. If only a high frequency clears the lines, the
durable fix is hardware: a much smaller R8.

Measured 2026-12-11 (`GET /backlight-probe?pct=N` reads GPIO11's own pad):

| Setting | Pin signal |
|---|---|
| 100% | Constant high, no edges |
| 5% | 2.95 µs high per 1000.0 µs |
| 10% | 9.8 µs |
| 20% | 40 µs |
| 50% | 250 µs |

The gate drive is exactly the unchanged curve. That explains both symptoms:

- **Why 100% is clean.** The light is steady at 100%. Every lower setting flashes it 1000 times a
  second, and that strobe beats against the panel's row scan. The result is stripes that travel
  left to right, along the scan in landscape.
- **Why the low steps barely differ.** Q1 turns off only through R8 = 100 kohm, so each flash ends
  in a slow tail. That tail is estimated at about 100 µs or more, an inference not a measurement.
  It dominates the 3-40 µs pulses of the 5-20% steps.

No PWM frequency fixes this with R8 at 100k. A higher frequency makes the tail fill the period and
dimming stops working, and a lower one makes the stripes coarser. The fix:

1. R8 100 kohm to 1 kohm (0805; 25 mW and 5 mA through Q2 while on).
2. `BACKLIGHT_PWM_FREQUENCY_HZ` to 25 kHz, above the panel line rate (about 480 rows x 60 Hz). This
   still fits 10 bits on the 40 MHz LEDC clock.
3. Re-check the bottom steps by eye.

A/B on 2026-12-11: the stripes also appear on `default-air-v1` (commit 7a0c71a), the firmware from
before any 12-11 change. They are not a regression from that day's work.

Later on 2026-12-11, superseding the 600 Hz "mitigation": the stripes stay for as long as the
saved brightness is below 100%, everywhere on screen.
- They appear at every frequency and every level from 90 to 5%.
- They appear with Bluetooth scanning paused, with Wi-Fi modem sleep off, and on the firmware from
  before 12-11.
- The early "clean at 300/600 Hz" result came from the first ~36 s after a boot and did not
  repeat, so the PWM went back to 1000 Hz (`backlight-1khz-v2`).

What remains is physical. The backlight current comes straight from VBUS through Q1, and below 100%
Q1 spends part of every cycle half-on. In that state Q1 turns ripple on VBUS into a much larger
ripple in LED current. Its gate follows VBUS only through R8 x Ciss, so fast ripple lands on Vgs.
That points at the power source (charger, PC port, cable) or a board change since August. A smaller
R8 shortens the half-on time.

### Stripes: another cable and outlet, 2026-12-25

The main receiver still shows the stripes when dimmed on a different cable and a different outlet, both changed together. Whether the USB
power adapter was changed too was not stated. That leaves the receiver itself: the board, the display module, or the J1 socket between them.

Inferred, not measured:

- The backlight lights the whole screen at once, so uneven light alone would make the whole screen flicker. Stripes need something that
  differs from row to row, and that is the panel's own refresh.
- **Display module:** the panel's picture voltage can drift with long use. Each row then fades a little between refreshes, and pulsed light
  shows it as moving stripes. Steady light at 100 % averages it out.
- **Board:** the module takes its 5 V from the same J1 pin 14 that feeds the backlight. If C3 or a contact there has gone bad, every
  backlight pulse disturbs the picture voltage of the rows being written.
- Q1, Q2 and R8 have little reason to wear at this current.

The other receiver's clean result at 10 % was on its WiFi setup page, not on the plant cards, so the two were never compared on the same
picture.

**The speed changes with brightness.** The maintainer also saw the lines, which move left to right, change speed as the screen is dimmed.
Inferred from that:

- The firmware keeps the backlight at 1000 pulses a second at every level (1000.0 us period measured on 2026-12-11), so the backlight's
  clock is not what changes.
- If the lines are the beat between those pulses and the panel's refresh, the panel's own clock must be shifting. A shift of 0.1 % is
  enough to change the speed by one line spacing per second, so a healthy unit might show it too.
- The clock can shift because the module's supply moves with the backlight load (J1 pin 14, C3, or the module's own regulator), or
  because the backlight warms the panel. A supply change acts at once; warming takes a minute or more.
- A drifted picture voltage alone does not explain it. This makes the 5 V feed a stronger suspect than it was above, on the board or on
  the module.

Not recorded on 2026-12-11: whether the number of lines changes with the backlight frequency. `/backlight-test?cycle=1` shows it. Few wide
lines at 300 Hz and many fine ones at 3000 Hz mean the beat is real. The same lines at every frequency mean they come from something else.

What separates the board from the module: the module plugs into J1. If the stripes follow the module to another board, it is the module. If another module
shows them on this board, it is the board.

**Closed 2026-12-25, not fixed.** The speed changes at once when the brightness does, which fits the 5 V feed better than warming. The
maintainer does not expect to use dimming, notes that the same setup ran clean for months, and takes it as a hardware fault on this unit.
Which part is at fault was not found. The brightness window and the `/backlight-probe` and `/backlight-test` pages stay.

### Touch timing and bus guard, 2026-12-12 (`touch-press-v2`, main receiver)

The double-tap text above is history: since 2026-08-30 a 550 ms hold opens the window and a tap acts
on release. An outside review on 2026-12-12 ran `handleTouchInput()` on the host and found the faults
below. Each was confirmed in the source before it was changed.

| Fault | Change |
|---|---|
| A 50 ms tap could be dropped. The coordinate read needed two LOW polls 32 ms apart. | T_IRQ (a GPIO read, no SPI) is polled every 8 ms. The one read is taken once the contact is 16 ms old and the bus has been quiet 32 ms. |
| `-` / `+` waited for the 160 ms release debounce, then for a flash write (29-240 ms), before the percentage changed. | The step is applied at the confirmed press and painted 32 ms after the read. The release only re-arms the button. The setting is saved once, 1.5 s after the last step, with no finger down and the display quiet. |
| After the fourth pressure-0 read, or a lift between retries, TFT writes were allowed in the same loop pass as the read. | Display writes stay deferred for 32 ms after every read, successful or not. |
| Closing the window over an expanded card repainted only its diagnostic band (only the signal dot on a compact card). | `restoreCardsFromCache()` uses the full painter, `drawPlantCardDetail()`. |

`node DisplayCenter/tests/verify_touch_input.mjs` (needs g++) compiles the real function against a
simulated pin, clock and controller, at 64 press phases. Worst cases: a step acts 23 ms after contact
and is repainted at 55 ms. The test also puts the old behaviours back and fails unless it catches
each one.

`touch-press-v3`, the same evening, extends this after the maintainer called the `-` / `+` presses "a
million times better":

- **Every brightness-window button** (Screen, Sound, Flip, Close, and a tap outside the window) acts
  at the press, painted within 55 ms of contact. The rest of that contact does nothing.
- **Plant cards** act 24 ms after the lift (45 ms worst case), not 160. They can't act on the press
  because a hold opens the window. The 160 ms release debounce now only re-arms the panel, so bounce
  still taps once. If contact returns after a tap, the hold timer restarts from there.
- **Sound and Flip** repaint before they save to flash. Screen on/off uses the postponed save.
- **The postponed save is bounded.** In v2 it waited for a quiet display with no limit, and card
  animation could hold it off. It now goes ahead 15 s after it was due.

`touch-press-v4`, the same evening, moves plant cards to the press as well (the maintainer's choice,
replacing the v3 card bullet above):

- **A card opens or closes while the finger is still down**, 32 ms after the read: 71 ms worst case
  with the plant art animating. The setup screen's Flip button acts on the press too.
- **A hold takes over.** At 550 ms `restoreCardStateAtPress()` puts the cards back as they were at
  contact, then the brightness window opens. So a hold on a card shows it change for about half a
  second first. The cards are put back before the window paints because their edges show around it.
- **Hold timing.** A break in contact of 24 ms or more (`TOUCH_HOLD_BREAK_MS`) restarts the hold
  timer, so bounce after a slow tap can't open the window. A shorter flicker is ignored.

These are host timings of the logic. A long render still blocks the loop, so a tap that falls wholly
inside one is still missed. Whether the failed-read path caused the red dots is **not established**:
that needs the panel, or a capture of TFT_CS, touch CS, SCK and MOSI during a light press.

## December 12 dimming test on the parents' receiver

Build two (`MSV2D89A27858428`, `unsmoothed-v1`) stayed on its Wi-Fi setup page throughout.
The maintainer saw a clean image at 100% and a visibly dimmer, clean image at 10%.
After a one-minute hold, `GET /display` still reported 10%. Its original 75% setting was
restored and verified, and the maintainer confirmed the display looked fine. The speaker
was muted and `GET /sound` confirmed it. The receiver stayed on the same firmware throughout.

This establishes that dimming worked on build two under those conditions. The two receivers
have yet to be compared with the same supply, cable, and static image. The main receiver's
GPIO11 measurement establishes the PWM sent by the ESP32. The turn-off time at the module
and the LED current during visible striping remain unmeasured.

### Measurement age on MSV4 cards, 2026-12-12 (`touch-press-v2`)

An MSV4 production probe sends a packet every minute but measures moisture only every 10th wake, and
repeats that result in between. The receiver timed the packet, so a 9-minute-old number looked new.
That evening the maintainer moved probes 1, 2 and 3 through water one at a time. Probe 2 was out of
the water by about 20:02, but the display showed it in water until its next measurement at 20:08:54,
alongside probe 3. Packets were in order throughout (wake counters only increase).

The expanded card, the receiver's web Diagnostics tab and `/data` (`measurementAgeMs`) now show a
separate **Measured** age, taken from the probe's own fresh flag. "Age" is still the age of the packet.
A ">" ("over" on the web) means only repeats have been heard since the receiver booted. If the
measuring packet was missed, a changed resistance or Cm/Cd dates the measurement to the last packet
heard before it. Staleness and the cloud still use the packet time. The normal card is unchanged.

Flashed to the main receiver (COM16, MAC 28:84:85:46:70:d8) at 20:21 on 2026-12-12. Checked on
`/data` against a direct radio capture: sensor 12's measurement at wake 4211 was dated correctly.
Build two is not on this build.

## Local and remote settings protocol

Display settings intentionally do not live inside `ui.json`. Plant layout/config and display
brightness have different writers and update frequencies; separating them prevents a brightness
write from replacing cards, theme, or sensor calibration.

Local receiver API:

- `GET /display`
- `POST /display` with `{"brightnessPercent":75,"screenOn":true}` during the normal post-boot
  local-admin window

Cloud components:

- Table: `public.msv2_receiver_display_settings`
- Migration: `019_msv2_receiver_display_settings.sql`
- Receiver endpoint: `receiver-snapshot?display=1`
- Household endpoint: `plant-dashboard/api/share-display`
- Receiver polling: every 30 seconds
- Snapshot confirmation: reports desired/effective brightness, on/off, applied settings version,
  touch readiness, and calibration status

All accepted writes receive an atomic server-assigned monotonically increasing version. A physical
touch applies locally and survives loss of WiFi; when connectivity returns it is submitted as a
new server version. Phone writes use the household share token and can affect only receivers linked
to that household. The PWA compares desired server version to the receiver snapshot's applied
version and displays `queued` until confirmed.

## Rendering discipline

Every piece of dashboard UI - the plant grid, the brightness modal, the tap-to-expand card
detail view - follows a full-draw/data-only function split: a full paint happens once per
genuine "this appeared or the layout changed" event, and the routine/periodic refresh path
only repaints the pixels whose content actually changed (`drawPlantCard`/`drawPlantCardDataOnly`,
`drawBrightnessOverlay`/`drawBrightnessSliderRow`, `drawPlantCardDetail`/
`drawPlantCardDetailDataOnly`). This is a correctness rule on this hardware, not just an
efficiency preference - see "Shared SPI topology" above for the real corruption incident that
excess redraw traffic contributed to. See `.claude/skills/display-surgical-redraw/SKILL.md` for
the full rule and worked examples before adding or modifying any display feature.

## Local verification and deployment boundary

Compile the receiver without flashing:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/arduino_display.ps1 -Action compile
```

Do not deploy the Supabase migration/functions or the Netlify PWA until local verification is
complete and the user explicitly approves deployment. Physical verification still requires the
real receiver: PWM levels, four calibration targets, coordinate orientation, touch wake behavior,
slider drag, and shared-SPI stability during display animation.

BLE/cloud task interaction, receiver identity, and the packet-triggered upload fix are documented
separately in `BLE_CLOUD_CONTENTION_FIX_2026-08-11.md`.
