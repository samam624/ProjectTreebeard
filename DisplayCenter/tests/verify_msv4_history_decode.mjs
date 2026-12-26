// Runs the History page's own MSV4 decoding against synthetic rows.
//
// verify_msv4_packet_abi.mjs proves the source texts agree; this proves the arithmetic. An MSV4
// history row has no fields of its own: it reuses four MSV3 columns, two of them as packed words,
// and the page is the only place they are unpacked for a person to read. The functions are lifted
// out of MobileAppPage.h and executed, so this fails if they stop decoding these rows correctly.
//
// The reference numbers are measurements from board 1 on 2026-10-06 where one exists.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const displayCenterRoot = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const page = await readFile(join(
  displayCenterRoot, "arduino", "Treebeard_ESP32_Display_Runtime", "MobileAppPage.h",
), "utf8");

const start = page.indexOf("const BATTERY_CURVE = [");
const end = page.indexOf("// Battery percent, one point per reading");
assert.ok(start > 0 && end > start, "Could not find the battery/MSV4 helper block in MobileAppPage.h");
const api = new Function(`${page.slice(start, end)};
  return { batteryMvToPercent, msv4BatteryMvToPercent, msv4Diagnostics, msv4RsoilOhm,
           msv4Rsoil25Ohm, msv4DieTempC, msv4IsOpen, isMsv4Row };`)();
// The cloud POST can complete ahead of the receiver. Wait for the saved
// timestamp for this probe, including when another plant resets first.
const resetSource = page.slice(page.indexOf("function checkSavedReset("), page.indexOf("async function resetSensorCalibration("));
const readings = {11: {autoCal: {receiverSlope: {savedResetAt: 99}}}, 13: {autoCal: {receiverSlope: {savedResetAt: 100}}}};
const checkSavedReset = new Function("readings", resetSource + ";return checkSavedReset;")(readings);
const notice = {dataset: {resetSensor: "11", resetAt: "100"}, textContent: "waiting"};
checkSavedReset(notice);
assert.equal(notice.textContent, "waiting");
readings[11].autoCal.receiverSlope.savedResetAt = 100;
checkSavedReset(notice);
assert.match(notice.textContent, /saved on the receiver/);
assert.equal(notice.dataset.resetAt, undefined);

const row = (fields) => ({ moisture_scale: 4, ...fields });

// ---- Battery: R13 4.42M cap (board 5 holds 4108-4124 mV) reads 100 %; full point 4080 mV ----
assert.equal(api.msv4BatteryMvToPercent(4115), 100);
assert.equal(api.msv4BatteryMvToPercent(4080), 100);
assert.equal(api.msv4BatteryMvToPercent(4050), 97);
assert.equal(api.msv4BatteryMvToPercent(3825), 54);
assert.equal(api.msv4BatteryMvToPercent(3800), 46);
assert.equal(api.batteryMvToPercent(3825), 46);
assert.equal(api.msv4BatteryMvToPercent(3369), 0);
assert.equal(api.msv4BatteryMvToPercent(4200), 100);
assert.equal(api.msv4BatteryMvToPercent(3000), 0);

// ---- The packed diagnostics word ----
// The page shows Cm and Cd. The word also carries Cp and the fit residual, which must not leak into
// either. Probe application 262152, board 1 in air through the console: Cm 0, residual 2.29 %,
// Cd 13.01 pF, and no Cp (that firmware does not send it).
const air = 229 * 0x1000000 + 1301 * 0x100000000;
assert.deepEqual(api.msv4Diagnostics(row({ bare_tank_fdc_counts: air })),
  { cmPf: 0, cdPf: 13.01 });
// A row stored by application 262148/262150 (32-bit word): Cp present, Cd absent.
assert.deepEqual(api.msv4Diagnostics(row({ bare_tank_fdc_counts: 0xE5581A36 })),
  { cmPf: 671, cdPf: null });
assert.deepEqual(api.msv4Diagnostics(row({ bare_tank_fdc_counts: 2 ** 48 - 1 })),
  { cmPf: 6553.5, cdPf: 655.35 });
assert.equal(api.msv4Diagnostics(row({ bare_tank_fdc_counts: null })), null);
assert.equal(api.msv4Diagnostics(row({ bare_tank_fdc_counts: 2 ** 48 })), null);
// The same column on an MSV3 row is a tank count and must not be unpacked.
assert.equal(api.msv4Diagnostics({ moisture_scale: 3, bare_tank_fdc_counts: 22480000 }), null);

// ---- Resistance ----
assert.equal(api.msv4RsoilOhm(row({ raw_fdc_counts: 3550 })), 355);
// Corrected to 25 C, drawn beside the measured line: 26.75 C is 1.75 C above reference, +3.5 %.
assert.ok(Math.abs(api.msv4Rsoil25Ohm(row({ raw_fdc_counts: 3550, board_temp_quarter_c: 107 })) - 355 * 1.035) < 1e-9);
assert.equal(api.msv4Rsoil25Ohm(row({ raw_fdc_counts: 3550, board_temp_quarter_c: null })), null);
assert.equal(api.msv4RsoilOhm(row({ raw_fdc_counts: 4000001 })), null);
assert.equal(api.msv4RsoilOhm({ moisture_scale: 3, raw_fdc_counts: 39400000 }), null);

