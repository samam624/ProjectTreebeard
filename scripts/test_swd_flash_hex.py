"""Host tests for swd_flash_hex.py's two pre-write gates: the SWD contact gate and the Intel HEX
parser. Both run before a mass erase, so each must refuse on missing evidence, not just on bad
evidence. No hardware: a scripted fake adapter on a simulated clock.

    python scripts/test_swd_flash_hex.py

The fake adapter's lines are the flasher firmware's own (Treebeard_ESP32_SWD_Flasher.ino cmdProbe):
'>>> CONTACT MADE (attempt N) DPIDR = 0x...', then 'probe: holding contact, DPIDR = 0x...' every
20 attempts (~3.1 s), '>>> contact lost', and 'probe: stopped' after any character.
"""
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    import serial  # noqa: F401
except ImportError:  # CI has no pyserial; the gate and the parser never open a port
    import types
    sys.modules["serial"] = types.ModuleType("serial")
import swd_flash_hex as F  # noqa: E402

HEARTBEAT_S = 3.1
DPIDR = "2BA01477"


class FakeClock:
    def __init__(self):
        self.now = 1000.0

    def time(self):
        return self.now

    def sleep(self, s):
        self.now += s


class FakeAdapter:
    """Emits scheduled lines once the simulated clock reaches them. Each read advances the clock."""

    def __init__(self, clock, script, answers_stop=True):
        self.clock = clock
        self.t0 = clock.now
        self.pending = sorted(script)  # (seconds after start, line)
        self.out = bytearray()
        self.answers_stop = answers_stop
        self.probing = False
        self.writes = []

    def _pump(self):
        while self.pending and self.pending[0][0] <= self.clock.now - self.t0:
            _, line = self.pending.pop(0)
            if self.probing:
                self.out += (line + "\r\n").encode()

    @property
    def in_waiting(self):
        self._pump()
        return len(self.out)

    def read(self, n):
        self.clock.now += 0.01
        self._pump()
        chunk = bytes(self.out[:n])
        del self.out[:n]
        return chunk

    def write(self, data):
        self.writes.append(bytes(data))
        if data == b"probe\n":
            self.probing = True
            self.t0 = self.clock.now
        elif self.probing:
            self.probing = False
            self.pending = []
            if self.answers_stop:
                self.out += b"probe: stopped\r\n"

    def reset_input_buffer(self):
        self.out.clear()


def held(seconds, start=0.4, heartbeat_phase=1.0):
    """Contact made at `start`, heartbeats with the same DPIDR every HEARTBEAT_S for `seconds`."""
    lines = [(start, f">>> CONTACT MADE (attempt 3) DPIDR = 0x{DPIDR}")]
    t = start + heartbeat_phase
    while t < start + seconds:
        lines.append((t, f"probe: holding contact, DPIDR = 0x{DPIDR}"))
        t += HEARTBEAT_S
    return lines


def gate(script, answers_stop=True, timeout_s=20):
    clock = FakeClock()
    F.time = clock  # the module's time.time() / time.sleep()
    ser = FakeAdapter(clock, script, answers_stop)
    ok = F.wait_for_contact(ser, F.LineReader(ser), timeout_s=timeout_s)
    return ok, clock.now - 1000.0


failures = []


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)


real_time = F.time
quiet = open(os.devnull, "w")
stdout = sys.stdout
try:
    sys.stdout = quiet
    ok_held, t_held = gate(held(15))
    ok_silent, _ = gate([(0.4, f">>> CONTACT MADE (attempt 3) DPIDR = 0x{DPIDR}")])
    ok_nostop, _ = gate(held(15), answers_stop=False)
    ok_changed, _ = gate([(0.4, f">>> CONTACT MADE (attempt 3) DPIDR = 0x{DPIDR}"),
                          (3.5, "probe: holding contact, DPIDR = 0x0BADF00D")], timeout_s=8)
    ok_lost, _ = gate([(0.4, f">>> CONTACT MADE (attempt 3) DPIDR = 0x{DPIDR}"),
                       (2.0, ">>> contact lost"),
                       (3.5, f"probe: holding contact, DPIDR = 0x{DPIDR}")], timeout_s=8)
    ok_late_phase, t_late = gate(held(15, heartbeat_phase=0.1))
finally:
    sys.stdout = stdout
    F.time = real_time

check(ok_held, "steady contact with heartbeats passes the gate")
check(t_held < 10, f"... within one or two heartbeats ({t_held:.1f} s)")
check(ok_late_phase, f"... whatever the heartbeat phase ({t_late:.1f} s)")
check(not ok_silent, "one CONTACT MADE line then silence does NOT pass (no heartbeat ever confirmed it)")
check(not ok_nostop, "an adapter that never confirms 'probe: stopped' does NOT pass")
check(not ok_changed, "a heartbeat with a different DPIDR at the end of the window does NOT pass")
check(not ok_lost, "a heartbeat after 'contact lost' with no new CONTACT MADE does NOT pass")


def hex_line(count, addr, rectype, data, checksum=None):
    body = bytes([count, (addr >> 8) & 0xFF, addr & 0xFF, rectype]) + bytes(data)
    if checksum is None:
        checksum = (-sum(body)) & 0xFF
    return ":" + (body + bytes([checksum])).hex().upper()


def parse(lines):
    with tempfile.NamedTemporaryFile("w", suffix=".hex", delete=False) as f:
        f.write("\n".join(lines) + "\n")
        path = f.name
    try:
        return F.parse_intel_hex(path), None
    except ValueError as e:
        return None, str(e)
    finally:
        os.remove(path)


data = list(range(16))
good = [hex_line(2, 0, 0x04, [0x00, 0x02]), hex_line(16, 0x0000, 0x00, data),
        hex_line(16, 0x0010, 0x00, data), hex_line(0, 0, 0x01, [])]
segs, err = parse(good)
check(err is None and segs == [(0x20000, bytes(data) * 2)], "a valid image parses to one segment at 0x20000")

_, err = parse([good[0], hex_line(16, 0, 0x00, data, checksum=0x00), good[2], good[3]])
check(err is not None, "a data record with a bad checksum is refused" + (f" ({err})" if err else ""))
_, err = parse(good[:-1])
check(err is not None, "an image with no EOF record is refused" + (f" ({err})" if err else ""))
_, err = parse([good[0], good[1][:-6], good[2], good[3]])
check(err is not None, "a record shorter than its byte count is refused" + (f" ({err})" if err else ""))
_, err = parse([good[0], good[1] + "00", good[2], good[3]])
check(err is not None, "a record longer than its byte count is refused" + (f" ({err})" if err else ""))
_, err = parse(good + [hex_line(16, 0x0020, 0x00, data)])
check(err is not None, "a record after EOF is refused" + (f" ({err})" if err else ""))
_, err = parse([good[0], good[1].replace("0", "G", 1)[:9] + good[1][9:], good[2], good[3]])
check(err is not None, "a non-hex character is refused" + (f" ({err})" if err else ""))
_, err = parse([hex_line(0, 0, 0x01, [])])
check(err is not None, "an image with no data is refused" + (f" ({err})" if err else ""))

print(f"{len(failures)} check(s) failed" if failures else "swd_flash_hex gates: all checks passed")
sys.exit(1 if failures else 0)
