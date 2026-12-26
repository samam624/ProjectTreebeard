#!/usr/bin/env python3
"""The sweep that MSV4/research assumes is the one the probe runs: series resistor, clock and frequencies.

Reads both files as text, so it needs no packages.   Run: python MSV4/tests/test_msv4_sweep_constants.py
"""
import re
import unittest
from pathlib import Path

MSV4 = Path(__file__).resolve().parents[1]
SCRIPT = (MSV4 / "research/common/msv4_experimental_moisture.py").read_text(encoding="utf-8")
SKETCH = (MSV4 / "arduino/MSV4_Moisture_BLE_Sleep/MSV4_Moisture_BLE_Sleep.ino").read_text(encoding="utf-8")


def numbers(pattern: str, text: str) -> list[float]:
    found = re.search(pattern, text, re.MULTILINE)
    if not found:
        raise AssertionError(f"not found: {pattern}")
    return [float(n) for n in found[1].split(",") if n.strip()]


class SweepConstants(unittest.TestCase):
    def test_series_resistor(self):
        # The sketch's default R15 is the final configuration's, and so is the script's.
        self.assertEqual(numbers(r"^FITTED_RS_OHM = ([\d.]+)$", SCRIPT), numbers(r"#define MSV4_RS_OHMS (\d+)", SKETCH))

    def test_clock(self):
        self.assertEqual(numbers(r"^SWEEP_CLOCK_HZ = ([\d.]+)$", SCRIPT),
                         numbers(r"constexpr uint32_t FE_CLOCK_HZ = (\d+)UL;", SKETCH))

    def test_frequencies(self):
        self.assertEqual(numbers(r"^SWEEP_DIVISORS = \(([^)]+)\)$", SCRIPT),
                         numbers(r"static const uint16_t SPEC_N\[\] = \{([^}]+)\};", SKETCH))


if __name__ == "__main__":
    unittest.main()
