// The card and the History page must agree. Runs the receiver's water left (WaterLeft.h, through SlopeLocal.h) and
// the cloud's copy for the History charts (plant-dashboard/water-left-history.ts) on the same recorded pots, as measured
// and with rain, heat, a pulled probe, repeated packets and a silent receiver added, and compares every hour: which soil, last watering,
// the 100 % level and water left.  node DisplayCenter/tests/verify_water_left.mjs   (g++ as verify_slope_local.mjs)
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { cxx, env } from "./slope_host_tools.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const functions = new URL("../../cloud/supabase/functions/", import.meta.url);
const { autoAirCd, runBalance } = await import(new URL("receiver-snapshot/water-balance.ts", functions));
const { DEFAULT_AIR_CD_PF } = await import(new URL("receiver-snapshot/slope.ts", functions));
const { waterLeftOfRun } = await import(new URL("plant-dashboard/water-left-history.ts", functions));

const pots = ["late-watering-s14", "rewet-dry-s13", "rewet-lost-hours-s13", "sensor10", "sensor11"].map(name => {
  const { rows, cdAir } = JSON.parse(readFileSync(new URL(`receiver-snapshot/fixtures/water-balance-${name}.json`, functions), "utf8"));
  return { name, rows, air: cdAir ?? autoAirCd(rows) ?? 15.2 };
});
const stray = JSON.parse(readFileSync(new URL("plant-dashboard/fixtures/water-left-stray-s10-12-12.json", functions), "utf8"));
pots.push({ name: "stray-s10", rows: stray.rows, air: 23.7825 });
// Pots that dry 9 points a day and are rained on every five days, from a trace to a soak, over 1 to 36 h: for the limits
// the recorded pots do not come near.
for (let k = 0; k < 6; k++) {
  const rows = [], after = i => [100, 66, 80, 62, 73, 90, 68, 58, 71, 40, 64, 105][(i * 5 + k * 7) % 12];
  let left = 100;
  for (let h = 0; h < 1500; h++) {
    const rain = Math.floor(h / 120), length = 1 + (rain * 7 + k * 5) % 36;
    left += rain > 0 && h % 120 < length ? Math.max(0, after(rain) - left) / (length - h % 120) : -9 / 24;
    const tip = 21 + 5 * Math.sin(h / 24 * 2 * Math.PI);
    rows.push({ hour: 480000 + h, n: 6, open: 0, y: 20000, cd: 20, cm: 30, tip, rsoil: 3000 * Math.exp(4.25 * (1 - left / 100) - 0.033 * (tip - 20)) });
  }
  pots.push({ name: `rainy-${k}`, rows, air: 15.2 });
}

// Each change starts 120 h into a pot's record.
const at = (rows, h) => rows[0].hour + h;
const changed = (rows, f) => rows.map(r => ({ ...r, ...f(r, r.hour - at(rows, 120)) }));
const wetter = (hours, share) => (r, h) => h < 0 || r.rsoil === null ? {} : { rsoil: r.rsoil * share ** Math.min(1, (h + 1) / hours) };
const CHANGES = {
  "as measured": rows => rows,
  "1 h pour": rows => changed(rows, wetter(1, 0.2)),
  "18 h drizzle": rows => changed(rows, wetter(18, 0.25)),
  "light rain": rows => changed(rows, wetter(3, 0.55)),
  "hot noons": rows => changed(rows, r => r.tip === null || r.rsoil === null ? {} :
    { tip: r.tip + 12 * Math.max(0, Math.sin(r.hour / 24 * 2 * Math.PI)), rsoil: r.rsoil * Math.exp(-0.36 * Math.max(0, Math.sin(r.hour / 24 * 2 * Math.PI))) }),
  "pulled for 5 h": rows => changed(rows, (r, h) => h >= 0 && h < 5 ? { open: 1, rsoil: null } : {}),
  "only repeats for 5 h": rows => changed(rows, (r, h) => h >= 0 && h < 5 ? { open: 0, y: null, cd: null, cm: null, rsoil: null } : {}),
  "silent 40 h": rows => rows.filter(r => r.hour < at(rows, 120) || r.hour >= at(rows, 160)),
  "silent 80 h": rows => rows.filter(r => r.hour < at(rows, 120) || r.hour >= at(rows, 200)),
};
const cases = pots.flatMap(p => Object.entries(CHANGES).map(([how, f]) => ({ name: `${p.name}, ${how}`, air: p.air, rows: f(p.rows).filter(r => r.n) })));

