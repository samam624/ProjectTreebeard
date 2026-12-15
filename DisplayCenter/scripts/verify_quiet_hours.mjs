// No receiver sound from 8 pm to 10 am, and the probes' LEDs dark from 10 pm to 8 am (2026-12-12).
// Compiles QuietHours.h and compares it with Node's America/Los_Angeles, then checks that every
// sound goes through the one gate.   Run: node DisplayCenter/scripts/verify_quiet_hours.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { delimiter, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = fileURLToPath(new URL(".", import.meta.url));
const msys = "C:/msys64/ucrt64/bin";
const cxx = process.env.CXX || (existsSync(join(msys, "g++.exe")) ? join(msys, "g++.exe") : "g++");
const env = { ...process.env, PATH: msys + delimiter + process.env.PATH };
const work = mkdtempSync(join(tmpdir(), "quiet-"));
const exe = join(work, "quiet.exe");
try {
  execFileSync(cxx, ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-o", exe, join(here, "quiet_hours_host_test.cpp")], { env });
  const times = [];
  for (let t = Date.UTC(2026, 0, 1); t < Date.UTC(2045, 0, 2); t += 37 * 60000) times.push(t);
  for (let y = 2026; y < 2045; y++)   // minute by minute over every possible switch-over day, and new year
    for (const [m, d0, d1] of [[2, 8, 15], [10, 1, 8], [0, 1, 2], [11, 31, 32]])
      for (let t = Date.UTC(y, m, d0); t < Date.UTC(y, m, d1 + 1); t += 60000) times.push(t);
  const out = execFileSync(exe, { env, input: times.join("\n"), maxBuffer: 1 << 28 }).toString().trim().split(/\r?\n/);
  assert.equal(out.length, times.length);
  const clock = new Intl.DateTimeFormat("en-US", { timeZone: "America/Los_Angeles", hour: "2-digit", minute: "2-digit", hourCycle: "h23" });
  times.forEach((t, i) => {
    const [h, m] = clock.format(t).split(":").map(Number);
    const want = `${h * 60 + m} ${+(h >= 20 || h < 10)} ${+(h >= 22 || h < 8)}`;
    assert.equal(out[i], want, new Date(t).toISOString());
  });
  console.log(`${times.length} times match America/Los_Angeles, 2026 to 2044`);
} finally {
  rmSync(work, { recursive: true, force: true });
}

const ino = readFileSync(join(here, "../arduino/Treebeard_ESP32_Display_Runtime/Treebeard_ESP32_Display_Runtime.ino"), "utf8").replace(/\r\n/g, "\n").replace(/[ \t]*\/\/.*$/gm, "");
const body = (name) => {
  const at = ino.indexOf(`\n${name}(`);
  assert.ok(at >= 0, `${name} is missing`);
  return ino.slice(at, ino.indexOf("\n}\n", at));
};
// The gate sits where every pattern starts, and nothing else may start a note.
assert.match(body("void startBuzzerPattern"), /\{\n\s*if \(soundsMutedNow\(\)/, "The first thing a pattern does is ask the quiet-hours gate.");
assert.equal((ino.match(/buzzerStartNote\(/g) || []).length, 2, "buzzerStartNote() is called only from buzzerBeginStep().");
assert.equal((ino.match(/buzzerBeginStep\(/g) || []).length, 4, "buzzerBeginStep() is called only by the pattern player.");
assert.match(body("void serviceBuzzer"), /soundsMutedNow\(\)\)\s*\{\s*buzzerSilence\(\);/, "A sound still playing at 8 pm is cut.");
assert.match(body("bool soundsMutedNow"), /!localClockUtcMs\(utcMs\) \|\| quiet_hours::soundMuted\(utcMs\)/, "No clock means no sound.");
assert.match(body("void serviceWaterAlert"), /soundsMutedNow\(\)[^}]*\{\s*return;/, "The water alert waits for the end of quiet hours.");
assert.match(body("void serviceWaterBeacon"), /ledsQuietNow\(\)/, "The beacon carries the LED's quiet hours.");
assert.match(body("bool ledsQuietNow"), /quiet_hours::ledDark\(utcMs\)[\s\S]*return pending;/, "Dark by the hours, and while the kept time waits for a probe.");
assert.match(body("bool localClockUtcMs"), /liveClockUtcMs\(utcMs\) \|\| slopeRestoredUtcMs\(utcMs, pending\)/, "With no cloud and no phone, the time kept over the restart.");
assert.match(ino, /setLiveClock\(serverTimeMs, ClockSource::Cloud\)/, "The cloud sets the clock.");
assert.match(ino, /setLiveClock\(utcMs, ClockSource::Phone\)/, "A phone sets the clock.");
assert.match(body("void restoreKeptClock"), /!ownRestart \|\|/, "The time in RTC memory counts only after the receiver's own restart.");
assert.doesNotMatch(body("void restoreKeptClock"), /POWERON|BROWNOUT/, "Never after a power cut, whose length it cannot know.");
console.log("PASS quiet hours: every sound passes one gate, and no clock means silence");
