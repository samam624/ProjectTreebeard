// What the receiver makes of each probe generation's packet: real bytes in, values out (PacketDecoder.h, compiled on the
// PC). The PC scanner decodes the MSV4 ones too, and has to agree.   Run: node DisplayCenter/tests/verify_packet_decoder.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { delimiter, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = fileURLToPath(new URL(".", import.meta.url));
const msys = "C:/msys64/ucrt64/bin";
const cxx = process.env.CXX || (existsSync(join(msys, "g++.exe")) ? join(msys, "g++.exe") : "g++");
const env = { ...process.env, PATH: msys + delimiter + process.env.PATH };
const work = mkdtempSync(join(tmpdir(), "packet-"));
const exe = join(work, "packet.exe");

const u16 = (v) => [v & 255, (v >> 8) & 255];
const u32 = (v) => [...u16(v & 0xffff), ...u16(v >>> 16)];
const head = (sensor, wake, magic = "MSV2") => [255, 255, ...Buffer.from(magic), sensor, wake & 255, (wake >> 8) & 255, (wake >> 16) & 255];
const msv3 = (sensor, wake, counts, mv, flags, tempQ4 = 0, bare = 0) => [...head(sensor, wake), ...u32(counts), ...u16(mv), flags, ...u16(tempQ4), ...u32(bare)];
// Layout B: the fit residual above the 24-bit resistance, then tip temperature, Cm, Cd, die temperature and its flags.
const msv4 = (sensor, wake, rsoil, mv, flags, tipQ4, cm, cd, rms, dieQ4, flags2) =>
  [...head(sensor, wake), ...u32(rsoil + rms * 2 ** 24), ...u16(mv), 0x80 | flags, ...u16(tipQ4), ...u16(cm), ...u16(cd), ...u16(dieQ4), 2 | flags2];
const FRESH = 0x02, TEMP = 0x04, BARE = 0x08, FAULT = 0x20, CAPLESS = 0x40, DIE = 0x01;

