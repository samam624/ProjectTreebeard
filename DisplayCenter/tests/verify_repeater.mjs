// The Bluetooth repeater's rules between the receiver's real packet decoder and the probe's real answer reader, compiled on the
// PC, and the facts about those two sketches the repeater relies on.   Run: node DisplayCenter/tests/verify_repeater.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { delimiter, join } from "node:path";
import { fileURLToPath } from "node:url";
import { readSketch, sketchFolder } from "./sketch.mjs";

const here = fileURLToPath(new URL(".", import.meta.url));
const msys = "C:/msys64/ucrt64/bin";
const cxx = process.env.CXX || (existsSync(join(msys, "g++.exe")) ? join(msys, "g++.exe") : "g++");
const env = { ...process.env, PATH: msys + delimiter + process.env.PATH };
const work = mkdtempSync(join(tmpdir(), "repeater-"));
try {
  const exe = join(work, "repeater.exe");
  execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-o", exe, join(here, "repeater_host_test.cpp")], { env, stdio: "inherit" });
  execFileSync(exe, { env, stdio: "inherit" });
} finally {
  rmSync(work, { recursive: true, force: true });
}

const read = (path) => readFileSync(path, "utf8").replace(/\/\/.*$/gm, "");
const receiver = read(join(sketchFolder, "src/ble/BleReceiver.h"));
const beacons = read(join(sketchFolder, "src/ble/Beacons.h"));
const probe = read(join(here, "../../MSV4/arduino/MSV4_Moisture_BLE_Sleep/MSV4_Moisture_BLE_Sleep.ino"));
const repeater = read(join(here, "../arduino/Treebeard_BLE_Repeater/Treebeard_BLE_Repeater.ino"));
assert.doesNotMatch(receiver, /getAddress/, "The receiver goes by the sensor number, never by who sent the packet.");
assert.match(beacons, /WATER_BEACON_BROADCAST_MS = 8000;/, "RECEIVER_ANSWER_MS in RepeaterCore.h is this plus some slack.");
assert.match(probe, /OTA_ADV_LISTEN_MS = 5000;/, "PROBE_LISTENS_UNTIL_MS in RepeaterCore.h covers these two.");
assert.match(probe, /WATER_LISTEN_MS = 1500;/, "PROBE_LISTENS_UNTIL_MS in RepeaterCore.h covers these two.");
assert.match(repeater, /conn_mode = BLE_GAP_CONN_MODE_NON;/, "Nothing may connect to a repeater and take it for a probe.");
assert.match(repeater, /setPower\(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_ADV\)/, "It sends at +20 dBm.");
const sketch = readSketch().replace(/\/\/.*$/gm, "");
assert.equal((sketch.match(/BLEDevice::init\(/g) || []).length, 1, "The receiver starts Bluetooth only in startBluetooth().");
const start = sketch.slice(sketch.indexOf("bool startBluetooth("), sketch.indexOf("\n}\n", sketch.indexOf("bool startBluetooth(")));
for (const what of ["ADV", "SCAN"])
  assert.match(start, new RegExp(`setPower\\(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_${what}\\)`), "The receiver answers as loud as the repeater sends.");
assert.doesNotMatch(sketch + repeater, /BLEDevice::getPower/, "It returns -128 for +20 dBm.");
console.log("PASS repeater: the receiver and the probe still behave the way it relies on");
