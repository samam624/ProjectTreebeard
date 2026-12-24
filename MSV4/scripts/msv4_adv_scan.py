#!/usr/bin/env python3
"""Listen for MSV4 production advertisements and decode them.

The packet layout is an ABI with startAdv() in
MSV4/arduino/MSV4_Moisture_BLE_Sleep/MSV4_Moisture_BLE_Sleep.ino. Change one side, change the
other, and run --self-test before trusting this against hardware.

Examples:
  python MSV4/scripts/msv4_adv_scan.py --self-test
  python MSV4/scripts/msv4_adv_scan.py --seconds 150 --sensor 10 --require-progress
  python MSV4/scripts/msv4_adv_scan.py --seconds 3700 --sensor 14 --require-progress
  python MSV4/scripts/msv4_adv_scan.py --seconds 0 --csv data/sensor_logs/msv4_s10.csv
  python MSV4/scripts/msv4_adv_scan.py --read-build F6:26:7D:76:AD:95 --rs-ohms 5600

For a fresh-only build, allow two full sample intervals plus a margin to verify progress.
"""

from __future__ import annotations

import argparse
import asyncio
import csv
import re
import struct
import sys
import time
from datetime import datetime
from pathlib import Path

COMPANY_ID = 0xFFFF
MAGIC = b"MSV2"
# Bleak hands over manufacturer data WITHOUT the two company-ID bytes, so every offset here is the
# firmware's mfg[] index minus 2.
PAYLOAD_LEN = 21
# Application version 262150 added three bytes: die temperature and a second flags byte.
EXTENDED_LEN = 24

FLAG_FRESH = 1 << 1
FLAG_TEMP_OK = 1 << 2
FLAG_OTA_OK = 1 << 4
FLAG_INVALID = 1 << 5
FLAG_MSV4 = 1 << 7
FLAG2_DIE_TEMP_OK = 1 << 0
# Layout B (application version 262152): the fit residual moved into what was Rsoil's always-zero
# top byte, and the two bytes that held Cp and the residual now hold Cd in 0.01 pF. Cp left the
# packet; it is in the DIS hardware revision string (--read-build).
FLAG2_LAYOUT_B = 1 << 1
# Application version 262154: most wakes send a short NON-CONNECTABLE burst. A packet with this
# bit set cannot be connected to; wait for one without it (every tenth wake, and the first three
# after a boot).
FLAG2_SHORT_BURST = 1 << 2
# Application version 262155: the nRF52840's DCDCEN register as the probe read it back while
# building this packet. Clear on the first wake of every boot (the converter is requested when
# that wake's window closes) and in every packet from an older image.
FLAG2_DCDC_ON = 1 << 3
# Application version 262157: the moisture fields came from an accepted warm-start fit (one fit
# started from the last full fit's answer) instead of the four cold starts. It belongs to the
# reading, so the repeats of a reading carry the same bit.
FLAG2_FIT_WARM = 1 << 4
# A discharge-burn test image (built with -BurnFloorMv): the probe will spin instead of sleep
# until its next wake. No production image sets it.
FLAG2_BURN = 1 << 5
# Application version 262160: no Cp calibration has been accepted this boot, so Cd is on the
# build's Cp. That is zero unless the build carries the board's own (see the DIS string), and
# with zero Cd is the whole node capacitance, Cp included. The probe calibrates straight after
# its first sane reading in air. Rsoil and Cm do not depend on Cp. Clear in every packet from an
# older image, which calibrated at boot whatever the blade was in.
FLAG2_CP_DEFAULT = 1 << 6
# Application version 262165: the battery saver is saving (battery below 3500 mV), so moisture is
# measured less often than the build's cadence (every 30th wake at most), and only those wakes
# and the first three of a boot can be connected to. Clear in every packet from an older image,
# which had no saver.
FLAG2_SAVER = 1 << 7

RSOIL_DECIOHM_MAX = 4_000_000
CP_DEFAULT_DECI_PF = 120
# Soil conductivity rises about 2 %/C. The probe sends Rsoil uncorrected; this is the same
# correction the bring-up console's `moisture` command applies.
EC_TEMPCO_PER_C = 0.02

CSV_FIELDS = ["time", "sensor", "counter", "rssi", "battery_mv", "tip_c", "moisture_valid",
              "fresh", "rsoil_ohm", "rsoil_open", "rsoil25_ohm", "cm_pf", "cp_pf", "cp_default",
              "fit_rms", "ota_ok", "die_c", "cd_pf", "connectable", "dcdc", "fit_warm", "burn",
              "cp_uncalibrated", "saver"]


def decode(payload: bytes) -> dict | None:
    """Decode one manufacturer payload (company ID already stripped). None if it is not MSV4."""
    if len(payload) < PAYLOAD_LEN or payload[0:4] != MAGIC:
        return None
    flags = payload[14]
    if not flags & FLAG_MSV4:
        return None
    sensor = payload[4]
    counter = payload[5] | (payload[6] << 8) | (payload[7] << 16)
    rsoil_word, battery_mv = struct.unpack_from("<IH", payload, 8)
    rsoil_deci = rsoil_word & 0xFFFFFF
    temp_q4, cm_deci = struct.unpack_from("<hH", payload, 15)
    flags2 = payload[23] if len(payload) >= EXTENDED_LEN else 0
    if flags2 & FLAG2_LAYOUT_B:
        rms_e4, cp_deci = rsoil_word >> 24, None
        cd_centi = struct.unpack_from("<H", payload, 19)[0]
    else:
        cp_deci, rms_e4, cd_centi = payload[19], payload[20], 0

    die_c = None
    if flags2 & FLAG2_DIE_TEMP_OK:
        die_c = struct.unpack_from("<h", payload, 21)[0] / 4.0

    valid = not flags & FLAG_INVALID
    temp_ok = bool(flags & FLAG_TEMP_OK)
    tip_c = temp_q4 / 4.0 if temp_ok else None
    rsoil = rsoil_deci / 10.0 if valid else None
    rsoil25 = None
    if rsoil is not None and tip_c is not None and rsoil_deci < RSOIL_DECIOHM_MAX:
        rsoil25 = rsoil * (1.0 + EC_TEMPCO_PER_C * (tip_c - 25.0))
    return {
        "sensor": sensor,
        "counter": counter,
        "battery_mv": battery_mv or None,
        "tip_c": tip_c,
        "moisture_valid": valid,
        "fresh": bool(flags & FLAG_FRESH),
        "rsoil_ohm": rsoil,
        "rsoil_open": valid and rsoil_deci >= RSOIL_DECIOHM_MAX,
        "rsoil25_ohm": rsoil25,
        "cm_pf": cm_deci / 10.0 if valid else None,
        "cd_pf": cd_centi / 100.0 if valid and cd_centi else None,
        "cp_pf": cp_deci / 10.0 if cp_deci is not None else None,
        "cp_default": cp_deci == CP_DEFAULT_DECI_PF,
        "fit_rms": rms_e4 / 1e4 if valid else None,
        "ota_ok": bool(flags & FLAG_OTA_OK),
        "die_c": die_c,
        "connectable": not flags2 & FLAG2_SHORT_BURST,
        "dcdc": bool(flags2 & FLAG2_DCDC_ON),
        "fit_warm": bool(valid and flags2 & FLAG2_FIT_WARM),
        "burn": bool(flags2 & FLAG2_BURN),
        "cp_uncalibrated": bool(flags2 & FLAG2_CP_DEFAULT),
        "saver": bool(flags2 & FLAG2_SAVER),
    }


