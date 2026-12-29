# Making the probes reach further: options, 2026-12-26

Asked by the maintainer on 2026-12-26: the probes have only been tested in an apartment, and Bluetooth may not reach every part of a
house. Large changes are open, including Wi-Fi or cellular in the probe. Research only: nothing here is built or decided.

Numbers come from [msv4_range_options.py](../research/radio/msv4_range_options.py). **Measured** means our own boards. **Datasheet** and
**calculated** mean exactly that.

## Where today's link stops

Readings the main receiver got from the ten-minute firmware, 2026-12-13 to 12-26 (measured):

| Signal at the receiver | Readings received |
| --- | ---: |
| -30 to -80 dBm | 7,309 of 7,370 (99.2 %) |
| -80 to -92 dBm | 985 of 989 (99.6 %) |
| -92 to -95 dBm | no data |
| about -97 dBm (board 4 outdoors, one afternoon) | 4 of 21 (19 %) |

- The link works fully down to about -92 dBm, then fails within about 5 dB. The datasheet limit of the receiver's chip is -97.5 dBm.
- Most pots here read -55 to -75 dBm, so they have 17 to 37 dB to spare.
- One pot (board 4 in the Hoya, 12-18 to 12-24) read -88 to -90 dBm. It lost nothing, but had only a few dB left.

## What a house adds

| Change | Extra loss at 2.4 GHz | Source |
| --- | ---: | --- |
| Twice as far, same floor | 8 dB | ITU-R P.1238, residential, 1.8-2 GHz row |
| Three times as far | 13 dB | same |
| Each floor | 4 dB | same |
| Outside wall, older UK houses | 11 dB mean | ITU-R P.2346-1 |
| Outside of a wood-frame house, no foil / foil heat shield | 5 / 20 dB mean, 0.5-3 GHz | same |
| Stucco on metal lath | no measured figure found | expect it to be bad |

Calculated from a typical pot here at -65 dBm:

| Spot in a house | Expected signal | Works today? |
| --- | ---: | --- |
| One floor up, twice as far | -77 dBm | Yes |
| One floor up, three times as far | -82 dBm | Yes |
| Yard, three times as far, ordinary outside wall | -90 dBm | Barely |
| Yard, three times as far, foil-lined wall | -98 dBm | No |

A pot that starts at -75 dBm loses 10 dB more and fails in both yard cases.

## The options

Gain is on paper, against today's 105.5 dB link. Battery life is calculated for 120 mAh with no sun; today's probe is 357 days.

| Option | Gain | Battery life | What changes |
| --- | ---: | ---: | --- |
| A. Relay plugged into a wall near the plants | A new starting point in each room | 357 days | No probe change. One ESP32 board per dead zone, plus receiver code |
| B. Bluetooth long range (125 kbps) | +7 dB | 299 days | Firmware on probe and receiver, same boards |
| C. Amplifier in the probe (nRF21540, +20 dBm) | +12 dB, +19 dB with B | Not calculated | New board, different module |
| D. Thread | +6.5 dB, and mains devices pass messages on | Not calculated | New firmware base, and a border router in the house |
| E. Wi-Fi in the probe | About +14 dB, to the nearest access point | 9-26 days at 10 min, 46-113 days hourly | New board, bigger supply, Wi-Fi setup on every probe |
| F. LoRa, 915 MHz | +33 dB or more | 146-294 days at 10 min | New board and antenna, LoRa radio in the receiver |
| G. Cellular (LTE-M) in the probe | Anywhere with coverage | 24 days at 10 min, 109 days hourly | New board, antenna, SIM per probe |

### A. Relay

- It hears the probe over Bluetooth and passes the same 26 bytes to the receiver over the house Wi-Fi. ESPHome's Bluetooth proxies for Home
  Assistant work this way, and several can hear the same device.
