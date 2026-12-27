# Project Treebeard

[![Portfolio and software checks](https://github.com/samam624/ProjectTreebeard/actions/workflows/portfolio-checks.yml/badge.svg)](https://github.com/samam624/ProjectTreebeard/actions/workflows/portfolio-checks.yml)

**Solar-powered soil-moisture probes, a receiver and a cloud dashboard, built to answer one
question: *does this plant need water?***

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/MSV4_loop.webp" width="100%" alt="Animation: an MSV4 probe turning slowly while its case opens, showing the circuit board, batteries and solar panel, then closes again">
  <br>
  <em>MSV4, the final probe. A render made with AI-written scripts from its design files;
  photos of the real ones are below.</em>
</p>

Project Treebeard watches how the soil in a houseplant's pot dries out and gets watered again. A
probe in the soil wakes every ten minutes, takes a measurement, broadcasts it over Bluetooth LE and
goes back to sleep, running on a small battery charged by a solar panel. A receiver on a shelf hears
every probe, works out how much water each pot has left, and says when to water: on its screen,
with a chime, and by blinking the LED on the probe itself. The history goes to a phone dashboard.

Four probe generations, MSV1 to MSV4 ("moisture sensor version"), were built between April and
December 2026. **MSV4 is the final one.** The main development is finished; the probes stay in use
and small tests continue.

**Sam's role:** hardware architecture, Altium schematic and PCB design, hand assembly and rework,
test planning, bench and field measurement, firmware requirements, and hardware validation.
Software implementation was AI-assisted and verified against physical hardware and recorded data;
the exact contribution boundary is documented in [`CONTRIBUTIONS.md`](CONTRIBUTIONS.md). The
repository keeps the failures alongside the things that worked.

<p align="center">
  <img src="MSV4/docs/images/MSV4_depth_test_pot_2026-12-13.jpg" height="260" alt="Three finished, sealed MSV4 probes with their solar panels in one pot">
  &nbsp;
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_four_assembled_boards.jpg" height="260" alt="Four assembled MSV4 probe boards">
  &nbsp;
  <img src="MSV3/docs/images/alocasia_five_probe_test.jpg" height="260" alt="Five probes sharing one Alocasia pot for a side-by-side test">
  &nbsp;
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_receiver.jpg" height="260" alt="DisplayCenter receiver showing plant cards">
</p>

<p align="center"><em>Three finished MSV4 probes in one pot, four assembled MSV4 boards, five
probes of different generations sharing one pot, and the DisplayCenter receiver.</em></p>

<p align="center">
  <a href="https://msv2-plants.netlify.app/?demo=1">Interactive dashboard demo</a> ·
  <a href="docs/portfolio/START_HERE.md">60-second engineering tour</a> ·
  <a href="MSV4/hardware/MSV4_Probe_PCB/README.md">Latest PCB and bring-up evidence</a>
</p>

## Contents

- [How it works](#how-it-works)
- [Start here for engineering roles](#start-here-for-engineering-roles)
- [The hardware](#the-hardware)
- [Four generations](#four-generations)
- [Deciding when to water](#deciding-when-to-water)
- [Engineering highlights](#engineering-highlights)
- [Status](#status)
- [Repository guide](#repository-guide)
- [Building and flashing](#building-and-flashing)
- [About](#about)

## Start here for engineering roles

The short [`engineering evidence map`](docs/portfolio/START_HERE.md) links each hardware claim to
photos, schematics, bring-up notes and measured results. The fastest paths are:

- **PCB design and bring-up:** four board generations, the ESP32-S3 receiver and fine-pitch fault
  isolation on MSV4.
- **Validation and reliability:** two probes checked against a kitchen scale for weeks, four-board
  mux screening, supply-current measurement, and a clear line between measured, inferred and modeled.
- **Analog and power:** the lock-in front end, electrode experiments and the 6 V panel / 4.49 V
  battery overvoltage root cause.
- **System integration:** BLE probes, receiver, cloud history and the clearly labeled
  [synthetic-data dashboard demo](https://msv2-plants.netlify.app/?demo=1).

## How it works

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/renders/system.webp" width="100%" alt="Render: an MSV4 probe in a potted plant, next to the DisplayCenter receiver showing six plant cards">
  <br>
  <em>A probe and the receiver. The pot, plant and soil are only there for scale, and the
  readings are made up.</em>
</p>

- **The probe.** A narrow circuit board pushed into the soil. Sleeping almost all the time is what
  lets it run from a small rechargeable battery and a solar panel about 3 cm across.
- **The receiver (DisplayCenter).** A wall-powered box with a screen. It listens all the time,
  shows every plant, decides when to water, and uploads the history when Wi-Fi is available. The
  cards and the watering decision keep working when the internet is down.
- **The dashboard.** A web page for a phone with each plant's status and history.

```mermaid
flowchart LR
    P[Battery and solar<br>soil probes] -->|Readings over<br>Bluetooth LE| D[DisplayCenter<br>ESP32-S3]
    D -->|Water now:<br>blink the LED| P
    D --> T[Tabletop display]
    F[Phone on local Wi-Fi] <-->|Setup and status| D
    D -->|HTTPS| S[Supabase<br>history and calibration]
    S --> W[Hosted phone dashboard]
    L[Laptop] -.->|Signed firmware<br>over Bluetooth| P
```

Plant names, artwork, probe assignments and Wi-Fi are set up from a phone, and the receiver can run
with no internet at all. MSV3 and MSV4 probes take signed firmware over Bluetooth without leaving
their pots.

**Why it is harder than it sounds.** Two electrodes in soil give a number easily. A number that
means "wet" or "dry" is another matter: the reading also moves with temperature, sunlight on the
pot, fertilizer salts, and how tightly the soil grips the probe. Most of this project has been
about separating those effects from the water.

## The hardware

Every board was designed in Altium. Each board page has the schematic, layout, 3D views and the
Gerbers the board was built from. The dark pictures are renders of the design files.

### MSV4 probe (final)

A two-layer probe that measures the soil's impedance with a lock-in front end built from two analog
switches, at eight frequencies from 250 kHz to 2.67 MHz. The blade carries two matching electrodes
inside a guard ring on both faces, and a temperature sensor at the tip.

**Main parts:** nRF52840 (E73 module) · 2 × FSUSB42 analog switch · BQ25504 solar harvester ·
TPS7A0233 LDO · 0402 NTC at the tip<br>
[Board page](MSV4/hardware/MSV4_Probe_PCB/) ·
[Schematic](MSV4/hardware/MSV4_Probe_PCB/images/MSV4_schematic_overview.png) ·
[Gerbers](MSV4/hardware/MSV4_Probe_PCB/MSV4_Probe_PCB_fabrication_2026-09-18.zip) ·
[Product film](MSV4/hardware/MSV4_Product_Film/)

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/renders/states.webp" width="100%" alt="Render: four stages of an MSV4 probe, from bare board to assembled board, going into its case, and sealed with the solar panel tilted out">
</p>

<p>
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_four_assembled_boards.jpg" height="280" alt="Four assembled MSV4 boards">
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_pcb_layout.png" height="280" alt="MSV4 PCB layout">
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_pcb_3d.png" height="280" alt="MSV4 PCB 3D view">
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_lockin_front_end.png" height="280" alt="MSV4 lock-in front end schematic">
</p>

### MSV3 probe

A four-layer probe built around a capacitance-to-digital converter, with an analog multiplexer that
swaps the two electrode nodes, and solar and USB charging.

**Main parts:** nRF52840 (E73 module) · FDC2214 capacitance-to-digital converter · TMUX1109
multiplexer · BQ25504 solar harvester · BQ25170 charger · TPS7A0233 LDO<br>
[Board page](MSV3/hardware/MSV3_Probe_PCB/) ·
[Schematic (PDF)](MSV3/hardware/MSV3_Probe_PCB/MSV3_schematic_export_2026-07-26.pdf) ·
[Gerbers](MSV3/hardware/MSV3_Probe_PCB/MSV3_Probe_PCB_fabrication_2026-08-10.zip)

<p>
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_probe_in_pot.jpg" height="280" alt="MSV3 probe in its solar enclosure in a pot">
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_assembly_paste_dispensing.jpg" height="280" alt="MSV3 board on a paste-dispensing machine during assembly">
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_pcb_layout.png" height="280" alt="MSV3 PCB layout">
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_pcb_3d.png" height="280" alt="MSV3 PCB 3D view">
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_fdc2214_front_end.png" height="280" alt="MSV3 FDC2214 front end schematic">
</p>

### DisplayCenter receiver

A two-layer controller board that hears every probe over Bluetooth LE, drives a 480 × 320 touch
display and uploads over Wi-Fi.

**Main parts:** ESP32-S3-WROOM-1U-N16R8 (external antenna) · AP2112K-3.3 LDO · 2N7002 switches ·
USB-C · buzzer<br>
[Board page](DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/) ·
[Schematic](DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_schematic_overview.png) ·
[Gerbers](DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/DisplayCenter_controller_fabrication_2026-07-14.zip)

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/renders/receiver.webp" width="100%" alt="Render: the receiver taken apart, showing its kickstand, rear shell, ESP32-S3 controller board, touch display and front cover">
</p>

<p>
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_receiver.jpg" height="280" alt="DisplayCenter receiver showing plant cards">
  <img src="DisplayCenter/docs/DISPLAY_CARDS_SIX_PLANTS_2026-12-24.png" height="280" alt="The current plant cards: water left, water now and not in soil">
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_pcb_layout.png" height="280" alt="DisplayCenter PCB layout">
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_pcb_3d.png" height="280" alt="DisplayCenter PCB 3D view">
</p>

The photo shows an earlier case and screen; the render shows the current case design. The screen
picture next to the photo is the current one, drawn by the receiver's own code with made-up readings.

### MSV2 probe

A two-layer probe carrying a XIAO nRF52840 Sense module, which times how fast the electrode
charges through its own GPIO pins. Solar charging through a USB charger IC.

**Main parts:** Seeed XIAO nRF52840 Sense · BQ25100 charger<br>
[Board page](MSV2/hardware/) ·
[Schematic](MSV2/hardware/images/MSV2_schematic.png) ·
[Gerbers](MSV2/hardware/MSV2_Probe_PCB_fabrication_2026-06-19.zip)

<p>
  <img src="MSV2/hardware/images/MSV2_probe_in_pot.jpg" height="280" alt="MSV2 probe in its solar enclosure in an outdoor pot">
  <img src="MSV2/hardware/images/MSV2_pcb_layout.png" height="280" alt="MSV2 PCB layout">
  <img src="MSV2/hardware/images/MSV2_pcb_3d.png" height="280" alt="MSV2 PCB 3D view">
</p>

### MSV1 probe

The two-layer analog prototype: an interdigitated comb electrode read by 555 timers, an RC
low-pass filter and a comparator.

**Main parts:** 555 timers (astable and monostable) · RC low-pass filter · comparator<br>
[Board page](MSV1/hardware/) ·
[Schematic](MSV1/hardware/images/MSV1_schematic.png) ·
[Gerbers](MSV1/hardware/MSV1_fabrication_2026-05-01.zip) ·
[Course report](<MSV1/EEC284_Final_Paper (2).pdf>)

<p>
  <img src="MSV1/hardware/images/MSV1_pcb_3d.png" height="280" alt="MSV1 PCB 3D view">
  <img src="MSV1/hardware/images/MSV1_measured_response.png" height="280" alt="MSV1 measured frequency, voltage and capacitance against soil moisture">
</p>

## Four generations

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/renders/generations.webp" width="100%" alt="Render: the bare MSV1, MSV2, MSV3 and MSV4 boards side by side">
  <br>
  <em>The four bare boards at the same scale, drawn from the Gerbers each was ordered from.</em>
</p>

| | Approach | What it taught |
| --- | --- | --- |
| **MSV1** | A comb electrode read by 555 timers and analog filtering | Soil moisture can be measured this way, but the analog output squeezed most of the useful range together |
| **MSV2** | Time the electrode digitally and broadcast from a sleeping radio chip | A useful monitor is a whole system: sensing, power, radio, display, calibration and history all matter |
| **MSV3** | A custom board with a capacitance-to-digital converter and solar charging | Resolution was never the bottleneck. Electrode geometry, soil temperature and the solar panel's voltage were |
| **MSV4** | A new electrode, an impedance measurement instead of capacitance, and a panel that suits the charger | A reading that follows the water closely enough to trigger watering. What is left is in the soil around the blade, not in the electronics |

**MSV2 proved the system.** The receiver, the phone setup, the cloud backend and the dashboard were
all built around it, and it monitored real plants for months. Field use turned up the problems
that make sensor products hard: sleep-current leaks that drained batteries, lost radio packets,
calibration drift and stale web caches.

**MSV3 got the platform right and the sensing wrong.** It updates over Bluetooth in 30 to 50
seconds, with checks that stop an image built for one probe from landing on another. It draws
about 3 mAh a day, roughly 50 days on a full battery with no sun, and every packet carries the
reading, board temperature, battery voltage and status flags. But its reading moved with
temperature and sunlight when the water in the soil had not. Its fine comb sensed only the
half-millimeter of soil touching the board, so a protective coating took up a large share of what
it could see, and the daily swing came in through the electrode rather than the electronics.

**MSV4 changes three things at once.** The electrodes are spaced to sense several times deeper.
Instead of capacitance, the probe measures the soil's impedance and fits a small circuit model, and
the tip temperature is sent alongside so the receiver can correct for it. And a 2 V solar panel
stays well inside the charger's input limit, where MSV3's 6 V panel did not.

**MSV4 does the job.** Between 2026-10-08 and 11-20, two boards sat in two houseplant pots that were
weighed on a kitchen scale throughout, so the reading could be checked against the actual water.
Measured:

- **It tracks the scale.** In the small Begonia pot the stored moisture number sat 13.5 g rms off
  one straight line through three watering cycles. In the larger Alocasia pot each drying cycle,
  fitted on its own, was within 4-11 g rms, but the line shifted after small waterings.
- **The temperature correction comes from the scale.** Soil resistance falls 1.93 ± 0.18 % per °C at
  the tip. The ratio the receiver uses for water left, resistance over capacitance, moves
  3.3 ± 0.3 % per °C. In very dry soil (seen at 71 kΩ) the correction is too strong.
- **The daily swing is smaller, and depends on the pot.** As a share of the probe's own watering
  step, the MSV3 blade read through the older analog circuit swung 29.7 % a day and MSV3 as built
  3.8 %. MSV4 swung 2.7 % in the Begonia pot and 7.4 % in the Alocasia.
- **What is left is in the soil, not the electronics.** Both boards have the same per-reading noise
  (0.6-0.7 % of soil resistance), and recomputing all 104,018 stored numbers from their raw fields
  showed that both pots were processed identically. The likely cause of the Alocasia's extra error,
  not yet tested, is that the soil around the blade in a large pot holds water differently from the
  pot as a whole.
- **It should run for months without sun.** One board drew 2.0 µA asleep and 122 µA on average when
  waking every minute. At the normal ten minutes that works out to about 0.37 mAh a day, or about
  eleven months on its two 60 mAh cells. This is calculated from the measured currents plus a modeled 0.03
  mAh for listening to the receiver; no battery has been run down to check it.
- **The solar charger stops where it should.** One resistor per board sets the limit near 4.1 V. In
  window sun, two boards stopped at 4.07 and 4.08 V and a third reached at least 4.09 V.

Sources: [both pots against the scale](MSV4/docs/MSV4_R15_NOISE_SENSOR10_VS_11_2026-11-04.md) ·
[temperature, resistance](MSV4/docs/MSV4_SENSOR10_TEMPCO_CHECK_2026-10-27.md) and
[water left](MSV4/docs/MSV4_RC_TEMPCO_VS_SCALE_2026-12-16.md) ·
[daily swing, MSV3 against MSV4](MSV4/docs/figures/MSV4_VS_MSV3_DAILY_SWING_2026-11-18.png) ·
[power by wake interval](data/sensor_logs/latest/duty_cycle_power.png) ·
[latest plots](data/sensor_logs/latest/)

## Deciding when to water

The receiver turns each MSV4 reading into **water left**. 100 % is how wet that pot usually settles
after a watering, taken from its last three, and the number falls as the soil dries. It is an
electrical estimate, not the percentage of water by weight.

- **Two kinds of reminder, chosen per plant on the phone:** WATER NOW at 10 % water left (adjustable
  from 5 to 60 %), or after a set number of days since the last watering.
- **Nothing to press after watering.** A watering or a soaking rain is a drop in soil resistance to
  under 60 % of its highest value in the last 24 hours, and it clears the reminder.
- **The reminder gets louder.** The card turns amber and the probe's LED blinks. After 48 hours the
  card turns red and the receiver chimes, except between 8 pm and 10 am.
- **After moving a probe to another pot,** tap **Learn this pot again** for that plant. The receiver
  cannot tell a new pot from a watering by itself.
  [Steps](DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md#moving-a-probe-to-another-pot)

[Everything the screen, LED and phone pages do](docs/CURRENT_BEHAVIOR.md) ·
[How the rule works](DisplayCenter/docs/MSV4_LOCAL_WATER_LEFT.md) ·
[Code](DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h)

**How well it does.** The final rule was replayed on the recorded MSV4 pots, through December 23:

| Pot | WATER NOW after the watering | What was known about the pot |
| --- | --- | --- |
| Small Begonia, three cycles | 6.9, 7.3 and 7.4 days | It was watered about every nine days, so each reminder came about two days before |
| Hoya | 4.7 days | Dry to a finger dug in when next checked, a day later |
| Larger pot, board 5 | 9.0 days | Very dry to the touch when next checked, three days later |
| Large Alocasia | Never | Later judged overwatered during the test |
| Bare soil, probes at three depths | Never | Still moist to the touch at the end |

The order is right, but the exact day a pot became dry was not observed, so the 10 % line is a
sensible default rather than a validated threshold. No MSV4 has been rained on yet: rain was tested
by adding rain shapes measured by an outdoor MSV2 probe to the recorded pots.
[Rule and rain tests](cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md)

### What was tried first

- **A fixed moisture level** fails after a small watering. The probe measures how much a watering
  adds, but the level it settles at afterwards drifts, and a fixed line inherits the drift.
- **A model of the owner's habit** learns the owner's mistakes. It asked for water one day after
  each Alocasia top-up, because it had learned a routine that was itself overwatering.
- **The drying speed** compared with its early value was closer. In the Begonia it fired on days 6.4
  and 6.6 at nearly the same pot weight (1,105 and 1,118 g). The simpler water-left rule replaced it.

One finding from those tests limits any probe of this kind: in the Begonia, the signal per gram of
water lost fell about threefold between days 3 and 5 after a watering. In a large pot the probe
reports its own layer of soil, not the whole pot.
[Watering rules against the scale](MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md)

### Does insertion depth matter?

<p align="center">
  <img src="MSV4/hardware/MSV4_Product_Film/renders/depth.webp" width="100%" alt="Render: three MSV4 probes in cut-away soil with their tips 7, 5 and 3 cm deep">
</p>

Three sealed probes went into one weighed pot of bare soil, with tips at 7, 5 and 3 cm. Resistance
scaled with the length of blade in the soil: the 3 cm probe read 2.16-2.25 times the 7 cm one,
against a length ratio of 2.33, and all three rose together as the pot dried. After 3.6 days the
scale said 74 % of the added water was left and the probes said 86-90 %. Whether depth moves the
watering reminder is still open: none of the three had reached its line by December 23, and one
probe has since moved to the second household. [Test plan and results](MSV4/docs/MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md)

## Engineering highlights

Problems that were measured to the bottom rather than patched around.

- **Sleep current measured, then reduced.** Disconnecting divider and status GPIOs during sleep
  reduced measured MSV3 current from about 65-71 µA to 10-15 µA. An MSV4 board, measured in series
  with its own cells, sleeps at 2.0 µA.
  [MSV3 record](MSV3/docs/MSV3_PRODUCTION_FIRMWARE_2026-08-22.md) ·
  [MSV4 method](MSV4/docs/MSV4_POWER_CHARACTERIZATION_PLAN_2026-12-16.md)
- **Four boards screened with one discriminating test.** A mux sweep initially suggested a dead
  part; repeated measurements after reseating showed the expected 8-15% switching step on all four
  boards and prevented unnecessary bypass rework.
  [Triage record](MSV3/docs/MSV3_FOUR_BOARD_MUX_TRIAGE_2026-08-31.md)
- **Fine-pitch assembly faults separated from design faults.** MSV4 board 1 had three hidden solder
  faults from excess paste, including a 0 Ω short under R15. Resistance checks and controlled
  reflow recovered the board without a schematic change.
  [Bring-up record](MSV4/docs/MSV4_BOARD1_BRINGUP_2026-10-01.md)
- **A solar charger cannot protect a battery from the wrong panel.** MSV3's 6 V panel drove
  current through the charger chip into the cell, which reached 4.49 V against a 3.89 V limit.
  [Root cause](MSV3/docs/MSV3_VIN_DC_OVERVOLTAGE_ROOT_CAUSE_2026-09-15.md)
- **Electrode or electronics?** Four sensor combinations shared one pot so the electrode and the
  readout could be swapped independently. The MSV3 blade swung about ten times more over a day than
  an older electrode on the same kind of circuit, the circuit accounted for at most a fifth of it,
  and a blade on the shaded side of the pot was quiet.
  [Write-up](MSV3/docs/MSV3_ALOCASIA_ELECTRODE_VS_CIRCUIT_2026-09-29.md)
- **A lock-in impedance measurement on a microcontroller.** MSV4 drives its electrodes at eight
  frequencies, demodulates in firmware and fits a circuit model. A simulation using parameters
  fitted from board measurements provides a consistency check within a few degrees of phase; it is
  not an independent predictive validation. Raw sweeps from the second board are stored in the
  cloud so other electrode models can be compared; a constant-phase-element model had the lowest
  residual on the documented soil capture. [Notes](MSV4/docs/MSV4_LOCKIN_MEASUREMENT_NOTES_2026-10-01.md) ·
  [Electrode models](MSV4/docs/MSV4_BOARD2_RAW_SWEEP_MODELS_2026-10-15.md)
- **Checked against a kitchen scale for weeks.** Two MSV4 probes in two weighed pots, through several
  waterings each. Before blaming the larger pot's error on the probe, every stored number was
  recomputed from its raw fields to prove both pots were processed the same way, and a proposed
  cause, steady polarization from the probe's own drive, was tested against the record and rejected
  by about 5.7 sigma. These are two pots, not a calibrated accuracy specification.
  [Write-up](MSV4/docs/MSV4_R15_NOISE_SENSOR10_VS_11_2026-11-04.md) ·
  [First eight days](MSV4/docs/MSV4_MOISTURE_SLOPE_AND_THERMAL_FIT_2026-10-17.md)
- **One rule, two implementations, held equal.** The receiver decides in C++ and the history page
  draws the same rule in TypeScript. A [replay test](DisplayCenter/tests/verify_water_left.mjs) runs
  both and fails on any hour that differs. They agree on all 107,392 hours in 112 recorded and
  simulated cases, including heat, rain, removal and lost readings.
- **An outdoor probe against the weather.** The one MSV2 probe left outdoors was compared with a
  local rain gauge. Since the first rain in October, every rain of about 3 mm or more produced a
  wetting step (11 of 11), and every sizeable step but one fell during rain; the exception came in
  drizzle. The size of the step does not follow the amount: 3 mm and 70 mm gave similar rises. It
  tells you that it rained, not how much. [Write-up](MSV2/docs/MSV2_SENSOR1_VS_WEATHER_2026-12-07.md)
- **A receiver that stopped uploading for 6.7 hours with Wi-Fi up.** Nothing was lost: 1,812 rows
  were queued and delivered after a reset. The receiver now records the real TLS error and
  restarts itself after a stall. [Incident report](DisplayCenter/docs/RECEIVER_TLS_STALL_2026-10-14.md)

## Status

*As of 2026-12-26. [`MSV3/fleet.json`](MSV3/fleet.json) is the live record of where every board is
and what it runs.*

| | State |
| --- | --- |
| **MSV4** | **Final design, in use.** Five boards built, all on the same firmware: one reading every ten minutes, and an LED that blinks only when the plant needs water. Four are **sealed**, with coated electronics, an epoxy-sealed enclosure and the sensing blade left as bare solder mask. New firmware reaches those only over Bluetooth, so every image runs on board 5 first, the one that can still be opened. |
| **MSV3** | Five boards built. Out of service since 2026-12-12, replaced by MSV4. |
| **MSV2** | Its last probe spent months in an outdoor pot and was compared with local rain into early December. |
| **DisplayCenter** | Two receivers built. One runs at home. The other went to a second household with two sealed MSV4 probes on December 25 and has not been set up there yet. |
| **Dashboard** | [Live](https://msv2-plants.netlify.app), with a [demo on synthetic data](https://msv2-plants.netlify.app/?demo=1). |

**Left open:**

- **Fixes not running yet.** The last fixes to the receiver and the cloud functions are in this
  repository but not yet on the devices. [Open work](docs/OPEN_WORK.md)
- **Watering line.** Compare more reminders with touch or pot weight, and see real rain and
  fertilizer, neither of which an MSV4 probe has met in a recorded test.
- **Automatic watering.** A pump board that takes its signal from the receiver has been designed and
  fabricated, with an enclosure modeled around it. It has no firmware yet and has not run a pump.
  [Enclosure](DisplayCenter/hardware/PTB_Pump_Driver/enclosure/) ·
  [Mounting plan](DisplayCenter/docs/AUTO_WATERING_PUMP_MOUNT_PLAN_2026-11-11.md)

## Repository guide

| Folder | What lives there |
| --- | --- |
| [`MSV1/`](MSV1/) | The analog prototype: board files and course report |
| [`MSV2/`](MSV2/) | The XIAO nRF52840 probe: board files, firmware, experiments and field notes |
| [`MSV3/`](MSV3/) | The FDC2214 probe: board files, enclosure, firmware, bootloader, test write-ups and the fleet registry |
| [`MSV4/`](MSV4/) | The impedance probe: board files, enclosures, firmware, parts lists, test write-ups and the [analysis scripts](MSV4/research/) |
| [`DisplayCenter/`](DisplayCenter/) | The receiver: board files, enclosure, firmware, phone setup interface and test scripts |
| [`cloud/`](cloud/) | The database, its edge functions and the hosted dashboard |
| [`docs/`](docs/) | Whole-project documents: [what the system does now](docs/CURRENT_BEHAVIOR.md), [open work](docs/OPEN_WORK.md), [known issues](docs/KNOWN_ISSUES.md), roadmap and the engineering paper |
| [`hardware/`](hardware/) | Shared Altium libraries and parts ordering |
| [`scripts/`](scripts/) | Shared tools: the Bluetooth updater, the fleet scanner and the wired-programming utilities |
| [Sensor plots and data](data/sensor_logs/), [`MSV3/archive/dumps/`](MSV3/archive/dumps/) | Latest charts, experiment records and MSV3 diagnostic dumps |

> [!NOTE]
> **Dated documents are history and are never edited afterwards.** Hardware moves between work
> sessions, so [`MSV3/fleet.json`](MSV3/fleet.json) is the only place that describes the present:
> where each probe is, what is in its soil, what powers it and what has been reworked. Throughout
> the repository, "the code is written", "it compiles", "it was flashed" and "it was seen working"
> are four different claims.

## Building and flashing

The build helpers expect Windows PowerShell and the `arduino-cli.exe` that ships with the Arduino
IDE. From the repository root:

```powershell
# MSV2 probe
powershell -ExecutionPolicy Bypass -File MSV2\scripts\arduino_probe.ps1 -Action compile

# DisplayCenter receiver
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_display.ps1 -Action compile

# MSV3 probe
powershell -ExecutionPolicy Bypass -File MSV3\scripts\arduino_msv3_probe.ps1 -Action doctor
powershell -ExecutionPolicy Bypass -File MSV3\scripts\arduino_msv3_probe.ps1 -Action compile -Sketch arduino/MSV3_Moisture_BLE_Sleep

# MSV4 probe
powershell -ExecutionPolicy Bypass -File MSV4\scripts\arduino_msv4_probe.ps1 -Action doctor
powershell -ExecutionPolicy Bypass -File MSV4\scripts\arduino_msv4_probe.ps1 -Sketch arduino/MSV4_Moisture_BLE_Sleep -SensorId 10 -CpCentiPf 899 -FreshOnly -ReportBootOpenCp -WaterBlink -PhaseCheck

# Tests that need no hardware (Node 24)
node DisplayCenter/tests/run_receiver_checks.mjs
```

The MSV4 options above are the ones the sealed probes run. A moisture build needs that board's
measured stray capacitance (`-CpCentiPf`, in 0.01 pF, from [`MSV3/fleet.json`](MSV3/fleet.json)):
with the 5.6 kΩ drive resistor the probe cannot measure it at boot, so the script refuses to build
without it.

> [!WARNING]
> **Always use the script for that generation, never the Arduino IDE Upload button or a raw
> `arduino-cli` command.** MSV3 and MSV4 need opposite clock settings: the MSV3 board has no
> 32.768 kHz crystal, and MSV4 has a crystal and no USB. Each script enforces its own board's rules
> and refuses unsafe states. Run `doctor` first, and read [Known Issues](docs/KNOWN_ISSUES.md)
> before changing clock, sleep, watchdog or Bluetooth behavior.

- **Firmware over Bluetooth:** MSV3 uses `scripts/ble_ota_update.py --probe N`; MSV4 uses
  `MSV4/scripts/msv4_ble_ota.py <package> --board N`. Run either with `--preflight-only` first.
- **Wired programming** goes through the scripts in [`scripts/`](scripts/), which wait for steady
  contact before touching a board because the programming pins are held by hand. The rules are in
  [`CLAUDE.md`](CLAUDE.md).
- **Receiver** setup, wiring, libraries and Wi-Fi provisioning: the
  [DisplayCenter guide](DisplayCenter/README.md).
- **Cloud:** [`netlify.toml`](netlify.toml) publishes
  [`cloud/web/plant-dashboard/`](cloud/web/plant-dashboard/); database setup, security and
  receiver sign-up are in the [Supabase setup guide](cloud/docs/SUPABASE_SETUP.md). The receiver is
  local-first: it makes outbound requests only, should never be exposed to the internet, and keeps
  Wi-Fi passwords to itself.

## About

Project Treebeard is a personal hardware project by **Sam Amezcua**. It includes working
deployments alongside unfinished research, failed approaches, diagnostic firmware and manufacturing
iterations, on purpose: that history is often the most useful part for anyone building a low-power
environmental sensor.

© 2026 Sam Amezcua. All rights reserved. The repository is public so the work can be read and
reviewed; no license is granted to copy, modify or redistribute the hardware designs, firmware or
software.