# The raw sweep in the scan response (application version 262172 onward), Service Data under its
# own 16-bit UUID so Bleak's per-company-ID merge cannot overwrite the advertisement. Layout: the
# comment above SWEEP_RSP_LEN in the sketch. Bleak hands over the data WITHOUT the two UUID bytes.
SWEEP_UUID = "00004d34-0000-1000-8000-00805f9b34fb"
SWEEP_LAYOUT = 1
SWEEP_LEN = 27
SWEEP_N = (64, 48, 32, 24, 16, 12, 8, 6)   # SPEC_N, 250 kHz .. 2.67 MHz
SWEEP_CSV_FIELDS = (["time", "address", "rssi", "sensor", "counter_lo", "counter"]
                    + [f"{part}{i}" for i in range(len(SWEEP_N)) for part in ("re", "im")])


def decode_sweep(payload: bytes) -> dict | None:
    """The scan response's raw sweep: H at the 8 SWEEP_N points, in units of drive."""
    if len(payload) != SWEEP_LEN or payload[0] != SWEEP_LAYOUT:
        return None

    def s12(v: int) -> int:
        return v - 4096 if v & 0x800 else v

    points = []
    for i in range(len(SWEEP_N)):
        b0, b1, b2 = payload[3 + 3 * i: 6 + 3 * i]
        re = s12(b0 | ((b1 & 0x0F) << 8))
        im = s12((b1 >> 4) | (b2 << 4))
        points.append(complex(re / 2048.0, im / 2048.0))
    return {"sensor": payload[1], "counter_lo": payload[2], "h": points}


def describe(row: dict) -> str:
    battery = f"{row['battery_mv']} mV" if row["battery_mv"] else "battery ?"
    tip = f"tip {row['tip_c']:.2f} C" if row["tip_c"] is not None else "tip ?"
    if row["die_c"] is not None:
        tip += f" die {row['die_c']:.2f} C"
    cd = f"Cd {row['cd_pf']:.2f} pF " if row["cd_pf"] is not None else ""
    if not row["moisture_valid"]:
        moisture = "moisture INVALID"
    elif row["rsoil_open"]:
        moisture = f"OPEN, nothing conducting | {cd}rms {row['fit_rms']:.4f}"
    else:
        r25 = f" ({row['rsoil25_ohm']:.1f} @25C)" if row["rsoil25_ohm"] is not None else ""
        moisture = (f"Rsoil {row['rsoil_ohm']:.1f} ohm{r25} Cm {row['cm_pf']:.1f} pF "
                    f"{cd}rms {row['fit_rms']:.4f}")
    if row["moisture_valid"]:
        moisture += " warm fit" if row["fit_warm"] else " full fit"
    cp = ""
    if row["cp_pf"] is not None:
        cp = f" | Cp {row['cp_pf']:.1f} pF" + (" (DEFAULT)" if row["cp_default"] else "")
    marks = ("fresh" if row["fresh"] else "repeat") + ("" if row["ota_ok"] else ", OTA closed")
    marks += ", connectable" if row["connectable"] else ", short burst"
    marks += ", DC/DC on" if row["dcdc"] else ", DC/DC off"
    if row["burn"]:
        marks += ", BURNING"
    if row["cp_uncalibrated"]:
        marks += ", Cp NOT CALIBRATED this boot (Cd is on the build's Cp)"
    if row["saver"]:
        marks += ", BATTERY SAVER (moisture measured less often)"
    return f"sensor {row['sensor']} #{row['counter']} {battery} {tip} | {moisture}{cp} | {marks}"


# --------------------------------------------------------------------------------- self-test --
def _encode(sensor, counter, rsoil_deci, battery_mv, flags, temp_q4, cm_deci, cp_deci, rms_e4,
            die_q4=None, flags2=None, cd_centi=None):
    """Written from the firmware's layout comment, independently of decode().

    Without die_q4/flags2 this is the 23-byte packet of application version 262148. Passing
    cd_centi makes it layout B (262152): cp_deci is then not on the wire at all.
    """
    layout_b = cd_centi is not None
    if layout_b:
        flags2 = (flags2 or 0) | FLAG2_LAYOUT_B
    mfg = bytearray(23 if flags2 is None else 26)
    if flags2 is not None:
        mfg[23:25] = (die_q4 or 0).to_bytes(2, "little", signed=True)
        mfg[25] = flags2
    mfg[0:2] = COMPANY_ID.to_bytes(2, "little")
    mfg[2:6] = MAGIC
    mfg[6] = sensor
    mfg[7:10] = counter.to_bytes(3, "little")
    # One 32-bit word on the wire: an MSV3 packet uses all of it as an FDC count; an MSV4 packet
    # uses the low 24 bits for Rsoil and, in layout B, the top byte for the fit residual.
    mfg[10:14] = (rsoil_deci | ((rms_e4 << 24) if layout_b else 0)).to_bytes(4, "little")
    mfg[14:16] = battery_mv.to_bytes(2, "little")
    mfg[16] = flags
    mfg[17:19] = temp_q4.to_bytes(2, "little", signed=True)
    mfg[19:21] = cm_deci.to_bytes(2, "little")
    if layout_b:
        mfg[21:23] = cd_centi.to_bytes(2, "little")
    else:
        mfg[21] = cp_deci
        mfg[22] = rms_e4
    return bytes(mfg[2:])  # what Bleak delivers