// [what it is, the packet, what it must decode to (only the fields that matter), or null if it is not a reading]
const cases = [
  ["first MSV2 firmware: moisture and percent worked out on the probe", [...head(2, 7), ...u16(41), 88],
    { sensorId: 2, wake: 7, hasRaw: 0, wideRaw: 0, moisture: 41, batteryPercent: 88, readingValid: 1 }],
  ["the same without a battery byte", [...head(2, 7), ...u16(41)], { moisture: 41, batteryPercent: 255, hasRaw: 0 }],
  ["MSV2 raw: kHz, turned over at that sensor's ceiling of 500", [...head(1, 0x010203), ...u16(310), ...u16(3712), 1],
    { sensorId: 1, wake: 0x010203, hasRaw: 1, wideRaw: 0, rawMoistureKHz: 310, rawBatteryMv: 3712, rawCharging: 1, moisture: 190, batteryPercent: 255 }],
  ["the analog rig sends millivolts, ceiling 3300", [...head(3, 9), ...u16(2100), ...u16(5000), 0], { rawMoistureKHz: 2100, moisture: 1200 }],
  ["a raw reading over its ceiling is 0, not a wrapped number", [...head(1, 9), ...u16(900), ...u16(3712), 0], { moisture: 0 }],
  ["MSV3 before diagnostics: 17 bytes", msv3(5, 100, 20_000_000, 3805, 1).slice(0, 17),
    { hasRaw: 1, wideRaw: 1, hasMsv3Diagnostics: 0, rawFdcCounts: 20_000_000, rawBatteryMv: 3805, rawCharging: 1, moisture: 40000, readingValid: 1 }],
  ["MSV3 with board temperature and bare tank", msv3(5, 101, 19_000_000, 3805, FRESH | TEMP | BARE, 91, 23_456_789),
    { hasMsv3Diagnostics: 1, tankPhase: 1, boardTempValid: 1, rawBoardTempQuarterC: 91, bareTankValid: 1, rawBareTankFdcCounts: 23_456_789, moisture: 50000, readingValid: 1, msv4: 0 }],
  ["MSV3 temperature below zero", msv3(5, 101, 19_000_000, 3805, TEMP, -22), { boardTempValid: 1, rawBoardTempQuarterC: -22 }],
  ["a temperature no board can have is dropped, the reading kept", msv3(5, 102, 19_000_000, 3805, TEMP, 341), { boardTempValid: 0, rawBoardTempQuarterC: 0, readingValid: 1 }],
  ["MSV3 without C17: its own scale, and never a bare tank", msv3(8, 5, 39_400_000, 3805, CAPLESS | BARE, 0, 1234),
    { caplessTank: 1, bareTankValid: 0, rawBareTankFdcCounts: 0, moisture: 40600, readingValid: 1 }],
  ["41 million counts is plausible without C17", msv3(8, 5, 41_000_000, 3805, CAPLESS), { readingValid: 1 }],
  ["and not with it", msv3(5, 5, 41_000_000, 3805, 0), { readingValid: 0 }],
  ["MSV3 says its own measurement failed", msv3(5, 5, 19_000_000, 3805, FAULT), { readingValid: 0, rawBatteryMv: 3805 }],
  ["MSV4 in wet soil", msv4(10, 0x012345, 3550, 3814, FRESH | TEMP, 107, 6710, 2378, 15, 94, DIE),
    { sensorId: 10, wake: 0x012345, msv4: 1, tankPhase: 1, readingValid: 1, rawFdcCounts: 3550, rawBareTankFdcCounts: 6710 + 2378 * 65536, msv4FitRmsE4: 15, msv4CpDeciPf: 0,
      boardTempValid: 1, rawBoardTempQuarterC: 107, msv4DieTempValid: 1, msv4DieTempQuarterC: 94, bareTankValid: 0, caplessTank: 0, moisture: 30369 }],
  ["MSV4 in air: 400 kohm is as high as it goes, moisture 0", msv4(10, 1, 4_000_000, 3816, TEMP, 93, 0, 1301, 229, 94, DIE),
    { readingValid: 1, rawFdcCounts: 4_000_000, moisture: 0, rawBareTankFdcCounts: 1301 * 65536, msv4FitRmsE4: 229, tankPhase: 0 }],
  ["MSV4 with no tip temperature: not corrected", msv4(12, 1, 153_000, 3816, 0, 0, 0, 1301, 0, 0, 0), { boardTempValid: 0, moisture: 14174, msv4DieTempValid: 0 }],
  ["MSV4 says its own measurement failed", msv4(12, 1, 0, 4101, FAULT | TEMP, 80, 0, 0, 0, 90, DIE), { msv4: 1, readingValid: 0, rawBatteryMv: 4101 }],
  ["less than 1 ohm is not soil", msv4(12, 1, 9, 4101, TEMP, 80, 0, 0, 0, 90, DIE), { readingValid: 0 }],
  ["MSV4 layout A (262150): Cp and the residual where Cd is now", [...msv3(10, 3, 3550, 3814, 0x80 | TEMP, 107), ...u16(94), DIE].with(19, 0x36).with(20, 0x1a).with(21, 88).with(22, 15),
    { msv4: 1, rawFdcCounts: 3550, rawBareTankFdcCounts: 6710, msv4CpDeciPf: 88, msv4FitRmsE4: 15, msv4DieTempQuarterC: 94 }],
  ["MSV4 first packet (262148): 23 bytes, no die temperature", msv3(10, 3, 3550, 3814, 0x80 | TEMP, 107, 6710 + 88 * 65536 + 15 * 2 ** 24),
    { msv4: 1, rawBareTankFdcCounts: 6710, msv4CpDeciPf: 88, msv4FitRmsE4: 15, msv4DieTempValid: 0 }],
  ["a bench board says MSV3, and is never a plant's reading", [...head(5, 1, "MSV3"), ...u32(19_000_000), ...u16(3805), 0], null],
  ["sensor 0", [...head(0, 1), ...u16(41), 88], null],
  ["sensor 17, one past the last", [...head(17, 1), ...u16(41), 88], null],
  ["sensor 16, the last", [...head(16, 1), ...u16(41), 88], { sensorId: 16 }],
];

// Random packets of every length: whatever arrives, what comes out has to be usable.
let state = 20261225;
const random = (n) => { state = (Math.imul(state, 1103515245) + 12345) >>> 0; return Math.floor((state / 2 ** 32) * n); };
const noise = Array.from({ length: 60000 }, () => [...head(1 + random(16), random(2 ** 24)), ...Array.from({ length: 2 + random(20) }, () => random(256))]);