- The receiver drops a wake equal to the last one it holds (`BleReceiver.h`), so a probe heard both ways counts once. A wake number lower than
  the last one reads as a probe restart, so a relay must send at once and throw away what it could not deliver, never queue it.
- It works with the sealed probes as they are.
- Not covered by a listen-only relay: the WATER NOW blink (the relay would have to send that beacon too) and firmware updates (still done close to
  the probe).
- A second display receiver is not a relay: it stores readings under its own ID.
- **Water blink through a relay:** the probe advertises for 5 s and then listens for up to 1.5 s. The receiver can put its 12-byte answer in
  its reply to the relay, and the relay broadcasts it. Not built.
- **Cost:** M5Stack ATOM Lite, an ESP32 in a small case with USB-C, $7.50 (2026-12-26), plus a USB charger. Electricity about $1-2 a year,
  estimated from 0.5 W all year.
- It needs house Wi-Fi where it is plugged in, and has to hear the probe at about -80 dBm or better to be comfortable.

**Bluetooth-only repeater (no Wi-Fi setup).** Written the same day, not run on a board: [BLE_REPEATER.md](../../DisplayCenter/docs/BLE_REPEATER.md). The same board can send the probe's packet out again over Bluetooth instead of over Wi-Fi.

- The receiver picks readings by the sensor number and wake number inside the packet and never looks at the sender's address (`BleReceiver.h`), so
  from the code it should accept a repeated packet with no change. Not tried.
- An ESP32-S3 can send at +20 dBm by its datasheet, against the probe's +8: 12 dB louder. Next to a plant in the yard that turns the estimates
  above from -98 to -86 dBm (foil-lined wall) and from -90 to -78 dBm (ordinary wall).
- It has to repeat each reading once, for a few seconds, and remember it. Otherwise two repeaters would echo each other without end.
- The probe takes the water answer from any sender, so the repeater can pass that on too.
- The receiver would log the repeater's signal strength in place of the probe's. The probe's 31-byte advert is full, so a "came through a
  repeater" mark needs the scan response and a receiver change.
