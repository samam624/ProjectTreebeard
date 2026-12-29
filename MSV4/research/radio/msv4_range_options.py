#!/usr/bin/env python3
"""How far an MSV4 probe reaches today, and what each longer-range radio would add and cost.

Three parts:
  1. MEASURED   share of readings the main receiver got, by signal level, from the cached cloud
                history of the ten-minute production firmware (sensors 10-14 since 2026-12-13).
  2. DATASHEET  link budget of each option: transmit power minus receiver sensitivity.
  3. CALCULATED battery use per day, from charge per upload (each source is named below).

Sources and what they do not cover: MSV4/docs/MSV4_RANGE_OPTIONS_2026-12-26.md.

Run from the repository root:  python MSV4/research/radio/msv4_range_options.py
"""

from __future__ import annotations

import math
from pathlib import Path

import pandas as pd

CACHE = Path("data/sensor_logs/cache/MSV2088A3104A7AC")
PRODUCTION_SENSORS = (10, 11, 12, 13, 14)
PRODUCTION_SINCE = "2026-12-13 08:00+00:00"
CADENCE_S = 600
LEVELS_DBM = (-105, -95, -92, -86, -80, -70, -60, -30)

# ------------------------------------------------------------------------------- link budget ----
# (option, transmit dBm, receiver sensitivity dBm). Datasheet typical values, no antennas, no walls.
LINKS = (
    ("BLE 1M, as built (nRF52840 +8 -> ESP32-S3)", 8, -97.5),
    ("BLE long range, 125 kbps, same hardware", 8, -104.5),
    ("BLE 1M with an nRF21540 amplifier in the probe", 20, -97.5),
    ("BLE long range with the amplifier", 20, -104.5),
    ("Thread / 802.15.4 (nRF52840 +8 -> ESP32-C6)", 8, -104.0),
    ("Wi-Fi 802.11b 1 Mbps (ESP32-C6 +21 -> ESP32-S3)", 21, -98.4),
    ("LoRa 915 MHz, 500 kHz, SF7 (SX1262 +22)", 22, -117.0),
    ("LoRa 915 MHz, 500 kHz, SF12 (SX1262 +22)", 22, -129.0),
)
RESIDENTIAL_N = 28.0  # dB per decade of distance, ITU-R P.1238 residential, 1.8-2 GHz row

# ---------------------------------------------------------------------------- charge per send ----
MEASURED_WAKE_MC = 7.2      # board 4, 2026-12-16: a whole wake, sweep, fit and BLE window included
MEASURED_SLEEP_UA = 2.0     # same test
CELLS_MAH = 120.0           # two 60 mAh cells in parallel
TX8_DCDC_MA = 14.8          # nRF52840 specification, +8 dBm, DC/DC
SX1262_TX22_MA = 118.0      # SX1261/2 datasheet, +22 dBm, 868/915 MHz
WIFI_STATIC_MC = 108.6      # glenn20/upy-esp32-experiments: static IP, MQTT, no TLS, USB supply
WIFI_DHCP_MC = 341.3        # same source: DHCP, HTTP POST, no TLS
ESPNOW_MC = 7.68            # same source: ESP-NOW, whole wake
LTE_M_MC = 115.06           # Nordic nRF Connect SDK docs: nRF9160, 40-byte upload, PPK II
READING_BYTES = 26          # the manufacturer data MSV4 sends now


def coded_event_ms(ad_bytes: int = 31) -> float:
    """Air time of one extended advertising event on the 125 kbps PHY: three primaries, one auxiliary."""
    def pdu_us(payload: int) -> float:
        # preamble 80, access address 256, CI 16, TERM1 24, (header 2 + payload + CRC 3) at 64 us/byte, TERM2 24
        return 80 + 256 + 16 + 24 + (2 + payload + 3) * 64 + 24
    return (3 * pdu_us(7) + pdu_us(10 + ad_bytes)) / 1000.0


def lora_airtime_ms(payload: int, sf: int, bw_hz: float = 500e3, preamble: int = 8) -> float:
    """Semtech's air time formula: explicit header, CRC on, coding rate 4/5."""
    symbol_ms = 2 ** sf / bw_hz * 1000.0
    low_rate = 1 if symbol_ms >= 16.0 else 0
    blocks = math.ceil((8 * payload - 4 * sf + 28 + 16) / (4 * (sf - 2 * low_rate)))
    return (preamble + 4.25 + 8 + max(blocks * 5, 0)) * symbol_ms


