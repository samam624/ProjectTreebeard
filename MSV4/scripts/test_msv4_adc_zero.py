#!/usr/bin/env python3
"""Host test of the learned ADC zero (application 262196 onward).

Compiles the shipped AdcZero.h with g++ (C:/msys64/ucrt64/bin, or $CXX) and runs
msv4_adc_zero_host_test.cpp against synthetic boards, then checks as source text how the sketch uses
it. Whether a real converter behaves like those boards is for a bench trial, not for this.

Run:  python MSV4/scripts/test_msv4_adc_zero.py
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKETCH = HERE.parent / "arduino/MSV4_Moisture_BLE_Sleep/MSV4_Moisture_BLE_Sleep.ino"
MSYS = Path("C:/msys64/ucrt64/bin")


def body(source: str, signature: str) -> str:
    if source.count(signature) != 1:
        raise SystemExit(f"expected one {signature!r}")
    return source.split(signature, 1)[1].split("\n}", 1)[0]


def main() -> int:
    cxx = os.environ.get("CXX") or (str(MSYS / "g++.exe") if (MSYS / "g++.exe").exists() else "g++")
    env = {**os.environ, "PATH": f"{MSYS}{os.pathsep}{os.environ.get('PATH', '')}"}
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work) / "adc_zero.exe"
        subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-o", str(exe),
                        str(HERE / "msv4_adc_zero_host_test.cpp")], check=True, env=env)
        subprocess.run([str(exe)], check=True, env=env)

    source = SKETCH.read_text(encoding="utf-8").replace("\r\n", "\n")
    code_only = "\n".join(line.split("//")[0] for line in source.splitlines())
    for name in ("static bool measureVbatMv(float& vbatMv)\n{", "static bool measureTemp(float& tempC)\n{"):
        code = body(source, name)
        if "saadcReadTrueMv(" not in code or "readAinMv(" in code or "saadcReadMv(" in code:
            raise SystemExit(f"{name.split('(')[0]} must read through saadcReadTrueMv() only")
    # One zero per wake, on all three readings; the moisture front end is left as it was.
    if code_only.count("saadcReadTrueMv(") != 4:   # its definition and three readings
        raise SystemExit("only the battery, the tip and VDD are corrected")
    checked = body(source, "static void saadcCalibrateChecked()\n{")
    order = [checked.find(p) for p in ("pinOutput(PIN_VBAT_DIV_EN, false);", "saadcLearnZero();",
                                       "g_adcOffsetLsb = adc_zero::offsetLsb(", "adc_zero::follow(")]
    if -1 in order or order != sorted(order):
        raise SystemExit("saadcCalibrateChecked(): divider off, learn, correct this wake, then follow")
    print("source checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
