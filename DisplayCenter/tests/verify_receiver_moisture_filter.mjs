import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import vm from "node:vm";

const repoRoot = resolve(dirname(fileURLToPath(import.meta.url)), "..");
// Normalize CRLF -> LF: this Windows checkout's working-tree files are CRLF (git core.autocrlf),
// and several regexes below rely on literal "\n\n" appearing back-to-back with nothing in
// between - a stray \r there breaks the match. Normalizing once here, rather than teaching
// every regex to tolerate \r, keeps this file's other patterns simple and correct regardless
// of which line-ending convention a given checkout renders.
const firmware = (
  await readFile(join(repoRoot, "arduino", "Treebeard_ESP32_Display_Runtime", "Treebeard_ESP32_Display_Runtime.ino"), "utf8")
).replace(/\r\n/g, "\n");
const mobileApp = (
  await readFile(join(repoRoot, "arduino", "Treebeard_ESP32_Display_Runtime", "MobileAppPage.h"), "utf8")
).replace(/\r\n/g, "\n");

const scriptBlocks = [...mobileApp.matchAll(/<script>([\s\S]*?)<\/script>/g)];
assert.equal(scriptBlocks.length, 2, "MobileAppPage must contain the vendored QR and application script blocks.");
scriptBlocks.forEach((match, index) => {
  assert.doesNotThrow(
    () => new Function(match[1]),
    `Embedded MobileAppPage script ${index + 1} must remain valid JavaScript.`,
  );
});

// 2026-12-11: the receiver's display filter was removed at the maintainer's request (on a
// 10-minute MSV4 cadence it held a watering back 30-40 minutes). The display shows each reading
// as measured; only an Active MSV3 temperature compensation substitutes its corrected value.
// 2026-12-24: the History tab's copy of the filter, its battery average and its 12 h trend line were
// removed at the maintainer's request too, so History also plots each reading as measured.
assert.doesNotMatch(
  firmware,
  /smoothMoistureForDisplay|MOISTURE_CENTER_WINDOW|moistureFilteredQ8|moistureHoldAboveSinceMs/,
  "The receiver display must not smooth moisture (removed 2026-12-11).",
);
assert.doesNotMatch(
  firmware,
  /moistureStalledWakes|moistureWateringPending|pendingDryDown/,
  "The asymmetric dry-side ratchet state must not come back.",
);
assert.match(
  firmware,
  /const uint16_t displayMoisture = useTemperatureCompensatedPresentation\s*\? temperatureCompensationResult\.equivalentMoisture\s*: moisture;/,
  "The displayed moisture must be the measured (or temperature-compensated) reading itself.",
);
assert.match(
  firmware,
  /portENTER_CRITICAL\(&sensorsMux\);[\s\S]*?if \(reading\.seen && wake == reading\.wake\)[\s\S]*?calibrateRawBattery\(sensorId, \(float\)rawBatteryMv, msv4, wideRaw\)[\s\S]*?reading\.moisture = displayMoisture;[\s\S]*?publishedReading = reading;[\s\S]*?portEXIT_CRITICAL\(&sensorsMux\);/,
  "Duplicate detection, battery calibration, record publication, and queue snapshot must share one sensors lock.",
);
assert.doesNotMatch(
  firmware.match(/void onResult\([\s\S]*?portENTER_CRITICAL\(&sensorsMux\);/)?.[0] ?? "",
  /calibrateRawBattery\(/,
  "Duplicate BLE frames must be rejected before stateful battery calibration.",
);
assert.doesNotMatch(
  mobileApp,
  /smoothMoistureSeries|smoothBatterySeries|smoothingPanel|addExponentialMovingAverageTrend|toggleSmoothedButton/,
  "The History tab must not smooth (removed 2026-12-24).",
);
assert.match(
  mobileApp,
  /const moisturePoints = lastHistoryRows\s*\.filter\(\(r\) => r\.moisture != null\)\s*\.map\(\(r\) => \(\{ t: [^\n]*, v: r\.moisture \}\)\);/,
  "The moisture chart must plot the stored readings themselves.",
);

// One battery point per reading, each from its own voltage: a dip must not leak into its neighbours.
const batterySource = mobileApp.slice(
  mobileApp.indexOf("const BATTERY_CURVE = ["), mobileApp.indexOf("// Exact stored ADC values for charger/harvester"));
const context = {};
vm.createContext(context);
vm.runInContext(`${batterySource}\nthis.series = batteryPercentSeries;`, context);
const volts = (mv, t) => ({ t, rawBatteryMv: mv, rawCharging: false, batteryPercent: 1 });
assert.deepEqual(
  Array.from(context.series([volts(4200, 0), volts(3840, 1), volts(4200, 2), { t: 3, batteryPercent: 42 }, { t: 4 }]),
    (point) => [point.t, point.v]),
  [[0, 100], [1, 50], [2, 100], [3, 42]],
  "Battery percent must be per reading, with the stored percent only where there is no voltage.",
);

console.log("PASS receiver and History both show moisture as measured; battery percent is per reading");