def reception() -> pd.DataFrame:
    parts = []
    for sensor in PRODUCTION_SENSORS:
        d = pd.read_csv(CACHE / f"sensor{sensor}_raw.csv", usecols=["timestamp_iso", "wake", "rssi"]).dropna()
        d["t"] = pd.to_datetime(d.timestamp_iso, format="ISO8601", utc=True)
        d = d.sort_values("t")
        d["wakes"] = d.wake.diff()
        d["gap_s"] = d.t.diff().dt.total_seconds()
        # A restarted counter or another cadence is not a missed packet.
        d = d[(d.t > PRODUCTION_SINCE) & d.wakes.between(1, 999) &
              (d.gap_s / d.wakes).between(CADENCE_S / 2, CADENCE_S * 1.5)]
        blocks = d.groupby(d.t.dt.floor("6h")).agg(got=("wakes", "size"), sent=("wakes", "sum"),
                                                   dbm=("rssi", "median"))
        parts.append(blocks.assign(sensor=sensor))
    blocks = pd.concat(parts)
    table = blocks.groupby(pd.cut(blocks.dbm, LEVELS_DBM), observed=True).agg(
        six_hour_blocks=("got", "size"), got=("got", "sum"), sent=("sent", "sum"))
    table["percent"] = (100 * table.got / table.sent).round(1)
    return table


def per_day_mah(send_mc: float, sends_per_day: float) -> float:
    """Today's probe (sleep, sweep, its BLE window) plus the extra sends."""
    today = 144 * MEASURED_WAKE_MC / 3600 + MEASURED_SLEEP_UA * 24 / 1000
    return today + sends_per_day * send_mc / 3600


def main() -> None:
    print("1. Readings received, ten-minute firmware, by the six-hour median signal (measured)")
    print(reception().to_string(), "\n")

    print("2. Link budget against today's (datasheet) and what it is worth in distance indoors")
    base = LINKS[0][1] - LINKS[0][2]
    for name, tx, rx in LINKS:
        gain = tx - rx - base
        print(f"   {name:52s} {tx - rx:6.1f} dB  {gain:+5.1f} dB  x{10 ** (gain / RESIDENTIAL_N):4.1f}")
    print("   LoRa also loses 8.5 dB less than 2.4 GHz over the same path (20 log 2440/915), before the")
    print("   antenna, which works less well at 915 MHz on a board this small.\n")

    coded16 = coded_event_ms() * TX8_DCDC_MA * 16 / 1000
    lora7, lora10 = (lora_airtime_ms(READING_BYTES, sf) * SX1262_TX22_MA / 1000 for sf in (7, 10))
    print(f"   BLE long range: {coded_event_ms():.2f} ms on air per event against 1.13 ms today")
    print(f"   LoRa 500 kHz: SF7 {lora_airtime_ms(READING_BYTES, 7):.1f} ms, SF10 {lora_airtime_ms(READING_BYTES, 10):.0f} ms\n")

    print("3. Battery use, extra radio on top of today's probe (calculated)")
    print(f"   {'':42s} {'mC/send':>8s} {'every 10 min':>22s} {'every hour':>22s}")
    for name, mc in (("today, nothing added", 0.0), ("BLE long range, 16 events", coded16),
                     ("LoRa SF7, one packet", lora7), ("LoRa SF10, one packet", lora10),
                     ("ESP-NOW to the receiver", ESPNOW_MC), ("Wi-Fi, fixed IP, no TLS", WIFI_STATIC_MC),
                     ("Wi-Fi, DHCP and HTTP, no TLS", WIFI_DHCP_MC), ("LTE-M, 40 bytes", LTE_M_MC)):
        cells = "".join(f"{per_day_mah(mc, n):8.2f} mAh/d {CELLS_MAH / per_day_mah(mc, n):5.0f} d" for n in (144, 24))
        print(f"   {name:42s} {mc:8.1f} {cells}")
    print(f"   Days are {CELLS_MAH:.0f} mAh with no sun, no self-discharge and no margin.")


if __name__ == "__main__":
    main()
