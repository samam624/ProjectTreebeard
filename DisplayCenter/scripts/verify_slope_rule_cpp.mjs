// The receiver's on-board slope rule (arduino/Treebeard_ESP32_Display_Runtime/SlopeRule.h) against
// the cloud's (cloud/supabase/functions/receiver-snapshot/slope.ts), on every cloud fixture:
//  - hour by hour: state, display percent and ratio over each whole record;
//  - status and display bounds with the record cut every 5 hours (status of a record that ends there),
//    at three readings (the record's own last number, 60 and 65535).
// Compiles SlopeRule.h on the host with g++ (C:/msys64/ucrt64/bin/g++.exe, or $CXX / PATH).
//   node DisplayCenter/scripts/verify_slope_rule_cpp.mjs
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { autoAirCd, runBalance } from "../../cloud/supabase/functions/receiver-snapshot/water-balance.ts";
import { applyWaterDays, DEFAULT_AIR_CD_PF, levelOf, SLOPE, slopeBounds, slopeHourly, slopeStatus } from "../../cloud/supabase/functions/receiver-snapshot/slope.ts";

const here = dirname(fileURLToPath(import.meta.url));
const fixtureDir = resolve(here, "../../cloud/supabase/functions/receiver-snapshot/fixtures");
const cxx = process.env.CXX ?? (existsSync("C:/msys64/ucrt64/bin/g++.exe") ? "C:/msys64/ucrt64/bin/g++.exe" : "g++");
const work = mkdtempSync(join(tmpdir(), "slope-cpp-"));
const exe = join(work, process.platform === "win32" ? "slope_rule_host_test.exe" : "slope_rule_host_test");
execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-result", "-o", exe, join(here, "slope_rule_host_test.cpp")],
  { stdio: "inherit", env: { ...process.env, PATH: `C:/msys64/ucrt64/bin;${process.env.PATH}` } });

// The global air Cd fallback (2026-12-09) must be the same number on both sides.
{
  const h = readFileSync(resolve(here, "../arduino/Treebeard_ESP32_Display_Runtime/SlopeRule.h"), "utf8");
  const m = h.match(/static const double DEFAULT_AIR_CD_PF = ([0-9.]+);/);
  assert.ok(m && Number(m[1]) === DEFAULT_AIR_CD_PF, `SlopeRule.h DEFAULT_AIR_CD_PF ${m?.[1]} vs slope.ts ${DEFAULT_AIR_CD_PF}`);
}