def self_test() -> int:
    failures = []

    def check(name, got, want):
        if got != want:
            failures.append(f"{name}: got {got!r}, want {want!r}")

    # A wet reading: 355.0 ohm at 26.75 C, Cm 671.0 pF, Cp 8.8 pF, rms 0.0015, 3814 mV.
    row = decode(_encode(10, 0x012345, 3550, 3814, FLAG_MSV4 | FLAG_FRESH | FLAG_TEMP_OK | FLAG_OTA_OK,
                         107, 6710, 88, 15))
    check("sensor", row["sensor"], 10)
    check("counter", row["counter"], 0x012345)
    check("battery", row["battery_mv"], 3814)
    check("tip", row["tip_c"], 26.75)
    check("rsoil", row["rsoil_ohm"], 355.0)
    check("rsoil25", round(row["rsoil25_ohm"], 3), round(355.0 * (1 + 0.02 * 1.75), 3))
    check("cm", row["cm_pf"], 671.0)
    check("cp", row["cp_pf"], 8.8)
    check("cp_default", row["cp_default"], False)
    check("rms", row["fit_rms"], 0.0015)
    check("fresh", row["fresh"], True)
    check("ota", row["ota_ok"], True)
    check("valid", row["moisture_valid"], True)
    check("open", row["rsoil_open"], False)
    check("v262148.die", row["die_c"], None)

    # The 26-byte packet: die temperature present, negative, and flagged absent.
    common = (10, 0x012345, 3550, 3814, FLAG_MSV4 | FLAG_TEMP_OK, 107, 6710, 88, 15)
    check("die", decode(_encode(*common, die_q4=126, flags2=FLAG2_DIE_TEMP_OK))["die_c"], 31.5)
    check("die.negative", decode(_encode(*common, die_q4=-22, flags2=FLAG2_DIE_TEMP_OK))["die_c"], -5.5)
    check("die.absent", decode(_encode(*common, die_q4=126, flags2=0))["die_c"], None)
    check("die.keeps.tip", decode(_encode(*common, die_q4=126, flags2=FLAG2_DIE_TEMP_OK))["tip_c"], 26.75)

    # Layout B, board 1 in air as the console measured it: open, Cd 13.01 pF, residual 0.0229.
    air = decode(_encode(10, 1, RSOIL_DECIOHM_MAX, 3816, FLAG_MSV4 | FLAG_TEMP_OK, 93, 0, None, 229,
                         die_q4=94, flags2=FLAG2_DIE_TEMP_OK, cd_centi=1301))
    check("b.cd", air["cd_pf"], 13.01)
    check("b.rms", air["fit_rms"], 0.0229)
    check("b.open", air["rsoil_open"], True)
    check("b.rsoil", air["rsoil_ohm"], 400000.0)
    check("b.cp.gone", air["cp_pf"], None)
    check("b.die", air["die_c"], 23.5)
    check("b.tip", air["tip_c"], 23.25)
    wet = decode(_encode(10, 2, 3550, 3814, FLAG_MSV4 | FLAG_TEMP_OK, 107, 6710, None, 255,
                         die_q4=94, flags2=FLAG2_DIE_TEMP_OK, cd_centi=65535))
    check("b.wet.rsoil", wet["rsoil_ohm"], 355.0)
    check("b.wet.cm", wet["cm_pf"], 671.0)
    check("b.wet.cd", wet["cd_pf"], 655.35)
    check("b.wet.rms", wet["fit_rms"], 0.0255)
    # Short non-connectable bursts are marked; every older packet reads as connectable.
    burst = decode(_encode(10, 3, RSOIL_DECIOHM_MAX, 3820, FLAG_MSV4 | FLAG_TEMP_OK, 93, 0, None, 229,
                           die_q4=94, flags2=FLAG2_DIE_TEMP_OK | FLAG2_SHORT_BURST, cd_centi=1301))
    check("burst", burst["connectable"], False)
    check("burst.keeps.cd", burst["cd_pf"], 13.01)
    check("burst.keeps.die", burst["die_c"], 23.5)
    check("window", air["connectable"], True)
    check("v262148.connectable", row["connectable"], True)
    # The DC/DC readback is its own bit: set only when sent, and it disturbs nothing beside it.
    dcdc = decode(_encode(10, 4, RSOIL_DECIOHM_MAX, 3820, FLAG_MSV4 | FLAG_TEMP_OK, 93, 0, None, 229,
                          die_q4=94, flags2=FLAG2_DIE_TEMP_OK | FLAG2_SHORT_BURST | FLAG2_DCDC_ON,
                          cd_centi=1301))
    check("dcdc.on", dcdc["dcdc"], True)
    check("dcdc.keeps.burst", dcdc["connectable"], False)
    check("dcdc.keeps.cd", dcdc["cd_pf"], 13.01)
    check("dcdc.keeps.die", dcdc["die_c"], 23.5)
    check("dcdc.off", burst["dcdc"], False)
    check("dcdc.off.window", air["dcdc"], False)
    check("v262148.dcdc", row["dcdc"], False)
    check("dcdc.mark", "DC/DC on" in describe(dcdc), True)
    check("dcdc.mark.off", "DC/DC off" in describe(burst), True)
    # The warm-fit bit: its own bit, only believed on a valid reading, older packets read "full".
    warm = decode(_encode(10, 5, 3550, 3814, FLAG_MSV4 | FLAG_TEMP_OK, 107, 6710, None, 30,
                          die_q4=94, flags2=FLAG2_DIE_TEMP_OK | FLAG2_DCDC_ON | FLAG2_FIT_WARM,
                          cd_centi=500))
    check("warm.on", warm["fit_warm"], True)
    check("warm.keeps.dcdc", warm["dcdc"], True)
    check("warm.keeps.rsoil", warm["rsoil_ohm"], 355.0)
    check("warm.keeps.cd", warm["cd_pf"], 5.0)
    check("warm.keeps.window", warm["connectable"], True)
    check("warm.off", dcdc["fit_warm"], False)
    check("warm.v262148", row["fit_warm"], False)
    check("warm.mark", "warm fit" in describe(warm), True)
    check("warm.mark.full", "full fit" in describe(dcdc), True)
    burning = decode(_encode(10, 7, RSOIL_DECIOHM_MAX, 3790, FLAG_MSV4 | FLAG_TEMP_OK, 93, 0, None, 229,
                             die_q4=94, flags2=FLAG2_DIE_TEMP_OK | FLAG2_SHORT_BURST | FLAG2_BURN,
                             cd_centi=1301))
    check("burn.on", burning["burn"], True)
    check("burn.keeps.dcdc", burning["dcdc"], False)
    check("burn.keeps.battery", burning["battery_mv"], 3790)
    check("burn.keeps.cd", burning["cd_pf"], 13.01)
    check("burn.mark", "BURNING" in describe(burning), True)
    check("burn.off", warm["burn"], False)
    check("burn.off.mark", "BURNING" in describe(warm), False)
    check("burn.v262148", row["burn"], False)
    # Cp not yet calibrated: its own bit, nothing beside it moves, older packets read calibrated.
    uncal = decode(_encode(10, 9, 132962, 3825, FLAG_MSV4 | FLAG_TEMP_OK, 106, 557, None, 151,
                           die_q4=119, flags2=FLAG2_DIE_TEMP_OK | FLAG2_CP_DEFAULT, cd_centi=429))
    check("cp.uncal.on", uncal["cp_uncalibrated"], True)
    check("cp.uncal.keeps.rsoil", uncal["rsoil_ohm"], 13296.2)
    check("cp.uncal.keeps.cd", uncal["cd_pf"], 4.29)
    check("cp.uncal.keeps.burn", uncal["burn"], False)
    check("cp.uncal.keeps.window", uncal["connectable"], True)
    check("cp.uncal.mark", "Cp NOT CALIBRATED" in describe(uncal), True)
    check("cp.uncal.off", air["cp_uncalibrated"], False)
    check("cp.uncal.off.mark", "Cp NOT CALIBRATED" in describe(air), False)
    check("cp.uncal.off.burn", burning["cp_uncalibrated"], False)
    check("cp.uncal.v262148", row["cp_uncalibrated"], False)
    # Battery saver in force: its own bit, nothing beside it moves, older packets read it clear.
    saving = decode(_encode(10, 31, 35290, 3690, FLAG_MSV4 | FLAG_TEMP_OK, 87, 1117, None, 132,
                            die_q4=101, flags2=FLAG2_DIE_TEMP_OK | FLAG2_SHORT_BURST | FLAG2_DCDC_ON | FLAG2_SAVER,
                            cd_centi=3232))
    check("saver.on", saving["saver"], True)
    check("saver.keeps.rsoil", saving["rsoil_ohm"], 3529.0)
    check("saver.keeps.cd", saving["cd_pf"], 32.32)
    check("saver.keeps.battery", saving["battery_mv"], 3690)
    check("saver.keeps.window", saving["connectable"], False)
    check("saver.keeps.cp", saving["cp_uncalibrated"], False)
    check("saver.mark", "BATTERY SAVER" in describe(saving), True)
    check("saver.off", uncal["saver"], False)
    check("saver.off.mark", "BATTERY SAVER" in describe(uncal), False)
    check("saver.v262148", row["saver"], False)
    stale = decode(_encode(10, 6, 0, 3700, FLAG_MSV4 | FLAG_INVALID, 0, 0, None, 0,
                           die_q4=94, flags2=FLAG2_FIT_WARM, cd_centi=0))
    check("warm.invalid", stale["fit_warm"], False)
    check("warm.invalid.mark", "fit" in describe(stale), False)

    # Layout A packets never carried Cd.
    check("a.cd", decode(_encode(*common, die_q4=126, flags2=FLAG2_DIE_TEMP_OK))["cd_pf"], None)
    check("a.cp", decode(_encode(*common, die_q4=126, flags2=FLAG2_DIE_TEMP_OK))["cp_pf"], 8.8)

    # Air: saturated Rsoil, default Cp, negative tip temperature, repeated reading, OTA closed.
    row = decode(_encode(10, 7, RSOIL_DECIOHM_MAX, 3400, FLAG_MSV4 | FLAG_TEMP_OK, -21, 180, 120, 255))
    check("open.flag", row["rsoil_open"], True)
    check("open.rsoil25", row["rsoil25_ohm"], None)
    check("open.tip", row["tip_c"], -5.25)
    check("open.cp_default", row["cp_default"], True)
    check("open.fresh", row["fresh"], False)
    check("open.ota", row["ota_ok"], False)
    check("open.rms", row["fit_rms"], 0.0255)

    # A failed sweep: fields zeroed, bit5 set, battery still reported.
    row = decode(_encode(10, 8, 0, 3700, FLAG_MSV4 | FLAG_INVALID, 0, 0, 88, 0))
    check("invalid.valid", row["moisture_valid"], False)
    check("invalid.rsoil", row["rsoil_ohm"], None)
    check("invalid.cm", row["cm_pf"], None)
    check("invalid.tip", row["tip_c"], None)
    check("invalid.battery", row["battery_mv"], 3700)

    # Must not claim an MSV3 packet (bit7 clear, capless bit6 set) or a short or foreign one.
    check("msv3", decode(_encode(4, 9, 39_400_000, 3900, (1 << 6) | (1 << 2), 100, 0, 0, 0)), None)
    check("short", decode(_encode(10, 1, 1, 1, FLAG_MSV4, 0, 0, 0, 0)[:20]), None)
    check("magic", decode(b"MSV3" + bytes(17)), None)

    # The firmware's ceiling must stay under the receiver's 5,000,000-count MSV3 floor.
    check("ceiling", RSOIL_DECIOHM_MAX < 5_000_000, True)

    # The mask check's DIS text. Only the firmware's own format decodes; the rest passes through.
    check("mask.parse", parse_mask_check("A+0.3 B-0.1 mV"), {"a_mv": 0.3, "b_mv": -0.1})
    check("mask.big", parse_mask_check("A+3300.0 B+33.0 mV"), {"a_mv": 3300.0, "b_mv": 33.0})
    check("mask.unchecked", parse_mask_check("not checked"), None)
    check("mask.failed", parse_mask_check("read failed"), None)
    # The checked ADC calibration's DIS text, likewise.
    check("adc.parse", parse_adc_calibration("z+1 n1 r27 b0"),
          {"zero_lsb": 1, "tries": 1, "repeated_wakes": 27, "bad_wakes": 0})
    check("adc.negative", parse_adc_calibration("z-2 n1 r0 b0")["zero_lsb"], -2)
    check("adc.full", parse_adc_calibration("z+99 n3 r9999 b9999"),
          {"zero_lsb": 99, "tries": 3, "repeated_wakes": 9999, "bad_wakes": 9999})
    check("adc.unchecked", parse_adc_calibration("not checked"), None)
    check("adc.failed", parse_adc_calibration("read failed"), None)
    check("adc.loose", parse_adc_calibration("z+1 n1 r27 b0 extra"), None)
    check("adc.passthrough", describe_adc_calibration("not checked"), "not checked")
    check("adc.in", "zero +1 LSB (+1.8 mV on the battery reading, in)" in describe_adc_calibration("z+1 n1 r27 b0"), True)
    # Nine LSB is the step that was measured on board 1: 16 mV on the battery.
    check("adc.out", "zero +9 LSB (+15.8 mV on the battery reading, OUT)" in describe_adc_calibration("z+9 n3 r1 b1"), True)
    check("adc.rate", "27 of 1440 wakes" in describe_adc_calibration("z+1 n1 r27 b0", 1440), True)
    # 262163 judged the zero against nothing, 262164 onward against where a good one sits.
    check("adc.262163.low", "-6 LSB (-10.5 mV on the battery reading, OUT)" in describe_adc_calibration("z-6 n3 r5 b2", 6, 262163), True)
    check("adc.262163.high", "+4 LSB (+7.0 mV on the battery reading, in)" in describe_adc_calibration("z+4 n2 r12 b5", 19, 262163), True)
    check("adc.262165.low", "reading, in of the build's window around -5)" in describe_adc_calibration("z-7 n1 r0 b0", 6, 262165), True)
    check("adc.262165.high", "reading, OUT of the build's window around -5)" in describe_adc_calibration("z+4 n3 r1 b1", 19, 262165), True)
    check("adc.262165.edge", "OUT" in describe_adc_calibration("z+0 n3 r1 b1", 19, 262165), True)
    check("adc.262165.edge.in", "OUT" in describe_adc_calibration("z-1 n1 r1 b1", 19, 262165), False)
    # 262169 accepts both measured boards' good zeros (-3..-7 and about -11), but rejects the
    # alternate non-negative calibration population that creates the battery spikes.
    check("adc.262169.board1", "reading, in of the build's window around -8)" in describe_adc_calibration("z-5 n1 r0 b0", 6, 262169), True)
    check("adc.262169.board2", "reading, in of the build's window around -8)" in describe_adc_calibration("z-11 n1 r0 b0", 6, 262169), True)
    check("adc.262169.high", "reading, OUT of the build's window around -8)" in describe_adc_calibration("z+4 n2 r1 b0", 19, 262169), True)
    check("adc.262169.edge.low", "OUT" in describe_adc_calibration("z-16 n2 r1 b0", 19, 262169), True)
    check("adc.262169.edge.high", "OUT" in describe_adc_calibration("z+0 n2 r1 b0", 19, 262169), True)
    check("adc.262169.edge.low.in", "OUT" in describe_adc_calibration("z-15 n1 r0 b0", 19, 262169), False)
    check("adc.262169.edge.high.in", "OUT" in describe_adc_calibration("z-1 n1 r0 b0", 19, 262169), False)
    # 262196 judges a zero against the board's own level, which is a string of its own.
    check("adc.262196", "taken off the battery reading), 2 calibration(s)" in describe_adc_calibration("z-10 n2 r1 b0", 6, 262196), True)
    check("adc.262195", "OUT of the build's window" in describe_adc_calibration("z+0 n3 r5 b3", 6, 262195), True)
    pc = parse_phase_check("s12 64:0/0/0/0~2.1 24:3/3/0/3~4.5 6:1/0/1/0~9.9 L24p1+41.2")
    check("phase.sweeps", pc["sweeps"], 12)
    check("phase.freq", pc["freqs"][1], {"n": 24, "khz": 667, "flagged": 3, "cleared": 3, "stuck": 0,
                                         "inverted": 3, "worst_clean_mv": 4.5})
    check("phase.last", pc["last"], {"n": 24, "phase": 1, "error_mv": 41.2})
    check("phase.nolast", parse_phase_check("s0 64:0/0/0/0~0.0")["last"], None)
    check("phase.negative", parse_phase_check("s2 8:1/1/0/0~1.0 L8p5-37.0")["last"]["error_mv"], -37.0)
    check("phase.unsweep", parse_phase_check("no sweep yet"), None)
    check("phase.loose", parse_phase_check("s2 8:1/1/0~1.0"), None)
    check("phase.passthrough", describe_phase_check("no sweep yet"), "no sweep yet")
    check("phase.text", "1 still off" in describe_phase_check("s12 6:1/0/1/0~9.9"), True)
    check("level.parse", parse_adc_level("L-1.3 k7/12"), {"level_lsb": -1.3, "on_level": 7, "of": 12})
    check("level.zero", parse_adc_level("L+0.0 k12/12")["level_lsb"], 0.0)
    check("level.unlearned", parse_adc_level("not learned"), None)
    check("level.loose", parse_adc_level("L-1.3 k7/12 x"), None)
    check("level.passthrough", describe_adc_level("not learned"), "not learned")
    check("mask.negative", "wrong way" in describe_mask_check("A-3.5 B-3.5 mV", 1000.0), True)
    check("mask.negative.small", "within the switch" in describe_mask_check("A-1.8 B-0.9 mV", 1000.0), True)
    # 262165 counts the boot's checks after the reading; 262163's text has no count.
    check("mask.count", parse_mask_check("A-5.3 B-6.2 mV n2"), {"a_mv": -5.3, "b_mv": -6.2, "checks": 2})
    check("mask.count.mark", "check 2 of this boot" in describe_mask_check("A-5.3 B-6.2 mV n2", 1000.0), True)
    check("mask.count.absent", "of this boot" in describe_mask_check("A+0.3 B-0.1 mV", 1000.0), False)
    check("mask.count.loose", parse_mask_check("A+0.3 B-0.1 mV n"), None)
    # The calibration experiment's DIS text.
    check("exp.parse", parse_calibration_experiment("e5 0 6 2 4 w1440"), {"high": [5, 0, 6, 2, 4], "wakes": 1440})
    check("exp.unrun", parse_calibration_experiment("not run"), None)
    check("exp.timeout", parse_calibration_experiment("e5 T 6 2 4 w1440")["high"], [5, None, 6, 2, 4])
    check("exp.timeout.mark", "oversampled DID NOT FINISH" in describe_calibration_experiment("e5 T 6 2 4 w1440"), True)
    check("exp.loose", parse_calibration_experiment("e5 0 6 2 w1440"), None)
    check("exp.passthrough", describe_calibration_experiment("not run"), "not run")
    told = describe_calibration_experiment("e5 0 6 2 4 w1440")
    check("exp.names", all(name in told for name in CAL_EXPERIMENT_ARMS), True)
    check("exp.share", "as built 5 of 288" in told and "oversampled 0 of 288" in told, True)
    # 1442 wakes: ways 0 and 1 have had one more turn than the others.
    check("exp.uneven", "as built 1 of 289" in describe_calibration_experiment("e1 0 0 0 0 w1442")
          and "5 ms later 0 of 288" in describe_calibration_experiment("e1 0 0 0 0 w1442"), True)
    check("mask.passthrough", describe_mask_check("not checked"), "not checked")
    check("mask.floor", "within the switch" in describe_mask_check("A+0.3 B-0.1 mV", 1000.0), True)
    check("mask.floor.no.path", "DC path" in describe_mask_check("A+2.0 B-0.1 mV", 1000.0), False)
    # 33 mV across R15 at 3.3 V is 99 kohm, 3.3 mV is 999 kohm.
    check("mask.100k", "about 99 kohm" in describe_mask_check("A+33.0 B+0.0 mV", 1000.0), True)
    check("mask.1M", "about 999 kohm" in describe_mask_check("A+0.0 B+3.3 mV", 1000.0), True)
    # The final configuration, R15 5.6 kohm: the default, a 11.2 mV switch floor, the same 33 mV a 554 kohm path.
    check("mask.5k6.default", describe_mask_check("A+33.0 B+0.0 mV") == describe_mask_check("A+33.0 B+0.0 mV", 5600.0), True)
    check("mask.5k6.path", "about 554 kohm" in describe_mask_check("A+33.0 B+0.0 mV"), True)
    check("mask.5k6.floor", "within the switch" in describe_mask_check("A+3.5 B-3.5 mV"), True)

    # The scan-response sweep, encoded here from the sketch's layout comment, not from decode_sweep().
    def encode_sweep(sensor, counter, values):
        out = bytearray([SWEEP_LAYOUT, sensor, counter & 0xFF])
        for v in values:
            re, im = (max(-2048, min(2047, round(x * 2048))) & 0xFFF for x in (v.real, v.imag))
            out += bytes([re & 0xFF, (re >> 8) | ((im & 0x0F) << 4), im >> 4])
        return bytes(out)

    # Board 2 in soil and salt water as the console measured them, plus both saturations.
    values = [0.8424 - 0.3624j, 0.0457 + 0.1967j, -0.0004 + 0.0001j, 1.5 - 1.5j,
              -1.0 + 0.99951171875j, 0.25 - 0.125j, -0.5 + 0.5j, 0.0 + 0.0j]
    sweep = decode_sweep(encode_sweep(11, 0x0123AB, values))
    check("sweep.len", len(encode_sweep(11, 0x0123AB, values)), SWEEP_LEN)
    check("sweep.sensor", sweep["sensor"], 11)
    check("sweep.counter_lo", sweep["counter_lo"], 0xAB)
    want = [complex(max(-2048, min(2047, round(v.real * 2048))) / 2048,
                    max(-2048, min(2047, round(v.imag * 2048))) / 2048) for v in values]
    check("sweep.points", sweep["h"], want)
    check("sweep.quantum", max(abs(a - b) for a, b in zip(sweep["h"][:3], values[:3])) <= 0.5 / 2048 * 2 ** 0.5, True)
    check("sweep.saturate", sweep["h"][3], complex(2047 / 2048, -1.0))
    check("sweep.short", decode_sweep(encode_sweep(11, 1, values)[:-1]), None)
    check("sweep.layout", decode_sweep(b"\x02" + encode_sweep(11, 1, values)[1:]), None)

    for line in failures:
        print("FAIL", line)
    print(f"self-test: {'FAILED' if failures else 'passed'} ({len(failures)} failure(s))")
    return 1 if failures else 0


