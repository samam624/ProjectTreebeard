#!/usr/bin/env python3
"""Hear the receiver's WATER NOW beacon, or stand in for the receiver on a bench (Windows).

  python MSV4/scripts/msv4_water_beacon.py --listen --seconds 900
  python MSV4/scripts/msv4_water_beacon.py --publish 14 --seconds 1800          # WATER NOW
  python MSV4/scripts/msv4_water_beacon.py --publish 14 --ok --seconds 1800     # watered

--publish keeps the packet on air the whole time, so a probe built with -WaterBlink hears it at its
next report. A receiver in range that has an answer for the same sensor would contradict it.
The packet is the ABI in MSV4/arduino/MSV4_Moisture_BLE_Sleep/WaterStatus.h.
"""

from __future__ import annotations

import argparse
import asyncio
import struct
import sys
from datetime import datetime

COMPANY_ID = 0xFFFF
MAGIC = b"TBWS"
LAYOUT = 2
FLAG_QUIET = 1


def build(known: int, water: int, quiet: bool = False) -> bytes:
    """Manufacturer data without the company ID, which the radio APIs carry separately."""
    return MAGIC + struct.pack("<BHHB", LAYOUT, known, water & known, FLAG_QUIET if quiet else 0)


def decode(payload: bytes) -> tuple[int, int, int] | None:
    if len(payload) != 10 or payload[:4] != MAGIC or payload[4] != LAYOUT:
        return None
    return struct.unpack_from("<HHB", payload, 5)


def sensors(mask: int) -> str:
    return ", ".join(str(i + 1) for i in range(16) if mask >> i & 1) or "none"


async def listen(seconds: float) -> int:
    from bleak import BleakScanner

    last: dict[str, tuple[tuple[int, int, int], float]] = {}

    def callback(device, advertisement):
        found = decode(bytes(advertisement.manufacturer_data.get(COMPANY_ID, b"")))
        if found is None:
            return
        now = asyncio.get_running_loop().time()
        before = last.get(device.address)
        last[device.address] = (found, now)
        if before is None or before[0] != found or now - before[1] > 15:
            print(f"{datetime.now():%H:%M:%S} {device.address} rssi {advertisement.rssi}: answers for "
                  f"{sensors(found[0])}; WATER NOW {sensors(found[1])}"
                  f"{'; quiet hours' if found[2] & FLAG_QUIET else ''}", flush=True)

    async with BleakScanner(callback):
        await asyncio.sleep(seconds)
    if not last:
        print("No water beacon heard.")
    return 0 if last else 1


async def publish(sensor: int, water: bool, quiet: bool, seconds: float) -> int:
    from winrt.windows.devices.bluetooth.advertisement import (
        BluetoothLEAdvertisementPublisher, BluetoothLEAdvertisementPublisherStatus as Status,
        BluetoothLEManufacturerData)
    from winrt.windows.storage.streams import DataWriter

    bit = 1 << (sensor - 1)
    writer = DataWriter()
    writer.write_bytes(build(bit, bit if water else 0, quiet))
    publisher = BluetoothLEAdvertisementPublisher()
    publisher.advertisement.manufacturer_data.append(
        BluetoothLEManufacturerData(COMPANY_ID, writer.detach_buffer()))
    publisher.start()
    try:
        for _ in range(50):
            await asyncio.sleep(0.1)
            if publisher.status in (Status.STARTED, Status.ABORTED):
                break
        if publisher.status != Status.STARTED:
            print(f"Windows did not put the beacon on air (status {publisher.status!r}).")
            return 1
        print(f"On air for {seconds:.0f} s: sensor {sensor} {'WATER NOW' if water else 'OK'}{', quiet' if quiet else ''}", flush=True)
        await asyncio.sleep(seconds)
    finally:
        publisher.stop()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--listen", action="store_true")
    mode.add_argument("--publish", type=int, metavar="SENSOR", choices=range(1, 17))
    mode.add_argument("--self-test", action="store_true")
    parser.add_argument("--ok", action="store_true", help="with --publish: say OK instead of WATER NOW")
    parser.add_argument("--quiet", action="store_true", help="with --publish: quiet hours, LED dark")
    parser.add_argument("--seconds", type=float, default=900.0)
    args = parser.parse_args()
    if args.self_test:
        # Byte for byte what buildPacket(0x2000, 0x2000) writes after the company ID.
        assert build(0x2000, 0x2000) == b"TBWS\x02\x00\x20\x00\x20\x00"
        assert build(0x2000, 0x2000, True) == b"TBWS\x02\x00\x20\x00\x20\x01"
        assert decode(build(0x2600, 0x2000, True)) == (0x2600, 0x2000, 1) and decode(b"MSV2" + bytes(6)) is None
        print("self-test passed")
        return 0
    if args.listen:
        return asyncio.run(listen(args.seconds))
    return asyncio.run(publish(args.publish, not args.ok, args.quiet, args.seconds))


if __name__ == "__main__":
    sys.exit(main())