const files = readdirSync(fixtureDir).filter((f) => f.startsWith("water-balance-") && f.endsWith(".json"));
assert.ok(files.length >= 10, `found ${files.length} fixtures`);
const tok = (x) => (x === null || x === undefined ? "NA" : String(x));
// Synthetic disturbances on the real records, so the splice / return / air / pre-teaching paths are
// compared too (the cloud fixtures barely reach them): pulls into air, missing hours short and past
// the splice limit, knocks, an early rise without a contact-capacitance rise, and hot spells.
const clone = (rows) => rows.map((r) => ({ ...r }));
const airAt = (rows, from, hours) => {
  for (let k = from; k < Math.min(rows.length, from + hours); k++) Object.assign(rows[k], { open: 1, y: null, cm: 0, rsoil: null });
  return rows;
};
const dropAt = (rows, from, hours) => rows.filter((_, k) => k < from || k >= from + hours);
const knockAt = (rows, from, dy, dcd) => {
  for (let k = from; k < rows.length; k++) {
    if (rows[k].y !== null) rows[k].y += dy;
    if (rows[k].cd !== null && rows[k].cd !== undefined) rows[k].cd += dcd;
  }
  return rows;
};
const hotAt = (rows, from, hours) => {
  for (let k = from; k < Math.min(rows.length, from + hours); k++) if (rows[k].tip !== null) rows[k].tip += 9;
  return rows;
};
const variants = [];
for (const base of ["water-balance-sensor10.json", "water-balance-sensor11.json", "water-balance-sensor14.json"]) {
  if (!files.includes(base)) continue;
  const src = JSON.parse(readFileSync(join(fixtureDir, base), "utf8"));
  const n = src.rows.length;
  const at = (f) => Math.max(1, Math.floor(n * f));
  const mk = (tag, rows) => variants.push({ name: `${base.replace(".json", "")}-${tag}`, cdAir: src.cdAir, rows, cutStep: 7 });
  mk("air20h", airAt(clone(src.rows), at(0.4), 20));
  mk("airshort", airAt(airAt(airAt(clone(src.rows), at(0.3), 4), at(0.55), 6), at(0.8), 5));
  mk("gap30h", dropAt(clone(src.rows), at(0.6), 30));
  mk("gap70h", dropAt(clone(src.rows), at(0.5), 70));
  mk("knockup", knockAt(clone(src.rows), at(0.35), 3000, 0.6));
  mk("knockdown", knockAt(clone(src.rows), at(0.65), -2500, -0.4));
  mk("earlyrise", knockAt(clone(src.rows), at(0.08), 2200, 0));
  mk("hot", hotAt(hotAt(clone(src.rows), at(0.45), 5), at(0.7), 3));
  mk("air-then-gap", dropAt(airAt(clone(src.rows), at(0.25), 10), at(0.5), 20));
  // One soil hour inside a long absence, and a return broken off after an hour (2026-12-14).
  const blip = dropAt(clone(src.rows), at(0.5), 90);
  blip.splice(at(0.5), 0, { ...src.rows[at(0.5) + 45] });
  mk("blip-in-gap", blip);
  mk("broken-return", airAt(airAt(clone(src.rows), at(0.3), 30), at(0.3) + 31, 25));
  // Soil drying down toward air, slowly and in jumps, and a long dry pot nobody waters (2026-12-14).
  const cd0 = src.cdAir ?? autoAirCd(src.rows) ?? DEFAULT_AIR_CD_PF;
  for (const [tag, rEnd, csEnd] of [["dryout-a", 52000, 2.5], ["dryout-b", 100000, 1.1], ["dryout-c", 128000, 0.3]]) {
    const rows = clone(src.rows);
    for (let k = at(0.5); k < at(0.5) + 60 && k < n; k++) {
      const f = Math.min(1, (k - at(0.5) + 1) / 50);
      Object.assign(rows[k], { open: 0, y: 9000, cm: 15, rsoil: 20000 * (rEnd / 20000) ** f });
      if (rows[k].cs !== undefined) rows[k].cs = 7 + (csEnd - 7) * f; else rows[k].cd = cd0 + 7 + (csEnd - 7) * f;
    }
    mk(tag, rows);
  }
  const still = clone(src.rows.slice(at(0.5), at(0.5) + 24));
  mk("unwatered", Array.from({ length: 480 }, (_, k) => ({ ...still[k % 24], hour: src.rows[0].hour + k })));
  // No air reference of its own (no stored value, record starts in soil): the global default.
  const dry = (r) => (r.open ?? 0) >= 0.5 || r.y === null || (r.rsoil !== null && r.rsoil !== undefined && r.rsoil > 50000);
  let first = 0;
  while (first < n && dry(src.rows[first])) first++;
  variants.push({ name: `${base.replace(".json", "")}-noair`, cdAir: null, rows: clone(src.rows.slice(first)), cutStep: 7 });
}
const cases = [
  ...files.map((file) => {
    const src = JSON.parse(readFileSync(join(fixtureDir, file), "utf8"));
    return { name: file, cdAir: src.cdAir, rows: src.rows, cutStep: 5 };
  }),
  ...variants,
];

let input = "";
const expected = [];
let timers = 0;
for (const { name: file, cdAir, rows, cutStep } of cases) {
  const src = { cdAir };
  input += `CASE ${file} ${tok(src.cdAir)} ${rows.length}\n`;
  for (const r of rows) {
    const csGiven = r.cs !== undefined;
    input += [r.hour, r.n, tok(r.open), tok(r.y), tok(r.cd), tok(r.cm), tok(r.rsoil), tok(r.tip), csGiven ? 1 : 0, csGiven ? tok(r.cs) : "NA"].join(" ") + "\n";
  }
  expected.push({ kind: "C", name: file });
  input += "HOURLY\n";
  const sl = slopeHourly(runBalance(rows, src.cdAir === null ? (autoAirCd(rows) ?? DEFAULT_AIR_CD_PF) : src.cdAir));
  for (let i = 0; i < sl.state.length; i++) expected.push({ kind: "H", file, i, state: sl.state[i], percent: sl.percent[i], ratio: sl.ratio[i], left: sl.left[i] });
  // 2026-12-15: a card's own water-now line (35 %), as SlopeLocal.h and the cloud run it
  input += "LINE 35\n";
  const s35 = slopeHourly(runBalance(rows, src.cdAir === null ? (autoAirCd(rows) ?? DEFAULT_AIR_CD_PF) : src.cdAir), SLOPE, false, levelOf(35));
  for (let i = 0; i < s35.state.length; i++) expected.push({ kind: "L", file, i, state: s35.state[i], percent: s35.percent[i] });
  const cuts = [];
  for (let cut = 1; cut < rows.length; cut += cutStep) cuts.push(cut);
  cuts.push(rows.length);
  for (const cut of cuts) {
    const part = rows.slice(0, cut);
    const nowHour = part[part.length - 1].hour + (cut % 3);
    const lastY = [...part].reverse().find((r) => r.y !== null)?.y ?? null;
    for (const R of [lastY === null ? null : Math.round(lastY), 60, 65535]) {
      input += `STATUS ${cut} ${nowHour} ${tok(R)}\n`;
      const st = slopeStatus(part, src.cdAir, nowHour);
      expected.push({ kind: "S", file, cut, R, st, bounds: slopeBounds(st, R) });
    }
    // 2026-12-17: the watering timer at 1, 3 and 7 days, at the record's own last reading
    const R = lastY === null ? null : Math.round(lastY);
    for (const days of [1, 3, 7]) {
      input += `TIMER ${cut} ${nowHour} ${tok(R)} ${days}\n`;
      const st = applyWaterDays(slopeStatus(part, src.cdAir, nowHour), days, nowHour);
      expected.push({ kind: "S", file, cut, R, st, bounds: slopeBounds(st, R), timer: days });
      timers++;
    }
  }
}
input += "END\n";