// ---- Open circuit is a state, never a 400 kohm data point ----
const open = row({ raw_fdc_counts: 4000000, board_temp_quarter_c: 93, bare_tank_fdc_counts: air });
assert.equal(api.msv4IsOpen(open), true);
assert.equal(api.msv4Rsoil25Ohm(open), null);
assert.equal(api.msv4IsOpen(row({ raw_fdc_counts: 3550 })), false);
assert.equal(api.msv4IsOpen({ moisture_scale: 3, raw_fdc_counts: 39400000 }), false);
assert.match(page, /historySeries\(\(r\) => \(msv4IsOpen\(r\) \? null : msv4RsoilOhm\(r\)\), msv4Rsoil25Ohm\)/,
  "The resistance card must skip open readings instead of plotting the ceiling.");
assert.match(page, /msv4IsOpen\(r\) \? null : msv4Diagnostics\(r\)\?\.cmPf/,
  "Cm is undefined while nothing conducts and must not be plotted for open readings.");

// ---- Die temperature (raw_moisture_khz on an MSV4 row) ----
assert.equal(api.msv4DieTempC(row({ raw_moisture_khz: 94 })), 23.5);
assert.equal(api.msv4DieTempC(row({ raw_moisture_khz: -22 })), -5.5);
assert.equal(api.msv4DieTempC(row({ raw_moisture_khz: null })), null);
assert.equal(api.msv4DieTempC(row({ raw_moisture_khz: 341 })), null);
// On an MSV2 row that column really is an oscillator frequency.
assert.equal(api.msv4DieTempC({ moisture_scale: 1, raw_moisture_khz: 94 }), null);

// A chart belongs to the probe its rows were loaded for, not to whatever the menu says now.
assert.match(page, /lastHistoryRows = rows;\s*lastHistorySensor = Number\(sensor\);/);

// ---- Reminder line: the card's setting, with the firmware's default, whatever the probe last reported ----
const lineSource = page.slice(page.indexOf("const DEFAULT_REMINDER_LINE"), page.indexOf("function renderWaterLeftHistory"));
const lineFor = (cards, sensor = 12) => new Function("config", lineSource + "return reminderLineFor;")({ cards })(sensor);
const waterLeftHeader = await readFile(join(
  displayCenterRoot, "arduino", "Treebeard_ESP32_Display_Runtime", "src", "watering", "WaterLeft.h"), "utf8");
assert.equal(lineFor([{ sensor: 12, moisture: { auto: true } }]), Number(waterLeftHeader.match(/DEFAULT_LINE = (\d+);/)[1]),
  "History must draw the reminder at the receiver's own default (WaterLeft.h).");
assert.equal(lineFor([]), 10);
assert.equal(lineFor([{ sensor: 12, moisture: { waterLine: 22 } }]), 22);
assert.equal(lineFor([{ sensor: 12, moisture: { waterLine: 90 } }]), 60);
assert.equal(lineFor([{ sensor: 11, moisture: { waterLine: 22 } }, { sensor: 12, moisture: {} }]), 10);
assert.equal(lineFor([{ sensor: 12, moisture: { waterLine: 22, waterDays: 10 } }]), null, "A timer card has no water-left line.");

const script = await readFile(join(
  displayCenterRoot, "..", "MSV4", "research", "common", "msv4_experimental_moisture.py",
), "utf8");
const scriptNumber = (name) => Number(script.match(new RegExp(`^${name} = ([\\d.]+)$`, "m"))?.[1]);

// ---- The sweep the analysis script assumes is the one the probe runs ----
const sketch = await readFile(join(
  displayCenterRoot, "..", "MSV4", "arduino", "MSV4_Moisture_BLE_Sleep", "MSV4_Moisture_BLE_Sleep.ino",
), "utf8");
// The sketch's default R15 is the final configuration's, and so is the script's.
assert.equal(scriptNumber("FITTED_RS_OHM"), Number(sketch.match(/#define MSV4_RS_OHMS (\d+)/)?.[1]));
assert.equal(scriptNumber("SWEEP_CLOCK_HZ"), Number(sketch.match(/constexpr uint32_t FE_CLOCK_HZ = (\d+)UL;/)?.[1]));
assert.deepEqual(script.match(/^SWEEP_DIVISORS = \(([^)]+)\)$/m)?.[1].split(",").map(Number),
  sketch.match(/static const uint16_t SPEC_N\[\] = \{([^}]+)\};/)?.[1].split(",").map(Number));

// ---- The experimental and superseded cards stay off the page (maintainer, 2026-12-24) ----
// "Are there any old experimental moisture metrics on the history tab? I want to clean it up."
assert.doesNotMatch(page, /EXPERIMENTAL|\(experimental|msv4SoilCoupledPf|RelativeResidual|TemperatureCompensatedSection|ReferenceExcess/);

// The help under the resistance chart quotes both corrections.
const waterLeft = await readFile(join(
  displayCenterRoot, "arduino", "Treebeard_ESP32_Display_Runtime", "src", "watering", "WaterLeft.h",
), "utf8");
const percentPerC = (value) => Number((100 * Number(value)).toFixed(2));
assert.ok(page.includes(`takes that out at ${percentPerC(page.match(/const MSV4_EC_TEMPCO_PER_C = ([\d.]+);/)?.[1])}% per °C`));
assert.ok(page.includes(`its own correction: ${percentPerC(waterLeft.match(/double TEMP_K = ([\d.]+);/)?.[1])}% per °C`));

console.log("PASS MSV4 History decoding: battery window, packed diagnostics, both resistances, open state, die temperature and the reminder line");