# -------------------------------------------------------------------------------------- scan --
def progressed(seen: dict[int, list[int]]) -> list[int]:
    """Sensors that showed at least two counters, every one higher than the last."""
    return [s for s, c in seen.items() if len(c) >= 2 and c == sorted(c)]


async def scan(seconds: float, sensor: int | None, csv_path: Path | None,
               sweep_csv: Path | None = None, stop_on_progress: bool = False) -> dict[int, list[int]]:
    from bleak import BleakScanner

    seen: dict[int, list[int]] = {}
    candidates: dict[tuple[str, int], int] = {}
    addresses: dict[int, str] = {}
    writer = handle = None
    if csv_path:
        csv_path.parent.mkdir(parents=True, exist_ok=True)
        new_file = not csv_path.exists()
        handle = csv_path.open("a", newline="", encoding="utf-8")
        writer = csv.DictWriter(handle, fieldnames=CSV_FIELDS)
        if new_file:
            writer.writeheader()
    sweep_writer = sweep_handle = None
    if sweep_csv:
        sweep_csv.parent.mkdir(parents=True, exist_ok=True)
        new_file = not sweep_csv.exists()
        sweep_handle = sweep_csv.open("a", newline="", encoding="utf-8")
        sweep_writer = csv.DictWriter(sweep_handle, fieldnames=SWEEP_CSV_FIELDS)
        if new_file:
            sweep_writer.writeheader()
    sweeps_seen: set[tuple] = set()

    def sweep_callback(device, advertisement):
        data = advertisement.service_data.get(SWEEP_UUID)
        sw = decode_sweep(bytes(data)) if data else None
        if sw is None or (sensor is not None and sw["sensor"] != sensor):
            return
        key = (device.address, sw["counter_lo"], tuple(sw["h"]))
        if key in sweeps_seen:
            return
        sweeps_seen.add(key)
        # The full counter is the latest advertisement's whose low byte matches: the same wake.
        counter = next((c for c in reversed(seen.get(sw["sensor"], [])) if c & 0xFF == sw["counter_lo"]), None)
        now = datetime.now().astimezone().isoformat(timespec="seconds")
        mags = " ".join(f"{abs(h):.4f}" for h in sw["h"])
        print(f"{now} {device.address} sweep sensor {sw['sensor']} #{counter if counter is not None else '?'} "
              f"(low byte {sw['counter_lo']}) |H| {mags}", flush=True)
        if sweep_writer:
            row = {"time": now, "address": device.address, "rssi": advertisement.rssi, "sensor": sw["sensor"],
                   "counter_lo": sw["counter_lo"], "counter": counter if counter is not None else ""}
            for i, h in enumerate(sw["h"]):
                row[f"re{i}"], row[f"im{i}"] = h.real, h.imag
            sweep_writer.writerow(row)
            sweep_handle.flush()

    def callback(device, advertisement):
        try:
            main_callback(device, advertisement)
        finally:
            sweep_callback(device, advertisement)

    def main_callback(device, advertisement):
        payload = advertisement.manufacturer_data.get(COMPANY_ID)
        row = decode(bytes(payload)) if payload else None
        if row is None or (sensor is not None and row["sensor"] != sensor):
            return
        # Windows can deliver the previous window's cached payload once. Require a repeat
        # from the same address before accepting a counter as an observed wake.
        key = (device.address.upper(), row["sensor"])
        if candidates.get(key) != row["counter"]:
            candidates[key] = row["counter"]
            return
        previous_address = addresses.setdefault(row["sensor"], key[0])
        if previous_address != key[0]:
            return
        counters = seen.setdefault(row["sensor"], [])
        if row["counter"] in counters:
            return  # one advertising window repeats the same frame many times
        counters.append(row["counter"])
        now = datetime.now().astimezone().isoformat(timespec="seconds")
        name = advertisement.local_name or device.name or "?"
        print(f"{now} {device.address} {name} rssi {advertisement.rssi} | {describe(row)}",
              flush=True)
        if writer:
            writer.writerow({"time": now, "rssi": advertisement.rssi, **row})
            handle.flush()

    scanner = BleakScanner(callback)
    await scanner.start()
    try:
        end = time.monotonic() + seconds if seconds > 0 else None
        while end is None or time.monotonic() < end:
            await asyncio.sleep(1.0 if end is None else min(1.0, max(0.0, end - time.monotonic())))
            if stop_on_progress and progressed(seen):
                await asyncio.sleep(3.0)  # the same wake's sweep arrives in a scan response
                break
    finally:
        await scanner.stop()
        if handle:
            handle.close()
        if sweep_handle:
            sweep_handle.close()
    return seen