const out = execFileSync(exe, { input, encoding: "utf8", maxBuffer: 512 * 1024 * 1024 }).trim().split(/\r?\n/);
assert.equal(out.length, expected.length, "one answer per question");
const close = (a, b) => (a === null && b === null) || (a !== null && b !== null && Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b)));
const n = (t) => (t === "NA" ? null : Number(t));
const bad = [];
let hourly = 0;
let statuses = 0;
for (let k = 0; k < out.length; k++) {
  const e = expected[k];
  const f = out[k].split(" ");
  if (e.kind === "C") {
    assert.equal(f[1], e.name);
    continue;
  }
  if (e.kind === "H") {
    hourly++;
    // "water now" is one word pair in the TS; the C++ prints it as two tokens
    const got = f.slice(2).join(" ").match(/^(learning|ok|water now|overdue) (\S+) (\S+) (\S+)$/);
    if (!got || got[1] !== e.state || !close(n(got[2]), e.percent) || !close(n(got[3]), e.ratio) || !close(n(got[4]), e.left)) {
      bad.push(`${e.file} hour ${e.i}: C++ "${out[k]}" vs TS ${e.state} ${e.percent} ${e.ratio} ${e.left}`);
    }
    continue;
  }
  if (e.kind === "L") {
    hourly++;
    const got = f.slice(2).join(" ").match(/^(learning|ok|water now|overdue) (\S+)$/);
    if (!got || got[1] !== e.state || !close(n(got[2]), e.percent)) {
      bad.push(`${e.file} line 35 hour ${e.i}: C++ "${out[k]}" vs TS ${e.state} ${e.percent}`);
    }
    continue;
  }
  statuses++;
  const line = out[k].replace("waiting for a watering", "waiting_for_a_watering").replace("no air reference", "no_air_reference")
    .replace("out of the soil", "out_of_the_soil").replace("paused (return)", "paused_(return)").replace("never in soil", "never_in_soil")
    .replace("no hours", "no_hours").replace(/ water now /, " water_now ");
  const g = line.split(" ");
  const st = e.st;
  const want = [
    st.ready ? "1" : "0", st.reason.replace(/ /g, "_"), st.learning ? "1" : "0", st.uncertain ? "1" : "0",
    st.outOfSoil ? "1" : "0",
    st.ready ? st.verdict.replace(/ /g, "_") : "NA",
  ];
  const nums = [st.percent, st.ratio, st.lastWateredHour, st.hoursSinceWatering, st.cdAir, st.waterLeft];
  const okHead = want.every((w, j) => g[2 + j] === w);
  const okNums = nums.every((v, j) => close(n(g[8 + j]), v));
  const b = e.bounds;
  const okBounds = b === null ? g[14] === "NA" && g[15] === "NA" : Number(g[14]) === b.dry && Number(g[15]) === b.wet;
  if (!okHead || !okNums || !okBounds) {
    bad.push(`${e.file} cut ${e.cut} R ${e.R}: C++ "${out[k]}" vs TS ${JSON.stringify({ ...st, bounds: b })}`);
  }
}
assert.equal(bad.length, 0, `${bad.length} mismatches:\n${bad.slice(0, 8).join("\n")}`);
console.log(`SlopeRule.h matches slope.ts: ${files.length} records + ${variants.length} disturbed copies, ${hourly} hours, ${statuses} statuses with bounds (${timers} through the watering timer)`);
