# Project Treebeard

[![Portfolio and software checks](https://github.com/samam624/ProjectTreebeard/actions/workflows/portfolio-checks.yml/badge.svg)](https://github.com/samam624/ProjectTreebeard/actions/workflows/portfolio-checks.yml)

**Solar-powered soil-moisture probes, a receiver and a cloud dashboard, built to answer one
question: *does this plant need water?***

Project Treebeard watches how the soil in a houseplant's pot dries out and gets watered again. A
probe in the soil wakes periodically, takes a measurement, broadcasts it over Bluetooth LE
and goes back to sleep, running on a small battery charged by a solar panel. A receiver on a shelf
hears every probe, shows each plant on a screen and uploads the history to a phone dashboard. Four
probe generations, MSV1 to MSV4 ("moisture sensor version"), have been built since April 2026.
**MSV4 is the final generation.** Its production firmware sends a fresh measurement every ten
minutes. The receiver estimates how much water is left relative to the pot's wet level and alerts
when that estimate reaches the plant's watering line.

**Sam's role:** hardware architecture, Altium schematic and PCB design, hand assembly and rework,
test planning, bench and field measurement, firmware requirements, and hardware validation.
Software implementation was AI-assisted and verified against physical hardware and recorded data;
the exact contribution boundary is documented in [`CONTRIBUTIONS.md`](CONTRIBUTIONS.md). The
repository keeps the failures alongside the things that worked.

<p align="center">
  <img src="MSV4/hardware/MSV4_Probe_PCB/images/MSV4_four_assembled_boards.jpg" height="260" alt="Four assembled MSV4 probe boards">
  &nbsp;
  <img src="MSV3/hardware/MSV3_Probe_PCB/images/MSV3_probe_in_pot.jpg" height="260" alt="MSV3 probe in its solar enclosure in a pot">
  &nbsp;
  <img src="MSV3/docs/images/alocasia_five_probe_test.jpg" height="260" alt="Five probes sharing one Alocasia pot for a side-by-side test">
  &nbsp;
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_receiver.jpg" height="260" alt="DisplayCenter receiver showing plant cards">
</p>

<p align="center"><em>Four assembled MSV4 boards, an MSV3 probe in its pot, five probes sharing one
pot for a side-by-side test, and the DisplayCenter receiver.</em></p>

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
- [Status and next steps](#status-and-next-steps)
- [Repository guide](#repository-guide)
- [Building and flashing](#building-and-flashing)
- [About](#about)

## Start here for engineering roles

The short [`engineering evidence map`](docs/portfolio/START_HERE.md) links each hardware claim to
photos, schematics, bring-up notes and measured results. The fastest paths are:

- **PCB design and bring-up:** four board generations, the ESP32-S3 receiver and fine-pitch fault
  isolation on MSV4.
- **Validation and reliability:** four-board mux screening, sleep-current measurement and explicit
  separation of measured, inferred and modeled results.
- **Analog and power:** the lock-in front end, electrode experiments and the 6 V panel / 4.49 V
  battery overvoltage root cause.
- **System integration:** BLE probes, receiver, cloud history and the clearly labeled
  [synthetic-data dashboard demo](https://msv2-plants.netlify.app/?demo=1).

## How it works

- **The probe.** A narrow circuit board pushed into the soil. Sleeping almost all the time is what
  lets it run from a small rechargeable battery and a solar panel about 3 cm across.
- **The receiver (DisplayCenter).** A wall-powered box with a screen. It listens all the time,
  filters the readings, shows every plant, and uploads the history when Wi-Fi is available. The
  plants stay on its screen even when the internet is down.
- **The dashboard.** A web page for a phone with each plant's status and history.

```mermaid
flowchart LR
    P[Battery and solar<br>soil probes] -->|Bluetooth LE| D[DisplayCenter<br>ESP32-S3]
    D --> T[Tabletop display]
    F[Phone on local Wi-Fi] <-->|Setup and status| D
    D -->|HTTPS| S[Supabase<br>history and calibration]
    S --> W[Hosted phone dashboard]
    L[Laptop] -.->|Signed firmware<br>over Bluetooth| P
```

Plant names, artwork, probe assignments and Wi-Fi are set up from a phone. The receiver keeps raw
and filtered history and flags probes that have gone quiet. For MSV4 probes the receiver decides
when to show WATER NOW locally, even without Wi-Fi. Each card can use the soil estimate or a
watering interval in days. Older probes keep a watering region learned from when that plant was
actually watered. Probes take signed firmware over Bluetooth without leaving their pots.

**Why it is harder than it sounds.** Two electrodes in soil give a number easily. A number that
means "wet" or "dry" is another matter: the reading also moves with temperature, sunlight on the
pot, fertilizer salts, and how tightly the soil grips the probe. Most of this project has been
about separating those effects from the water.

## The hardware

Every board was designed in Altium. Each board page has the schematic, layout, 3D views and the
Gerbers the board was built from.

### MSV4 probe (final)

A two-layer probe that measures the soil's impedance with a lock-in front end built from two analog
switches, at eight frequencies from 250 kHz to 2.67 MHz. The blade carries two matching electrodes
inside a guard ring on both faces, and a temperature sensor at the tip.

**Main parts:** nRF52840 (E73 module) · 2 × FSUSB42 analog switch · BQ25504 solar harvester ·
TPS7A0233 LDO · 0402 NTC at the tip<br>
[Board page](MSV4/hardware/MSV4_Probe_PCB/) ·
[Schematic](MSV4/hardware/MSV4_Probe_PCB/images/MSV4_schematic_overview.png) ·
[Gerbers](MSV4/hardware/MSV4_Probe_PCB/MSV4_Probe_PCB_fabrication_2026-09-18.zip)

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

<p>
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_receiver.jpg" height="280" alt="DisplayCenter receiver showing plant cards">
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_pcb_layout.png" height="280" alt="DisplayCenter PCB layout">
  <img src="DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/images/DisplayCenter_pcb_3d.png" height="280" alt="DisplayCenter PCB 3D view">
</p>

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

**MSV4 does the job.** Two boards spent a month (2026-10-08 to 11-20) in two houseplant pots that
were weighed on a kitchen scale throughout, so the reading could be checked against the actual
water. Measured:

- **It tracks the scale.** In the small Begonia pot the stored moisture number sat 13.5 g rms off
  one straight line through three watering cycles, and within a day it was as steady as its
  per-reading noise allows (0.28 g rms). In the larger Alocasia pot each drying cycle, fitted on
  its own, was within 4-11 g rms.
- **The temperature correction is right.** The scale gives 1.93 ± 0.18 %/°C for the soil
  resistance against the tip thermistor. The receiver uses 2 %/°C.
- **The daily swing is gone.** Measured the same way as the MSV3 experiment, as a share of the
  probe's own watering step: the MSV3 blade read through the older analog circuit swung 29.7 % a
  day, MSV3 as built 3.8 %, and MSV4 2.7 % in the Begonia pot.
- **What is left is in the soil, not the electronics.** Both boards have the same per-reading noise
  (0.6-0.7 % of soil resistance), and all 104,018 stored numbers from both probes were recomputed
  from their stored resistance and temperature and matched to within rounding, so the two pots
  were processed identically. The Alocasia's extra error came in two forms the scale did not see:
  its offset stepped wetter after the two small waterings, not the full ones, and an afternoon
  wobble appeared only as the soil dried. The likely cause, not yet tested, is that the soil around
  the blade in a large pot holds water differently from the pot as a whole.

Sources: [both pots against the scale](MSV4/docs/MSV4_R15_NOISE_SENSOR10_VS_11_2026-11-04.md) ·
[temperature coefficient](MSV4/docs/MSV4_SENSOR10_TEMPCO_CHECK_2026-10-27.md) ·
[daily swing, MSV3 against MSV4](MSV4/docs/figures/MSV4_VS_MSV3_DAILY_SWING_2026-11-18.png) ·
[latest plots](data/sensor_logs/latest/)

The probe also checks that it is in clean air before calibrating itself, after one calibrated
against a hand. A window-light test raised the battery 108 mV over a morning and showed the
charger stopping at 3.82-3.83 V. In December one resistor on every board was swapped so the charger
now stops near 4.1 V instead, which stores more of the battery, and the final build carries two
60 mAh cells. Measured in window sun afterwards, boards 1 and 2 stopped near 4.08 and 4.07 V, and
board 3 reached at least 4.09 V. Its current draw has not been measured directly; one board held
3.82-3.85 V through a twelve-day drying cycle on the old setting.

## Deciding when to water

**Current MSV4 rule.** The receiver uses six hours of temperature-corrected resistance and
capacitance readings to estimate water left. It learns a wet reference from settled readings
after watering. A reading of 100% represents that pot's wet level. The default WATER NOW line
is 10%. An alert becomes OVERDUE after 48 hours and clears on a detected watering or when
the estimate rises at least ten percentage points above the line.
[Receiver code](DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/watering/WaterLeft.h) and
[History calculation](cloud/supabase/functions/plant-dashboard/water-left-history.ts)

**Moving a probe to a new pot.** Start the receiver and verify that it hears the probe. Place
the probe in its new pot, tap **Learn this pot again** for that plant (Setup, plant, More settings), then water thoroughly and
leave the receiver on overnight. A move while the receiver is off can carry the old pot's wet
reference into the new one. Starting in dry soil can teach the receiver a dry 100% level.

### Earlier experiments

The kitchen-scale record provided an independent check on three earlier approaches.

- **A fixed level fails after a top-up.** The probe measures how much a watering adds correctly:
  across five Alocasia waterings, top-ups included, the rise matched the weighed share of a full
  watering to within 0.08. What drifts is the absolute level afterwards, so any rule that reads a
  level inherits the drift.
- **A model of the owner's habit learns the owner's mistakes.** A water-balance model ran in the
  cloud for a day. Replayed on the record, it said "water" one day after each Alocasia top-up
  because it had learned the watering routine, and that routine has since been judged
  overwatering.
- **The former drying-rate rule.** This experiment took the drying rate 84 hours after watering
  as its reference. It triggered after 12 hours at or below a fifth of that rate, or after 14 days.
  These results describe that earlier rule.
  Replayed on the Begonia, it fired on day 6.4 and day 6.6 of two cycles at nearly the same pot
  weight (1,105 and 1,118 g), about two and a half days before that plant was actually watered.

**How those experimental alerts compared with plant water use.** The scale shows how fast the whole pot was losing water at
the moment the probe fired. In the Begonia the plant's water use had dropped to 0.41-0.53 of its
early rate: past the point where the FAO-56 irrigation guide says stress begins, well short of
wilting. That is the slight underwatering this design aims for. In the larger, overwatered Alocasia
pot the top layer dried while the plant's water use barely slowed, so there the probe answers the
care guides' "dry 2-3 cm down" question instead.

**Why the probe's slowdown runs ahead of the pot's.** The probe's signal per gram of water lost
falls about threefold between day 3 and day 5 after a watering, then holds steady (0.045 pF per gram
in both Begonia cycles). With the reference taken after that knee, the probe's slowdown and the
plant's matched: 0.47 against 0.46. In the Alocasia it never settles, so a probe in a big pot reports
its own layer of soil rather than the whole pot.

**Does insertion depth change the alert?** The depth experiment compared three probe positions
in a single weighed pot, with tips at 7, 5 and 3 cm. The test plan set the criteria before the
first readings.

Sources: [watering rules against the scale](MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md) ·
[depth test plan](MSV4/docs/MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md) ·
[probe gain against the scale](data/sensor_logs/latest/probe_gain_vs_scale.png)

## Engineering highlights

Problems that were measured to the bottom rather than patched around.

- **Sleep current measured, then reduced.** Disconnecting divider and status GPIOs during sleep
  reduced measured MSV3 current from about 65-71 µA to 10-15 µA.
  [Measurement record](MSV3/docs/MSV3_PRODUCTION_FIRMWARE_2026-08-22.md)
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
- **Checked against a kitchen scale for a month.** Two MSV4 probes in two weighed pots, through
  several waterings each. In the smaller pot the reading stayed within
  13.5 g rms of one calibration line across every cycle. The 2 %/°C temperature correction was
  confirmed against the scale (1.93 ± 0.18 %/°C). Before blaming the larger pot's error on the
  probe, every stored number was recomputed from its raw fields to prove both pots were processed
  the same way, and a proposed cause, steady polarization from the probe's own drive, was tested
  against the record and rejected by about 5.7 sigma. These are two pots, not a calibrated accuracy specification.
  [Write-up](MSV4/docs/MSV4_R15_NOISE_SENSOR10_VS_11_2026-11-04.md) ·
  [First eight days](MSV4/docs/MSV4_MOISTURE_SLOPE_AND_THERMAL_FIT_2026-10-17.md)
- **Water left on the receiver and in History.** A [replay test](DisplayCenter/tests/verify_water_left.mjs)
  compares the C++ and TypeScript calculations hour by hour. The two agreed on all 95,365 hours
  in 100 recorded and simulated cases, including heat, rain, removal and lost readings.
- **An outdoor probe against the weather.** The one MSV2 probe left outdoors was compared with a
  local rain gauge. Since the first rain in October, every rain of about 3 mm or more produced a
  wetting step (11 of 11), and every sizeable step but one fell during rain; the exception came in
  drizzle. The size of the step does not follow the amount: 3 mm and 70 mm gave similar rises. It
  tells you that it rained, not how much. [Write-up](MSV2/docs/MSV2_SENSOR1_VS_WEATHER_2026-12-07.md)
- **A receiver that stopped uploading for 6.7 hours with Wi-Fi up.** Nothing was lost: 1,812 rows
  were queued and delivered after a reset. The receiver now records the real TLS error and
  restarts itself after a stall. [Incident report](DisplayCenter/docs/RECEIVER_TLS_STALL_2026-10-14.md)

## Status and next steps

*MSV4, MSV3, receiver and dashboard rows as of 2026-12-15; MSV2 row as of 2026-12-07.
[`MSV3/fleet.json`](MSV3/fleet.json) is the live record of where every board is.*

| | State |
| --- | --- |
| **MSV4** | **Final design.** Five boards built, all with the same 5.6 kΩ drive resistor and the charger stopping near 4.1 V; the final build carries two 60 mAh cells. Every board in use runs the same production firmware: one fresh reading every 10 minutes and nothing in between. Boards 1-3 are **sealed**: conformal coating on the electronics, an epoxy-sealed enclosure and the sensing blade left as bare solder mask. Sealed means no wired access, so a new image reaches them only over Bluetooth after it has run on an unsealed board, including an update back out of it. Since 2026-12-13 the three sealed boards share one weighed pot at 7, 5 and 3 cm for the depth test. Board 5 stays in a screw-together enclosure as the demonstration unit, in a Begonia. Board 4 is coated and waiting for final assembly. |
| **MSV3** | Five boards built. All are out of service since 2026-12-12; the MSV4 boards have taken over. |
| **MSV2** | One probe is still in a pot outdoors, compared against local rain into early December. |
| **DisplayCenter** | Running. It hears every probe generation and shows LEARNING, UNCERTAIN, WATER NOW or OVERDUE on each MSV4 card from the drying-rate rule. Two receivers are built, the main one and a second for another household. Either can be set up without internet, and then works out WATER NOW on its own. |
| **Dashboard** | [Live](https://msv2-plants.netlify.app). |

The moisture sensor is complete. Next:

1. **The depth test.** Find out whether insertion depth moves the WATER NOW alert in a repeatable
   way, by rotating the three sealed boards through the three depths, one watering cycle each.
   [Test plan](MSV4/docs/MSV4_SLOPE_DEPTH_TEST_PLAN_2026-12-08.md)
2. **Automatic watering.** A dedicated pump board, taking its signal from the receiver's WATER NOW,
   drives a 12 V peristaltic pump. The board has been designed in Altium and ordered; the pump's
   mounting is designed. None of it has been assembled yet.
   [Pump mounting plan](DisplayCenter/docs/AUTO_WATERING_PUMP_MOUNT_PLAN_2026-11-11.md)

## Repository guide

| Folder | What lives there |
| --- | --- |
| [`MSV1/`](MSV1/) | The analog prototype: board files and course report |
| [`MSV2/`](MSV2/) | The XIAO nRF52840 probe: board files, firmware, experiments and field notes |
| [`MSV3/`](MSV3/) | The FDC2214 probe: board files, enclosure, firmware, bootloader, test write-ups and the fleet registry |
| [`MSV4/`](MSV4/) | The impedance probe: board files, enclosures, firmware, parts lists and test write-ups |
| [`DisplayCenter/`](DisplayCenter/) | The receiver: board files, enclosure, firmware, phone setup interface and test scripts |
| [`cloud/`](cloud/) | The database, its edge functions and the hosted dashboard |
| [`docs/`](docs/) | Cross-project notes: known issues, roadmap and the engineering paper |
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
powershell -ExecutionPolicy Bypass -File MSV4\scripts\arduino_msv4_probe.ps1 -Sketch arduino/MSV4_Moisture_BLE_Sleep -SensorId 10 -CpCentiPf 899
```

An MSV4 moisture build needs that board's measured stray capacitance (`-CpCentiPf`, in 0.01 pF,
from [`MSV3/fleet.json`](MSV3/fleet.json)): with the 5.6 kΩ drive resistor the probe cannot measure
it at boot, so the script refuses to build without it.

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