DIS_FIRMWARE_REVISION_UUID = "00002a26-0000-1000-8000-00805f9b34fb"
DIS_SOFTWARE_REVISION_UUID = "00002a28-0000-1000-8000-00805f9b34fb"
DIS_HARDWARE_REVISION_UUID = "00002a27-0000-1000-8000-00805f9b34fb"
# The GATT "String" characteristic, which application 262162 onward puts in DIS for its mask
# check; see checkMask() in the sketch. The text is an ABI with parse_mask_check().
MASK_CHECK_UUID = "00002a3d-0000-1000-8000-00805f9b34fb"
MASK_DRIVE_MV = 3300.0   # nominal 3V3 rail; the probe does not send what DRV read
# Not a pass mark. The switch's own leakage may change by up to 2 uA between open and closed
# (FSUSB42 IOZ). Convert this current to a voltage using the fitted R15.


def parse_mask_check(text: str):
    """Decode "A+0.3 B-0.1 mV" into the DC drop per plate; None for anything else.

    Each number is how far SENSE fell below DRV with that plate hot, less the same reading with
    both plates floating. A whole mask passes no DC, so it reads the instrument's own floor.
    """
    match = re.fullmatch(r"A([+-]\d+\.\d) B([+-]\d+\.\d) mV(?: n(\d+))?", text)
    if not match:
        return None
    drops = {"a_mv": float(match.group(1)), "b_mv": float(match.group(2))}
    if match.group(3) is not None:
        drops["checks"] = int(match.group(3))   # 262165 onward: this boot's checks so far
    return drops


