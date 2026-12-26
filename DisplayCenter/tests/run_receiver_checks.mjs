// Runs every receiver check, which is every verify_*.mjs in this folder, a few at a time. Fails if one of them does.
// arduino_display.ps1 runs this before each compile and upload, and GitHub runs it on each push, so there is one list and a new
// check joins both by being here.   Run: node DisplayCenter/tests/run_receiver_checks.mjs
// Needs Node 22.18 or newer, Python, and g++ (C:/msys64/ucrt64/bin/g++.exe, or $CXX / PATH).
import { spawn } from "node:child_process";
import { readdirSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

// These import the cloud's .ts files. The Node inside the Arduino IDE, which arduino_display.ps1 uses on a PC without its own,
// is too old for that.
const NEEDS_TYPESCRIPT = ["verify_water_left.mjs"];

const here = dirname(fileURLToPath(import.meta.url));
const checks = readdirSync(here).filter((name) => /^verify_.*\.mjs$/.test(name)).sort();
const skipped = process.features.typescript ? [] : NEEDS_TYPESCRIPT;
const queue = checks.filter((name) => !skipped.includes(name));
const failed = [];

async function worker() {
  for (let name; (name = queue.shift());) {
    const began = Date.now();
    const { code, output } = await new Promise((done) => {
      const child = spawn(process.execPath, [join(here, name)]);
      let text = "";
      for (const stream of [child.stdout, child.stderr]) stream.setEncoding("utf8").on("data", (more) => { text += more; });
      child.on("error", (error) => done({ code: 1, output: String(error) }));
      child.on("close", (exit) => done({ code: exit ?? 1, output: text }));
    });
    console.log(`${code === 0 ? "ok    " : "FAILED"} ${name} (${((Date.now() - began) / 1000).toFixed(1)} s)`);
    if (code !== 0) {
      failed.push(name);
      console.log(output.trimEnd().split(/\r?\n/).map((line) => `       ${line}`).join("\n"));
    }
  }
}

await Promise.all(Array.from({ length: Math.max(2, Math.min(4, availableParallelism() - 2)) }, worker));
for (const name of skipped) console.log(`NOT RUN ${name}: it needs Node 22.18 or newer, and this is ${process.version}`);
const ran = checks.length - skipped.length;
console.log(failed.length ? `Receiver checks: ${failed.length} of ${ran} FAILED: ${failed.join(", ")}` : `Receiver checks: all ${ran} passed`);
process.exit(failed.length || !ran ? 1 : 0);
