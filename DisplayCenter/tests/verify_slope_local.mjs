// Runs slope_local_host_test.cpp: SlopeLocal.h (the receiver's hourly store, clock and persistence
// around the soil rule and the days timer) against a simulated probe over 50 days, an in-memory LittleFS and restarts.
// verify_water_left.mjs compares the soil rule with the cloud's; this checks what the receiver
// keeps over time. Compiles with g++ (C:/msys64/ucrt64/bin/g++.exe, or $CXX / PATH).
// Every scenario starts from an empty receiver, so each runs in its own process, a few at a time.
//   node DisplayCenter/tests/verify_slope_local.mjs [-v]
import { execFileSync, spawn } from "node:child_process";
import { mkdtempSync } from "node:fs";
import { availableParallelism, tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { readSketch } from "./sketch.mjs";
import { cxx, env } from "./slope_host_tools.mjs";

const here = dirname(fileURLToPath(import.meta.url));

// The probe listens once per wake, so the answer for its LED must not go out before its new reading is judged.
const sketch = readSketch();
const at = (text) => {
  if (sketch.split(text).length !== 2) throw new Error(`expected once in the sketch: ${text}`);
  return sketch.indexOf(text);
};
if (at("slopeLocalIngest(sensorId, publishedReading);") > at("waterBeaconRequested = true;")) throw new Error("the LED's answer is asked for before the reading is taken in");
const waits = at("(int32_t)(now - waterBeaconRequestedAtMs) < (int32_t)WATER_BEACON_WAIT_MS && slopeLocalJudging()");
if (waits > at("if (waterNowAnswer(sensorId, waterNow))")) throw new Error("the LED's answer does not wait for the reading to be judged");

const exe = join(mkdtempSync(join(tmpdir(), "slope-local-")), "slope_local_host_test.exe");
execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-o", exe, join(here, "slope_local_host_test.cpp")],
  { stdio: "inherit", env });
const names = execFileSync(exe, ["--list"], { env, encoding: "utf8" }).split(/\r?\n/).filter(Boolean);
const queue = [...names];
const failed = [];
const worker = async () => {
  for (let name; (name = queue.shift());) {
    const code = await new Promise((done) => spawn(exe, [name, ...process.argv.slice(2)], { stdio: "inherit", env }).on("close", done));
    if (code !== 0) failed.push(name);
  }
};
await Promise.all(Array.from({ length: Math.max(1, Math.min(6, availableParallelism() - 2)) }, worker));
console.log(failed.length ? `SlopeLocal.h host test: FAILED in ${failed.join(", ")}` : `SlopeLocal.h host test: all ${names.length} scenarios passed`);
process.exit(failed.length ? 1 : 0);