# The outcome of the probe's checked ADC offset calibration, application 262163 onward; see
# saadcCalibrateChecked() in the sketch. A characteristic of the sketch's own in DIS, and its
# text is an ABI with parse_adc_calibration().
ADC_CAL_UUID = "4d535634-adc0-4e52-a001-000000000001"
ADC_ZERO_MAX_LSB = 8     # SAADC_ZERO_MAX_LSB in applications 262169 to 262195
# Accepts the measured board-1 and board-2 populations, -15..-1.
ADC_ZERO_CENTRE_LSB = -8
ADC_ZERO_MAX_LSB_OLD = 5
ADC_ZERO_CENTRE_LSB_OLD = -5
# Where a good calibration leaves the zero, and so what "out" is measured from. Application
# 262163 judged against nothing; 262165..262168 used board 1's -5 +/-5 LSB window; 262169 widens
# it to -8 +/-8 after board 2 established that a good zero can sit around -11 LSB.
ADC_ZERO_CENTRED_FROM_VERSION = 262165
ADC_ZERO_SHARED_FROM_VERSION = 262169
# 262196 has no window: each boot learns its board's level (ADC_LEVEL_UUID below) and subtracts the
# zero. r counts the wakes whose first calibration was off that level, b those that ended off it.
ADC_ZERO_LEARNED_FROM_VERSION = 262196
ADC_LSB_MV = 3600.0 / 4096.0


def parse_adc_calibration(text: str):
    """Decode "z+1 n1 r27 b0"; None for anything else.

    z is the ADC's reading of a grounded input, in LSB, after the calibration this wake is using;
    n how many calibrations that took; r the wakes of this boot that needed more than one; b the
    wakes whose last calibration still read a zero that far out.
    """
    match = re.fullmatch(r"z([+-]\d+) n(\d) r(\d+) b(\d+)", text)
    if not match:
        return None
    return {"zero_lsb": int(match.group(1)), "tries": int(match.group(2)),
            "repeated_wakes": int(match.group(3)), "bad_wakes": int(match.group(4))}