- Board seen: M5Stack AtomS3U, ESP32-S3 in a case with a USB-A plug, $12.50 (2026-12-26).
- The repeater still has to reach the receiver over Bluetooth. Where it cannot, use the Wi-Fi version.
- **Send until answered** (the maintainer's idea, 2026-12-26). It runs from an outlet, so it can keep sending for a minute or two where the
  probe stops after 5 s. That covers the receiver listening 25 ms in every 75 and its 2-3 s breaks around cloud uploads.
  - It must stop before the probe's next wake, ten minutes later: an older reading arriving after a newer one looks like a restart.
  - The receiver already answers a new MSV4 reading: the water beacon, 8 s (`Beacons.h`). As a receipt it is loose. It names neither the reading
    nor the probe that set it off, and it is not sent while no card has an answer. So always send for a minimum time first, or add a receipt
    packet with sensor and wake number to the receiver.
  - The receiver sends its answers at the library's default, +9 dBm. It is an ESP32-S3 too; its source asks for +20 since the same day
    (build `ble-20dbm-v1`, on the main receiver since that evening).
  - The probe listens for 1.5 s right after its own 5 s, so a late answer misses it. The repeater can keep the answer and send it at the next
    wake, which makes the blink up to one wake late.

### B. Bluetooth long range

- **Datasheet:** ESP32-S3 sensitivity goes from -97.5 to -104.5 dBm.
- **Open-field tests by others:** 756 m against 345 m between nRF52840 kits at +8 dBm; 640 m against 390 m between Fanstel modules.
- **Indoors:** no controlled test found. Two forum users saw little or no difference.
- **Probe:** the S140 6.1.1 radio stack supports it. The Arduino Bluefruit library is fixed to normal Bluetooth, so the advert has to be set
  up around it.
- **Receiver:** the BLE library in arduino-esp32 3.3.11 is built without extended scanning. NimBLE-Arduino has a long-range scan mode; not tried here.
- **Risk:** the installed probes are sealed. The normal connectable window has to stay, or they can no longer be updated. Prove it on an
  unsealed board first.

### E. Wi-Fi in the probe

- It removes the receiver, but it is still 2.4 GHz, so walls cost the same. It helps mainly because the router or a mesh point is closer.
- **Charge per upload, measured by others:** 109 mC with a fixed IP and no encryption, 341 mC with DHCP and HTTP. Today's whole wake is 7.2 mC
  (measured). Our cloud needs encryption, which adds to that.
- **Supply:** the ESP32-C6 peaks at 354 mA. The probe's regulator (TPS7A02) gives 200 mA, and 354 mA is a 3C load on the two 60 mAh cells.
- **ESP-NOW** (Wi-Fi radio straight to our receiver, no router) costs about 7.7 mC per wake and gets the same +14 dB, or about +18 dB in Espressif's
  long-range mode. The receiver would have to share one radio between this, Bluetooth and Wi-Fi.

### F. LoRa

- **Same processor:** RAK4630 is an nRF52840 and an SX1262 in one 15 x 23 mm module, so the measurement code could carry over.
- **Charge per reading (calculated):** 1.8 mC at the fastest setting, 12 mC at a slower one. The 118 mA peak fits the present regulator.
- **Legal limit in the US:** a single fixed channel needs at least 500 kHz of bandwidth (47 CFR 15.247). The common 125 kHz setting needs 50
  hopping channels at full power. The figures here use 500 kHz.
- **Antenna:** a quarter wave is 82 mm at 915 MHz against 31 mm at 2.4 GHz. A small one gives back some of the gain.
- Ecowitt's WH51 soil sensor uses the same band in the US, with a mains gateway, one AA cell and a 70 s interval.

**Cost against today's probe** (parts for one probe, prices seen 2026-12-26; no shipping, tariff, circuit board, panel, cells or case):

| | Radio parts | All parts | Extra per probe |
|---|---|---|---|
| Today, Bluetooth | E73-2G4M08S1C $6.50 | about $16.60 | - |
| LoRa module added next to the E73 | E73 + E22-900M22S $5.98-7.69 + antenna $0.42 | about $23-25 | $6-8 |
| RAK4630 in place of the E73 | RAK4630 with antenna connector $19.12 + antenna $0.42 | about $30 | $13 |

- "All parts" is `MSV4_BOM_LCSC_2026-09-19.csv` at LCSC's five-board prices, $10.02, plus an estimated $0.05 for two capacitors without an LCSC number.
  It includes the TPS7A0233 regulator at $3.15 with no stock; it was $0.57 on 2026-09-17.
- Receiver side, once per house: a Seeed XIAO ESP32S3 + Wio-SX1262 kit, $10.90 with both antennas, as a bridge. Not built or tried.
- No monthly fee, because the probe talks to our own receiver and not to a LoRa network.
- Prices: LCSC product API (C33033533 for the RAK4630), ebyteiot.com (E73, E22, TX915-FPC-4510), seeedstudio.com.

### G. Cellular

- **Charge per upload:** 115 mC for 40 bytes, measured by Nordic on the nRF9160. Weak signal costs more.
- **Supply:** peaks of roughly 330-425 mA in Nordic's worst-case tables, so a bigger battery and supply.
- **Cost:** nRF9151 about $23 for one; 1NCE SIM $14 for 10 years and 500 MB. Both seen 2026-12-26.
- **One modem in the receiver** covers every probe near it with one SIM. That fits a garden or house with no internet better than a modem in
  each probe.

## Measuring a real house

- The parents' house is the first one. Once their receiver is on Wi-Fi, the signal of each reading reaches the cloud, and the phone page
  shows it in dBm.
- To walk a house without a probe: the receiver's USB command `ble-beacon 600` puts a named beacon, `MSV2-DISPLAY`, on air for ten minutes at
  +9 dBm, about as loud as a probe. From build `ble-20dbm-v1` it is +20, so take 12 dB off to compare with a probe. A Bluetooth scanner app on
  a phone then reads the level in each room. Compare the phone once with a probe in the same spot, because
  its antenna is different.
- Lines to use: better than -80 dBm is comfortable, -80 to -90 dBm has little left, below -92 dBm needs one of the options.

## Not established

- No house has been measured. The house table is a model on top of apartment readings.
- No option here has been built or tried. Gains are datasheet figures without antennas.
- Battery figures for Wi-Fi, ESP-NOW and cellular use other people's boards. The Wi-Fi ones were taken on USB power, which their author says
  reads high.

## Sources

- **Ours:** cached history in `data/sensor_logs/cache/`; wake charge and sleep current from board 4 on 2026-12-16 in
  [fleet.json](../../MSV3/fleet.json).
- **Chips:** [ESP32-S3](https://documentation.espressif.com/esp32-s3_datasheet_en.html) v2.2 and
  [ESP32-C6](https://documentation.espressif.com/esp32-c6_datasheet_en.pdf) v1.6 datasheets,
  [SX1261/2 datasheet](https://cdn.sparkfun.com/assets/6/b/5/1/4/SX1262_datasheet.pdf), [nRF21540](https://www.nordicsemi.com/Products/nRF21540),
  [nRF9160 current tables](https://docs.nordicsemi.com/bundle/ps_nrf9160/page/_tmp/alta.nRF9160/autodita/APPLICATION.CURRENT/parameters.id_current_modem.html).
- **Range tests:** [Nordic DevZone, nRF52840 kits](https://devzone.nordicsemi.com/nordic/nordic-blog/b/blog/posts/nrf52840-dk-range-testing-with-ble-zigbee-and-thread-protocols-at-0-4-and-8dbm-transmit-power-settings),
  [Fanstel BT840](https://fanstel.squarespace.com/bt840), forum reports [1](https://devzone.nordicsemi.com/f/nordic-q-a/77411/testing-range-of-ble-coded-phy-with-nrf52833-dk)
  and [2](https://devzone.nordicsemi.com/f/nordic-q-a/78920/i-have-a-question-about-long-range-communication-of-nrf52840).
- **Buildings:** [ITU-R P.1238](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.1238-3-200304-S!!PDF-E.pdf),
  [ITU-R P.2346-1](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-P.2346-1-2016-PDF-E.pdf).
- **Charge per upload:** [ESP32 Wi-Fi and ESP-NOW](https://github.com/glenn20/upy-esp32-experiments/blob/main/ESPNowvsWifiEnergyUsage/README.md),
  [nRF9160 LTE-M](https://nrfconnectdocs.nordicsemi.com/ncs/latest/nrf/protocols/lte/power_nrf91.html).
- **Long-range modes:** [NimBLE-Arduino scan](https://raw.githubusercontent.com/h2zero/NimBLE-Arduino/master/src/NimBLEScan.h),
  [Espressif Wi-Fi LR](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/wifi-driver/overview.html).
- **Rules, prices, products:** [47 CFR 15.247](https://www.law.cornell.edu/cfr/text/47/15.247), [RAK4630](https://store.rakwireless.com/products/rak4630-wisduo-lpwan-module),
  [nRF9151 at Mouser](https://www.mouser.com/ProductDetail/Nordic-Semiconductor/NRF9151-LACA-R?qs=dbcCsuKDzFXOqvpt%2BT1yAA%3D%3D),
  [1NCE US price list](https://a.storyblok.com/f/335000/x/7e961024e2/1nce_inc_price_list_en.pdf), [ESPHome Bluetooth proxy](https://esphome.io/components/bluetooth_proxy/),
  [Ecowitt WH51](https://oss.ecowitt.net/uploads/20251226/WH51Manual.pdf).
