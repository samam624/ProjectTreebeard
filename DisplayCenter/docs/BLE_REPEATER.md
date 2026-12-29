# Bluetooth repeater

A small ESP32-S3 board in a wall outlet, between a probe the receiver cannot hear and the receiver. It sends each reading again at
+20 dBm (a probe sends at +8) and passes the receiver's water answer back. No Wi-Fi, no setup, no change to a probe or a receiver.

**Status, 2026-12-26: written, compiled and tested on the PC. It has not run on a board.** Why a repeater, and the other ways to get more
range: [MSV4_RANGE_OPTIONS_2026-12-26.md](../../MSV4/docs/MSV4_RANGE_OPTIONS_2026-12-26.md).

## What it does

1. It hears a reading and starts sending the same bytes at once.
2. It keeps sending until the receiver answers: at least 10 s, at most 2 minutes. It learns how often a probe wakes and stops within half that
   time, because an old reading that arrives after a newer one looks like a probe restart to the receiver.
3. It saves the receiver's water answer (the 8 s broadcast after a new MSV4 reading) and sends it while the probe listens. If the fresh answer
   comes too late, the probe gets the saved one, so its blink can be one wake late.

The rules are in [RepeaterCore.h](../arduino/Treebeard_BLE_Repeater/RepeaterCore.h). `node DisplayCenter/tests/verify_repeater.mjs` runs them
against the receiver's packet decoder and the probe's answer reader.

## Board

M5Stack AtomS3U ($12.50 on 2026-12-26): ESP32-S3, a case, a USB-A plug and a light on pin 35. Any ESP32-S3 board works; give the pin of its
light with `-LedPin`.

```powershell
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_repeater.ps1 -Action board-list
powershell -ExecutionPolicy Bypass -File DisplayCenter\scripts\arduino_repeater.ps1 -Action upload -Port COMx
```

The receiver is an ESP32-S3 as well. The script refuses a board with 16 MB of flash, which the receiver has.

## Light

| Colour | Meaning |
| --- | --- |
| Blue | No MSV4 probe heard since it was plugged in |
| Yellow | Sending a reading |
| Green | The receiver answered the last reading |
| Red | Sent for the full time without an answer |

A probe wakes every ten minutes, so allow ten minutes per outlet when looking for a good one. In the probes' quiet hours the light is off,
except in the first 30 minutes after it is plugged in. Over USB, the letter `s` prints the state.

## Limits

- **Red can be wrong.** The receiver sends no answer while no plant has one, for example while every card is learning.
- **Green can be wrong.** The answer does not say which probe it is for. That is why every reading is sent for at least 10 s.
- **MSV2 and MSV3 probes** are passed on for 20 s, without an answer, and do not change the light.
- **Two in a row** pass readings on, but not the water answer. The far one sends for its full 2 minutes and shows red.
- The probe's raw sweep, which only the research tools use, is not passed on.
- The receiver stores the repeater's signal strength in place of the probe's.
- A probe is still updated from close by. Nothing can connect to a repeater.

## First trial

1. Put a probe where the receiver does not hear it for an hour. Note its sensor number.
2. Plug the repeater in between. Within ten minutes: yellow, then green, and the card shows a new reading.
3. Leave it for a day. There should be about 144 readings, and no wake number lower than the one before it.
4. With the card on WATER NOW, the probe should blink within two wakes.

## Making it stronger

- **A louder receiver** (build `ble-20dbm-v1`, on the main receiver since 2026-12-26, not on the parents'): it asks for +20 dBm in place of the library's +9
  (`startBluetooth()` in `Beacons.h`). Espressif says the chip may give up to 2 dB less than asked. The board reports +20; the real output has not been measured. It helps only what the receiver sends:
  its answers, for the blink and for the repeater's stop, and its requests for a probe's raw sweep. It does not hear any better. With an older
  build on the receiver, a repeater near the edge can be heard and still show red.
- **A receipt** with the sensor and wake number, sent by the receiver, would make both light colours certain. Not done.
- **An amplifier.** A 2.4 GHz front-end chip holds a power amplifier, a low-noise receive amplifier and a send/receive switch, and sits between
  radio and antenna with a harmonic filter after it. Skyworks SE2431L gives up to +24 dBm (about $3) and SKY66112-11 +21 dBm.
  - The ESP32-S3 already gives +20, so the best of these adds 4 dB: about 1.4 times the distance indoors, estimated with a loss exponent of 3.
  - Espressif took "External PA is supported" out of the ESP32-S3 datasheet's feature list. The probes' nRF52840 has it: the S140 software
    switches such a chip itself (`BLE_COMMON_OPT_PA_LNA`). So an amplified repeater would be an nRF52840 board.
  - The US limit is 1 W (+30 dBm) into an antenna of up to 6 dBi ([47 CFR 15.247](https://www.law.cornell.edu/cfr/text/47/15.247)), 10 dB above
    the repeater now. Up to five home-built units for personal use need no approval
    ([15.23](https://www.law.cornell.edu/cfr/text/47/15.23)). Selling one does.
- **A better antenna** adds the same number of dB in both directions without a circuit. A second repeater adds a whole new link.