def describe_adc_calibration(text: str, wakes: int | None = None, version: int | None = None) -> str:
    cal = parse_adc_calibration(text)
    if cal is None:
        return text
    zero = cal["zero_lsb"]
    if version is not None and version >= ADC_ZERO_LEARNED_FROM_VERSION:
        of = f" of {wakes}" if wakes else ""
        return (f"zero {zero:+d} LSB ({zero * ADC_LSB_MV * 2:+.1f} mV, taken off the battery reading), "
                f"{cal['tries']} calibration(s) this wake; this boot {cal['repeated_wakes']}{of} wakes "
                f"needed more than one and {cal['bad_wakes']} ended off the learned level")
    if version is not None and version >= ADC_ZERO_SHARED_FROM_VERSION:
        centre, radius = ADC_ZERO_CENTRE_LSB, ADC_ZERO_MAX_LSB
    elif version is not None and version >= ADC_ZERO_CENTRED_FROM_VERSION:
        centre, radius = ADC_ZERO_CENTRE_LSB_OLD, ADC_ZERO_MAX_LSB_OLD
    else:
        centre, radius = 0, ADC_ZERO_MAX_LSB_OLD
    state = "in" if abs(zero - centre) < radius else "OUT"
    if centre:
        state += f" of the build's window around {centre:+d}"
    of = f" of {wakes}" if wakes else ""
    return (f"zero {zero:+d} LSB ({zero * ADC_LSB_MV * 2:+.1f} mV on the battery reading, {state}), "
            f"{cal['tries']} calibration(s) this wake; this boot {cal['repeated_wakes']}{of} wakes "
            f"needed more than one and {cal['bad_wakes']} ended out")


def describe_mask_check(text: str, rs_ohms: float = 5600.0) -> str:
    drops = parse_mask_check(text)
    if drops is None:
        return text
    switch_floor_mv = rs_ohms * 0.002  # 2 uA switch leakage, converted to mV
    parts = []
    for plate, mv in (("A", drops["a_mv"]), ("B", drops["b_mv"])):
        if abs(mv) <= switch_floor_mv:
            parts.append(f"{plate} {mv:+.1f} mV (within the switch's own {switch_floor_mv:g} mV)")
        elif mv < 0:
            # A leak can only pull SENSE down. Board 1 read as low as -3.5 mV on 2026-10-11.
            parts.append(f"{plate} {mv:+.1f} mV (the wrong way for a DC path: the reading's own scatter)")
        else:
            ohm = rs_ohms * (MASK_DRIVE_MV - mv) / mv
            parts.append(f"{plate} {mv:+.1f} mV (a DC path of about {ohm / 1000.0:,.0f} kohm)")
    if "checks" in drops:
        parts.append(f"check {drops['checks']} of this boot (one a day)")
    return "; ".join(parts)


# The calibration experiment of application 262165; see saadcCalibrateArm() in the sketch. Each
# wake's first calibration is taken one of five ways in rotation, and the text counts the wakes
# on which it landed high, per way, then the wakes so far. T in place of a count: that way's
# calibration once failed to finish and it is no longer tried. An ABI with that function.
CAL_EXPERIMENT_UUID = "4d535634-adc0-4e52-a001-000000000002"
CAL_EXPERIMENT_ARMS = ("as built", "oversampled", "5 ms later", "DC/DC off", "on the crystal")


def parse_calibration_experiment(text: str):
    """Decode "e5 0 6 2 4 w1440"; None for anything else."""
    match = re.fullmatch(r"e(\d+|T) (\d+|T) (\d+|T) (\d+|T) (\d+|T) w(\d+)", text)
    if not match:
        return None
    return {"high": [None if match.group(i) == "T" else int(match.group(i)) for i in range(1, 6)],
            "wakes": int(match.group(6))}