try {
  execFileSync(cxx, ["-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-o", exe, join(here, "packet_decoder_host_test.cpp")], { env, stdio: "inherit" });
  const hex = (packet) => Buffer.from(packet).toString("hex");
  const decode = (packets) => execFileSync(exe, { env, input: packets.map(hex).join("\n") + "\n", maxBuffer: 1 << 28 }).toString().trim().split(/\r?\n/).map((l) => JSON.parse(l));

  const got = decode(cases.map((c) => c[1]));
  cases.forEach(([what, , want], i) => {
    if (want === null || got[i] === null) assert.equal(got[i], want, what);
    else for (const [field, value] of Object.entries(want)) assert.equal(got[i][field], value, `${what}: ${field}`);
  });

  let valid = 0;
  decode(noise).forEach((p, i) => {
    const where = hex(noise[i]);
    assert.equal(typeof p, "object", `${p}: ${where}`);
    if (p.boardTempValid) assert.ok(p.rawBoardTempQuarterC >= -160 && p.rawBoardTempQuarterC <= 340, where);
    if (p.msv4DieTempValid) assert.ok(p.msv4 && p.msv4DieTempQuarterC >= -160 && p.msv4DieTempQuarterC <= 340, where);
    if (p.msv4) assert.ok(!p.bareTankValid && !p.caplessTank && p.rawFdcCounts < 2 ** 24, where);
    if (p.caplessTank) assert.ok(!p.bareTankValid && p.rawBareTankFdcCounts === 0, where);
    if (p.hasMsv3Diagnostics && p.readingValid) {
      valid++;
      assert.ok(p.msv4 ? p.rawFdcCounts >= 10 && p.rawFdcCounts <= 4e6 : p.rawFdcCounts >= 5e6 && p.rawFdcCounts <= (p.caplessTank ? 8e7 : 4e7), where);
    }
  });
  assert.ok(valid > 500, `only ${valid} random packets passed for a reading`);

  // The scanner strips the two company-ID bytes, and gives real units where the receiver keeps the packet's own.
  const probes = cases.map((c, i) => [c[1], got[i]]).filter(([, p]) => p?.msv4);
  const script = "import sys,json;sys.path.insert(0,sys.argv[1]);import msv4_adv_scan as s\nfor l in sys.stdin: print(json.dumps(s.decode(bytes.fromhex(l.strip())[2:])))";
  const python = process.env.PYTHON || "python";
  const seen = execFileSync(python, ["-c", script, join(here, "../../MSV4/scripts")], { input: probes.map(([b]) => hex(b)).join("\n") }).toString().trim().split(/\r?\n/).map((l) => JSON.parse(l));
  assert.equal(seen.length, probes.length);
  seen.forEach((s, i) => {
    const p = probes[i][1], close = (a, b, what) => assert.ok(Math.abs(a - b) < 1e-9, `scanner and receiver disagree on ${what}: ${a} and ${b}`);
    close(s.sensor, p.sensorId, "sensor"); close(s.counter, p.wake, "wake"); close(s.battery_mv, p.rawBatteryMv, "battery");
    assert.equal(+s.fresh, p.tankPhase); assert.equal(s.tip_c, p.boardTempValid ? p.rawBoardTempQuarterC / 4 : null); assert.equal(s.die_c, p.msv4DieTempValid ? p.msv4DieTempQuarterC / 4 : null);
    if (!s.moisture_valid || !p.readingValid) return;
    close(s.rsoil_ohm, p.rawFdcCounts / 10, "resistance"); close(s.fit_rms, p.msv4FitRmsE4 / 1e4, "residual");
    close(s.cm_pf, (p.rawBareTankFdcCounts & 0xffff) / 10, "Cm"); close(s.cd_pf ?? 0, Math.floor(p.rawBareTankFdcCounts / 65536) / 100, "Cd"); close(s.cp_pf ?? 0, p.msv4CpDeciPf / 10, "Cp");
  });
  console.log(`Packet decoder: ${cases.length} packets from every probe generation, ${noise.length} random ones, ${probes.length} compared with the PC scanner`);
} finally {
  rmSync(work, { recursive: true, force: true });
}
