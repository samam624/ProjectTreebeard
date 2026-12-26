#!/usr/bin/env python3
"""Host test of the WATER NOW blink: the probe's reader and rule, and the receiver's writer.

Compiles the two shipped headers with g++ (C:/msys64/ucrt64/bin, or $CXX) and runs
msv4_water_blink_host_test.cpp, then checks as source text the parts of the sketches that only run
on hardware. It says nothing about the radio: whether a probe hears the receiver is a bench trial.

Run:  python MSV4/tests/test_msv4_water_blink.py
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MSYS = Path("C:/msys64/ucrt64/bin")


def text(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


def ordered(source: str, where: str, *parts: str) -> None:
    at = 0
    for part in parts:
        found = source.find(part, at)
        if found < 0:
            raise SystemExit(f"{where}: missing or out of order: {part!r}")
        at = found + len(part)


def main() -> int:
    cxx = os.environ.get("CXX") or (str(MSYS / "g++.exe") if (MSYS / "g++.exe").exists() else "g++")
    env = {**os.environ, "PATH": f"{MSYS}{os.pathsep}{os.environ.get('PATH', '')}"}
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work) / "water.exe"
        subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-o", str(exe),
                        str(HERE / "msv4_water_blink_host_test.cpp")], check=True, env=env)
        subprocess.run([str(exe)], check=True, env=env)

    probe = text("MSV4/arduino/MSV4_Moisture_BLE_Sleep/MSV4_Moisture_BLE_Sleep.ino")
    feature = probe.split("#ifdef MSV4_WATER_BLINK\nstatic_assert", 1)[1].split("#else\nstatic void waterBegin", 1)[0]
    code = "\n".join(line.split("//")[0] for line in feature.splitlines())
    for banned in ("filterMSD", "filterUuid", "filterService", "parseReportByType"):
        if banned in code:
            raise SystemExit(f"{banned} uses Bluefruit's unchecked advertisement parser")
    ordered(code, "waterListen", "gpregret_set(1, WATER_LISTENING_MARK)", "g_waterListening = true;",
            "Bluefruit.Scanner.start(0)", "g_waterListening = false;", "Bluefruit.Scanner.stop();",
            "Bluefruit.Scanner.stop();", "sd_power_gpregret_clr(1, 0xFF);")
    ordered(code, "waterScanCallback", "parseAdvertisement(", "if (g_waterListening) Bluefruit.Scanner.resume();")
    ordered(code, "waterService", "if (g_wakesSinceBoot <= 1) return;", "wantsToListen(", "shouldBlink(")
    ordered(code, "sleepToNextWake", "static void sleepToNextWake", "g_waterBlinkSleep = false;", "groupFits(",
            "ledWrite(false);", "sleepFeeding(gone < ms")
    ordered(probe.split("void setup()", 1)[1], "setup", "bledfu.begin()", "waterBegin();")
    ordered(probe.split("void loop()", 1)[1], "loop", "runAdvertisingWindow();", "bootGuardNoteHealthyAdvert();",
            "if (longWindow) waterService(vbatOk, vbatMv);", "sleepToNextWake(")

    receiver = text("DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/Treebeard_ESP32_Display_Runtime.ino")
    beacons = text("DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/Beacons.h")
    answer = beacons.split("bool waterNowAnswer(", 1)[1].split("\n}", 1)[0]
    ordered(answer, "waterNowAnswer", "!reading.msv4", "moistureStale(&reading)", "!learned.ready", "!learned.region",
            "waterVerdict(learned.verdict, reading.moisture,", "!= WaterVerdict::Ok")
    ordered(receiver.split("void loop()", 1)[1], "receiver loop", "serviceBenchCommandBroadcast();",
            "serviceRssiBeacon();", "serviceWaterBeacon(now);")
    print("source checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
