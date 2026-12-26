// Runs the receiver's real card painter (CardUi.h) on the PC and checks every grid from 1 to 16
// cards in every state a card can be in: nothing overlaps or leaves the card, a refresh ends up with
// exactly the pixels a full paint would draw, and a refresh with nothing new sends nothing.
//   node DisplayCenter/tests/verify_display_card_layout.mjs [picture <cards> <tapped card or -1> <file.ppm>]
import { execFileSync, spawn } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { delimiter, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { readSketch } from "./sketch.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const sketch = join(here, "../arduino/Treebeard_ESP32_Display_Runtime");
const ino = readSketch();

function block(signature, end = "\n}\n") {
  const start = ino.indexOf(`${signature}\n{`);
  if (start < 0) throw new Error(`not found in the sketch: ${signature}`);
  return ino.slice(start, ino.indexOf(end, start) + end.length);
}
function constant(name) {
  const found = ino.match(new RegExp(`^const \\w+ ${name} = [^;]+;`, "m"));
  if (!found) throw new Error(`not found in the sketch: ${name}`);
  return found[0];
}
const functionSignature = (name) => {
  const found = ino.match(new RegExp(`^\\w[\\w ]* ${name}\\([^)]*\\)(?=\\n\\{)`, "m"));
  if (!found) throw new Error(`not found in the sketch: ${name}()`);
  return found[0];
};

const parts = [
  ...["BATTERY_UNKNOWN", "MAX_ART_SLOTS", "MAX_SENSOR_ID", "DETAIL_FULL_RESYNC_MS", "CARD_FIELD_COUNT", "MSV4_RSOIL_DECIOHM_MAX"].map(constant),
  '#include "src/watering/WaterVerdict.h"\nbool copyAutoCalState(uint8_t sensorId, AutoCalState& destination);',
  block("struct PlantArtSlot", "\n};\n"),
  block("struct DashboardGrid", "\n};\n"),
  ...["clampInt", "gridForCardCount", "moistureStale", "refreshSlotMoistureBounds", "batteryHealthColor"]
    .map((name) => block(functionSignature(name))),
].join("\n");

const arduino = `#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::isfinite; using std::isnan; using std::max; using std::min;
#define PROGMEM
#define pgm_read_word(p) (*(p))
#define pgm_read_byte(p) (*(p))
#define pgm_read_ptr(p) (*(p))
// A macro, because newer Linux C libraries have a strlcpy of their own and Windows does not.
#define strlcpy hostStrlcpy
inline size_t strlcpy(char* to, const char* from, size_t size) {
  const size_t length = strlen(from);
  if (size) { const size_t n = length < size - 1 ? length : size - 1; memcpy(to, from, n); to[n] = 0; }
  return length;
}
`;

const cxx = process.env.CXX ?? (existsSync("C:/msys64/ucrt64/bin/g++.exe") ? "C:/msys64/ucrt64/bin/g++.exe" : "g++");
const env = { ...process.env, PATH: dirname(cxx) + delimiter + process.env.PATH };
const dir = mkdtempSync(join(tmpdir(), "treebeard-cards-"));
try {
  writeFileSync(join(dir, "Arduino.h"), arduino);
  writeFileSync(join(dir, "sketch_parts.h"), parts);
  const exe = join(dir, "cards.exe");
  // No format-truncation warnings: `long` is 64 bits on Linux and 32 on the receiver, where the numbers fit.
  execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-format-truncation", "-I", dir, "-I", sketch, "-o", exe, join(here, "display_cards_host_test.cpp")],
    { stdio: "inherit", env });
  if (process.argv[2] === "picture") {
    execFileSync(exe, ["picture", process.argv[3], process.argv[4], resolve(process.argv[5])], { stdio: "inherit", env });
  } else {
    // One process per size of card; the grids in between have the same one.
    const run = (what) => new Promise((done) => {
      const child = spawn(exe, ["check", what], { env });
      let output = "";
      child.stdout.on("data", (data) => { output += data; });
      child.on("close", (code) => done({ code, output }));
    });
    const results = await Promise.all(["1", "2", "3", "4", "6", "8", "9", "12", "16", "header"].map(run));
    for (const { output } of results) process.stdout.write(output);
    if (results.some(({ code }) => code !== 0)) throw new Error("the card painter check failed");
    console.log("Display cards OK for 1-16 cards on the 480x320 panel.");
  }
} finally {
  rmSync(dir, { recursive: true, force: true });
}
