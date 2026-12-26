"""Host test for msv4_adv_scan.py --read-build's exit code, the post-OTA identity proof
(CLAUDE.md: prove the result with --read-build before updating installed_build). No radio: a fake
`bleak` module stands in for the scanner and the GATT client.

    python MSV4/tests/test_msv4_read_build.py

The firmware and software revision strings ARE the identity, so the command must fail when either
cannot be read or the software revision is not a version number; the mask check, ADC calibration and
experiment strings stay best-effort.
"""
import asyncio
import contextlib
import io
import os
import sys
import types

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, "scripts"))
import msv4_adv_scan as S  # noqa: E402

ADDRESS = "F6:26:7D:76:AD:95"


def fake_bleak(values):
    """values: uuid -> bytes, or an Exception to raise on read."""
    mod = types.ModuleType("bleak")

    class Device:
        address = ADDRESS

    class Adv:
        manufacturer_data = {}

    class BleakScanner:
        def __init__(self, callback):
            self.callback = callback

        async def start(self):
            asyncio.get_running_loop().call_soon(self.callback, Device(), Adv())

        async def stop(self):
            pass

    class BleakClient:
        def __init__(self, device, timeout):
            pass

        async def __aenter__(self):
            return self

        async def __aexit__(self, *exc):
            return False

        async def read_gatt_char(self, uuid):
            v = values.get(uuid, OSError("not offered"))
            if isinstance(v, Exception):
                raise v
            return v

    mod.BleakScanner = BleakScanner
    mod.BleakClient = BleakClient
    return mod


async def _no_sleep(_s):
    return None


def run(values):
    sys.modules["bleak"] = fake_bleak(values)
    real_sleep = S.asyncio.sleep
    S.asyncio.sleep = _no_sleep
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            code = asyncio.run(S.read_build(ADDRESS, 5.0))
    finally:
        S.asyncio.sleep = real_sleep
    return code, out.getvalue()


FW, SW, HW = S.DIS_FIRMWARE_REVISION_UUID, S.DIS_SOFTWARE_REVISION_UUID, S.DIS_HARDWARE_REVISION_UUID
failures = []


def check(cond, what, detail=""):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)
        if detail:
            print("     " + detail.replace("\n", "\n     "))


code, out = run({FW: b"msv4-final-262190\x00", SW: b"262190\x00", HW: b"Cp 8.76 pF\x00"})
check(code == 0, "both identity strings read: exit 0", out)
code, out = run({FW: b"msv4-final-262190", SW: b"262190"})
check(code == 0, "optional diagnostics missing: still exit 0", out)
code, out = run({})
check(code != 0, "every GATT read fails: nonzero exit (was 0 with 'unreadable')", out)
code, out = run({FW: b"msv4-final-262190", SW: OSError("gatt")})
check(code != 0, "software revision unreadable: nonzero exit", out)
code, out = run({FW: OSError("gatt"), SW: b"262190"})
check(code != 0, "firmware revision unreadable: nonzero exit", out)
code, out = run({FW: b"msv4-final-262190", SW: b"\x00"})
check(code != 0, "software revision empty: nonzero exit", out)
code, out = run({FW: b"", SW: b"262190"})
check(code != 0, "firmware revision empty: nonzero exit", out)

print(f"{len(failures)} check(s) failed" if failures else "msv4_adv_scan --read-build: all checks passed")
sys.exit(1 if failures else 0)