def describe_calibration_experiment(text: str) -> str:
    counts = parse_calibration_experiment(text)
    if counts is None:
        return text
    arms = len(CAL_EXPERIMENT_ARMS)
    # Way i has had the wakes numbered i, i + 5, i + 10, ... of the boot.
    turns = [(counts["wakes"] - i + arms - 1) // arms for i in range(arms)]
    return "first calibration landed high: " + ", ".join(
        f"{name} DID NOT FINISH (no longer tried)" if high is None else f"{name} {high} of {turn}"
        for name, high, turn in zip(CAL_EXPERIMENT_ARMS, counts["high"], turns))


# The zero this boot learned (application 262196 onward), in the experiment's place; see AdcZero.h.
ADC_LEVEL_UUID = "4d535634-adc0-4e52-a001-000000000003"


def parse_adc_level(text: str):
    """Decode "L-1.3 k7/12": the level in LSB, and how many of the boot's calibrations were on it."""
    match = re.fullmatch(r"L([+-]\d+\.\d) k(\d+)/(\d+)", text)
    if not match:
        return None
    return {"level_lsb": float(match.group(1)), "on_level": int(match.group(2)), "of": int(match.group(3))}


def describe_adc_level(text: str) -> str:
    level = parse_adc_level(text)
    if level is None:
        return text
    return (f"{level['level_lsb']:+.1f} LSB, where {level['on_level']} of {level['of']} "
            "calibrations landed when it was learned")


WATER_STATUS_UUID = "4d535634-adc0-4e52-a001-000000000011"

# The phase pair check's text, -PhaseCheck builds only (application 262203 on board 5 first):
# "s<sweeps> <N>:<flagged>/<cleared>/<stuck>/<inverted>~<worst clean mV> ... [L<N>p<phase><err mV>]".
# An ABI with publishPhase() in MSV4_Moisture_BLE_Sleep.ino.
PHASE_CHECK_UUID = "4d535634-adc0-4e52-a001-000000000021"
_PHASE_FREQ = re.compile(r"(\d+):(\d+)/(\d+)/(\d+)/(\d+)~(-?\d+(?:\.\d+)?)")
_PHASE_LAST = re.compile(r"L(\d+)p(\d+)([+-]\d+(?:\.\d+)?)")


def parse_phase_check(text: str) -> dict | None:
    parts = text.strip().split()
    if not parts or not re.fullmatch(r"s\d+", parts[0]):
        return None
    out = {"sweeps": int(parts[0][1:]), "freqs": [], "last": None}
    for part in parts[1:]:
        m = _PHASE_FREQ.fullmatch(part)
        if m:
            n, fl, cl, st, inv = (int(m.group(i)) for i in range(1, 6))
            out["freqs"].append({"n": n, "khz": round(16000 / n), "flagged": fl, "cleared": cl,
                                 "stuck": st, "inverted": inv, "worst_clean_mv": float(m.group(6))})
            continue
        m = _PHASE_LAST.fullmatch(part)
        if m and out["last"] is None:
            out["last"] = {"n": int(m.group(1)), "phase": int(m.group(2)), "error_mv": float(m.group(3))}
            continue
        return None
    return out


def describe_phase_check(text: str) -> str:
    parsed = parse_phase_check(text)
    if parsed is None:
        return text
    lines = [f"{parsed['sweeps']} sweeps this boot (two orientations per measurement)"]
    for f in parsed["freqs"]:
        lines.append(f"  {f['khz']:>5} kHz (N={f['n']}): {f['flagged']} pairs off, {f['cleared']} cleared by a "
                     f"re-read, {f['stuck']} still off, {f['inverted']} looked inverted; clean pairs within "
                     f"{f['worst_clean_mv']:.1f} mV")
    if parsed["last"]:
        last = parsed["last"]
        lines.append(f"  last bad reading: {round(16000 / last['n'])} kHz phase {last['phase']}, "
                     f"{last['error_mv']:+.1f} mV on SENSE")
    return "\n".join(lines)


async def read_build(address: str, timeout: float, rs_ohms: float = 5600.0) -> int:
    """Connect during the probe's next advertising window and read what it says it is running.

    The probe drops an idle central after 30 s, so this connects, reads two strings and leaves.
    """
    from bleak import BleakClient, BleakScanner

    print(f"Waiting up to {timeout:.0f}s for a connectable advertisement from {address}...", flush=True)
    found = asyncio.get_running_loop().create_future()
    wanted = address.upper()
    candidate = None

    def callback(device, advertisement):
        nonlocal candidate
        if device.address.upper() != wanted or found.done():
            return
        payload = bytes(advertisement.manufacturer_data.get(COMPANY_ID, b""))
        row = decode(payload) if payload else None
        if row is not None and not row["connectable"]:
            candidate = None
            return  # a short burst: nothing can connect on this wake
        # The first event of a window can still carry the previous wake's payload (measured on
        # Windows, 2026-10-06), so a production packet must repeat before it is believed.
        if row is not None and candidate != row["counter"]:
            candidate = row["counter"]
            return
        found.set_result(device)

    scanner = BleakScanner(callback)
    await scanner.start()
    try:
        device = await asyncio.wait_for(found, timeout=timeout)
    except asyncio.TimeoutError:
        device = None
    finally:
        await scanner.stop()
    if device is None:
        print("No connectable advertisement seen.")
        return 1
    await asyncio.sleep(1.0)  # let the scanner wind down before opening GATT
    async with BleakClient(device, timeout=20.0) as client:
        # The hardware revision string is where application 262152 onward reports its boot-time
        # Cp calibration ("Cp 8.76 pF", with " default" if the calibration fell back to 12 pF).
        version = None
        identity_missing = []
        for label, uuid in (("firmware revision", DIS_FIRMWARE_REVISION_UUID),
                            ("software revision", DIS_SOFTWARE_REVISION_UUID),
                            ("hardware revision", DIS_HARDWARE_REVISION_UUID)):
            try:
                value = bytes(await client.read_gatt_char(uuid)).split(b"\x00")[0].decode("utf-8", "replace")
                readable = True
            except Exception as error:  # noqa: BLE001
                value = f"unreadable ({type(error).__name__})"
                readable = False
            print(f"{label}: {value}", flush=True)
            if uuid == DIS_SOFTWARE_REVISION_UUID and value.isdigit():
                version = int(value)
            # 2026-12-08: the firmware and software revisions ARE the post-OTA identity proof. This
            # used to exit 0 with both "unreadable", so a script checking the exit code accepted an
            # unverified build. The hardware revision and everything below stay best-effort.
            if uuid == DIS_FIRMWARE_REVISION_UUID and not (readable and value.strip()):
                identity_missing.append(label)
            if uuid == DIS_SOFTWARE_REVISION_UUID and version is None:
                identity_missing.append(label if not readable else label + " (not a version number)")
        # Absent before application 262162, and "not checked" until a measurement wake has run.
        try:
            mask = bytes(await client.read_gatt_char(MASK_CHECK_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"mask check: {describe_mask_check(mask, rs_ohms)}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"mask check: not offered by this build ({type(error).__name__})", flush=True)
        # Absent before application 262163, and "not checked" until the first wake has calibrated.
        try:
            cal = bytes(await client.read_gatt_char(ADC_CAL_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"ADC calibration: {describe_adc_calibration(cal, candidate, version)}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"ADC calibration: not offered by this build ({type(error).__name__})", flush=True)
        # Application 262196 onward.
        try:
            level = bytes(await client.read_gatt_char(ADC_LEVEL_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"ADC zero learned: {describe_adc_level(level)}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"ADC zero learned: not offered by this build ({type(error).__name__})", flush=True)
        # Only in applications 262165 to 262195.
        try:
            exp = bytes(await client.read_gatt_char(CAL_EXPERIMENT_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"calibration experiment: {describe_calibration_experiment(exp)}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"calibration experiment: not offered by this build ({type(error).__name__})", flush=True)
        # Only in images built with -WaterBlink: wakes the last WATER NOW is still believed for, and
        # how many listens did and did not hear the receiver this boot.
        try:
            water = bytes(await client.read_gatt_char(WATER_STATUS_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"water blink: {water}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"water blink: not offered by this build ({type(error).__name__})", flush=True)
        # Only in images built with -PhaseCheck.
        try:
            phase = bytes(await client.read_gatt_char(PHASE_CHECK_UUID)).split(b"\x00")[0].decode("utf-8", "replace")
            print(f"phase pair check: {describe_phase_check(phase)}", flush=True)
            print(f"phase pair check raw: {phase}", flush=True)
        except Exception as error:  # noqa: BLE001
            print(f"phase pair check: not offered by this build ({type(error).__name__})", flush=True)
    if identity_missing:
        print("IDENTITY NOT PROVEN: " + ", ".join(identity_missing)
              + ". Do not record this build as installed.", flush=True)
        return 2
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--self-test", action="store_true",
                        help="Decode synthetic packets and exit; no radio")
    parser.add_argument("--seconds", type=float,
                        help="Scan duration (default 150; 0 = until Ctrl+C), or build-read timeout (default 3700)")
    parser.add_argument("--rs-ohms", type=float, default=5600.0,
                        help="Fitted R15 for mask diagnostics with --read-build (default 5600: every "
                             "MSV4 board since 2026-11-21)")
    parser.add_argument("--sensor", type=int, help="Only report this sensor ID")
    parser.add_argument("--require-progress", action="store_true",
                        help="Exit 1 unless at least two advancing counters were seen")
    parser.add_argument("--stop-on-progress", action="store_true",
                        help="With --sensor: end the scan as soon as --require-progress would pass, "
                             "instead of listening for the whole of --seconds")
    parser.add_argument("--csv", type=Path, help="Append one row per new advertisement")
    parser.add_argument("--sweep-csv", type=Path,
                        help="Append one row per raw sweep heard in a scan response (262172 onward)")
    parser.add_argument("--read-build", metavar="ADDRESS",
                        help="Connect to this address and read its DIS build strings, then exit")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if args.read_build:
        if args.rs_ohms <= 0:
            parser.error("--rs-ohms must be the fitted R15 value in ohms")
        return asyncio.run(read_build(args.read_build, args.seconds or 3700.0, args.rs_ohms))
    try:
        seconds = 150.0 if args.seconds is None else args.seconds
        seen = asyncio.run(scan(seconds, args.sensor, args.csv, args.sweep_csv,
                                args.stop_on_progress and args.sensor is not None))
    except KeyboardInterrupt:
        return 130
    if not seen:
        print("No MSV4 production advertisement seen.")
        return 1
    if args.require_progress:
        advanced = progressed(seen)
        if not advanced:
            print("No sensor showed two advancing counters.")
            return 1
        print(f"Progress confirmed for sensor(s) {advanced}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