// Two missed settling windows, one after insertion and one after watering.
// Include the case where no settled samples survive and 100% must expire.
for (const cause of ["gap", "heat", "no evidence", "gradual drying"]) {
  const rows = [];
  for (let t = 0; t <= 240; t++) {
    const age = t < 48 ? t : t - 48;
    const blocked = age >= (cause === "no evidence" ? 3 : 11) && age < 24;
    if (blocked && (cause === "gap" || cause === "no evidence")) continue;
    const tip = cause === "heat" && blocked ? 33 : 20;
    const ramp = Math.min(1, Math.max(0, (t - 24) / 95));
    const dry = cause === "gradual drying";
    const rsoil = dry ? (t < 120 ? 1500 + 80500 * ramp : 86000)
      : (t < 48 ? 15000 : 1500 * Math.exp(4.1 * age / 192)) / (1 + 0.02 * (tip - 20));
    const cd = dry ? (t < 120 ? 25 - 8.8 * ramp : 16.1) : 25;
    rows.push({ hour: 480000 + t, n: 6, open: 0, y: 20000, cd, cm: 30, tip, rsoil });
  }
  cases.push({ name: cause, air: 15, rows });
}

const exe = join(mkdtempSync(join(tmpdir(), "water-left-")), "water_left_replay.exe");
execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-o", exe, join(here, "water_left_replay.cpp")], { stdio: "inherit", env });
const input = cases.map((c, k) => [`case${k} ${c.rows.length} ${c.air} 10`,
  ...c.rows.map(r => [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip].map(v => v ?? -100000).join(" "))].join("\n")).join("\n");
const received = execFileSync(exe, ["--hours"], { input, env, maxBuffer: 1 << 28 }).toString().split(/case\d+ 10\r?\n/).slice(1)
  .map(t => t.trim().split(/\r?\n/).map(l => l.split(" ").map(Number)));

let failed = 0, hours = 0, waterings = 0;
// The air Cd of a probe without one of its own must be the same number on both sides.
const header = readFileSync(join(here, "../arduino/Treebeard_ESP32_Display_Runtime/src/watering/Msv4Soil.h"), "utf8");
if (Number(header.match(/DEFAULT_AIR_CD_PF = ([\d.]+);/)?.[1]) !== DEFAULT_AIR_CD_PF) { failed++; console.log("FAIL: DEFAULT_AIR_CD_PF differs"); }
cases.forEach((c, k) => {
  const run = runBalance(c.rows, c.air), cloud = waterLeftOfRun(run);
  const watered = cloud.marks.filter(m => m.kind === "watering").map(m => m.t / 3600000);
  waterings += watered.length;
  const wrong = [];
  if (received[k].length !== c.rows.length) wrong.push(`${received[k].length} hours, expected ${c.rows.length}`);
  for (const [hour, start, wet, floor, left] of received[k]) {
    const i = hour - run.first;
    if (cloud.level[i] === null) continue;       // no level: the receiver keeps showing the last one
    hours++;
    const same = (a, b) => b === null ? Number.isNaN(a) : Math.abs(a - b) < 1e-3;
    const cloudStart = run.first + cloud.stretch[i];
    const last = watered.filter(t => t <= hour && t >= cloudStart).at(-1) ?? -1;
    if (start !== cloudStart || wet !== last || !same(floor, cloud.floor[i]) || !same(left, cloud.left[i]))
      wrong.push(`hour ${i}: receiver soil ${start}, watered ${wet}, 100 % at ${floor}, left ${left}; cloud ${cloudStart}, ${last}, ${cloud.floor[i]}, ${cloud.left[i]}`);
  }
  if (wrong.length) { failed++; console.log(`FAIL ${c.name}: ${wrong.length} wrong\n  ${wrong.slice(0, 3).join("\n  ")}`); }
});
if (hours < 10000 || waterings < 40) { failed++; console.log("FAIL: too little compared"); }
console.log(`${failed ? `FAILED in ${failed} of` : "all"} ${cases.length} records${failed ? "" : " agree"}: ${hours} hours, ${waterings} waterings`);
process.exit(failed ? 1 : 0);
