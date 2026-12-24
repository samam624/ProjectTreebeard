// Runs slope_local_host_test.cpp: SlopeLocal.h (the receiver's hourly store, clock and persistence
// around the slope rule) against a simulated probe over 50 days, an in-memory LittleFS and restarts.
// verify_slope_rule_cpp.mjs checks the rule itself against slope.ts; this checks what the receiver
// keeps over time. Compiles with g++ (C:/msys64/ucrt64/bin/g++.exe, or $CXX / PATH).
// Every scenario starts from an empty receiver, so each runs in its own process, a few at a time.
//   node DisplayCenter/scripts/verify_slope_local.mjs [-v]
import { execFileSync, spawn } from "node:child_process";
import { existsSync, mkdtempSync } from "node:fs";
import { availableParallelism, tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const cxx = process.env.CXX ?? (existsSync("C:/msys64/ucrt64/bin/g++.exe") ? "C:/msys64/ucrt64/bin/g++.exe" : "g++");
const env = { ...process.env, PATH: `C:/msys64/ucrt64/bin;${process.env.PATH}` };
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
