import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { waterLeftHistory } from "./water-left-history.ts";
import type { BalanceRow } from "../receiver-snapshot/water-balance.ts";

const H = 3600000;
const fixture = (name: string) => {
  const dir = new URL("../receiver-snapshot/fixtures/", import.meta.url);
  const src = JSON.parse(readFileSync(new URL(`water-balance-${name}.json`, dir), "utf8"));
  const ref = JSON.parse(readFileSync(new URL(`slope-${name}.json`, dir), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  return { raw, ref, src, first: Math.min(...src.rows.map((r: BalanceRow) => r.hour)) };
};

test("history water left is the rule's own value on one scale, hour by hour (Python reference fixture)", async () => {
  const { raw, ref, src, first } = fixture("sensor11");
  const points = waterLeftHistory(raw, 0, Infinity);
  // Hours the model holds as "paused (return)" are not drawn (as the drying chart).
  const { runBalance } = await import("../receiver-snapshot/water-balance.ts");
  const state = runBalance(src.rows, src.cdAir).state;
  // The Begonia record is one segment: every hour is drawn against its last floor.
  const floors = ref.floors as (number | null)[];
  const final = floors.filter(f => f !== null).at(-1) as number;
  assert.ok(floors.some(f => f !== null && f > final + 0.05), "the fixture's floor drops at least once");
  const expected = (ref.left as (number | null)[]).flatMap((v, i) => v === null || state[i] === "paused (return)" ? [] :
    [{ t: (first + i + 1) * H, v: v - 100 * ((floors[i] as number) - final) / ref.waterLeft.SPAN }]);
  // The last point is the card's number.
  assert.ok(Math.abs(expected.at(-1)!.v - (ref.left as (number | null)[]).filter(v => v !== null).at(-1)!) < 1e-9);
  assert.equal(points.length, expected.length);
  points.forEach((p, k) => {
    assert.equal(p.t, expected[k].t);
    assert.ok(Math.abs(p.v - expected[k].v) <= 0.05 + 1e-9, `${new Date(p.t).toISOString()}: ${p.v} vs ${expected[k].v}`);
  });
  // every step the rule classified is labelled on the first point after it
  const labelled = points.flatMap(p => p.steps ?? []);
  assert.deepEqual(labelled, (ref.events as [number, string, number][]).map(e => e[1]));
});

test("history water left clips to the window and to completed hours", () => {
  const { raw } = fixture("sensor11");
  const all = waterLeftHistory(raw, 0, Infinity);
  const from = all[200].t, until = all[300].t + H / 2;
  const part = waterLeftHistory(raw, from, until);
  assert.ok(part.length > 0 && part[0].t >= from && part[part.length - 1].t <= until);
  // Later waterings can change the display scale. Compare against the
  // same completed hours, and check timestamps against the full record.
  const complete = waterLeftHistory(raw, 0, all[300].t);
  assert.deepEqual(part.map(p => p.t), all.filter(p => p.t >= from && p.t <= until).map(p => p.t));
  assert.deepEqual(part.map(p => p.v), complete.filter(p => p.t >= from).map(p => p.v));
});

test("Board 5's heat excursion stays in Water Left history without starting a step or cycle", async () => {
  const { cycleMarks } = await import("./water-left-history.ts");
  const { balanceRowsFrom, runBalance } = await import("../receiver-snapshot/water-balance.ts");
  const first = Date.parse("2026-12-15T19:00:00Z") / H;
  // Stable in-soil history before the measured Board 5 hours, December 16 from 9 a.m. PST.
  const samples = [
    [12094, 28.155, 21.3, 30430.85, 15.375],
    [11923.5, 28.18, 21.3, 30260.8, 17.625],
    [11522.5, 28.305, 20.45, 29425.85, 23.125],
    [11561, 28.555, 22.4, 28016.95, 24.875],
    [11647.5, 28.62, 22.8, 27509.1, 24.875],
    [11706.5, 28.595, 23.55, 27839.25, 23.625],
    [11683.5, 28.59, 24.05, 28555.5, 22.5],
    [11726.5, 28.435, 23.5, 28669.55, 21.875],
  ];
  const base = [12100, 28.17, 21.3, 30400, 18];
  const balanceRows = [...Array.from({ length: 22 }, () => base), ...samples]
    .map((sample, i) => [first + i, 6, 0, ...sample]);
  const raw = { sensorId: 14, airCdPf: 23.7825, balanceRows };
  const run = runBalance(balanceRowsFrom(raw), raw.airCdPf);
  assert.deepEqual(run.ctx.slice(24, 28), ["soil", "hot", "hot", "soil"]);
  const since = (first + 25) * H;
  const points = waterLeftHistory(raw, since, Infinity);
  assert.deepEqual(points.map(p => p.t), [25, 26, 27, 28, 29, 30].map(i => (first + i) * H));
  assert.ok(points.every(p => p.steps === undefined));
  assert.ok(points.at(-1)!.v < points[0].v);
  assert.deepEqual(cycleMarks(raw, since, Infinity).map(m => m.kind), ["in soil"]);
});

// The hours are the watering model's (where the rule's clock restarts); two sit an hour after the R/C step onset.
test("cycle marks: the Begonia's four waterings and its insertion; a pushed-in blade is not a watering", async () => {
  const { cycleMarks } = await import("./water-left-history.ts");
  const local = (t: number) => new Date(t).toLocaleString("sv-SE", { timeZone: "America/Los_Angeles" }).slice(5, 16);
  const begonia = cycleMarks(fixture("sensor11").raw, 0, Infinity);
  assert.deepEqual(begonia.filter(m => m.kind === "watering").map(m => local(m.t)),
    ["10-18 14:00", "10-27 13:00", "11-05 15:00", "11-14 17:00"]);
  assert.ok(begonia.some(m => m.kind === "in soil"));
  // The push fixture carries soil C directly (a simulated record), so run it as slope.test.ts does.
  const { cycleMarksOfRun } = await import("./water-left-history.ts");
  const { runBalance } = await import("../receiver-snapshot/water-balance.ts");
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-depth-push-s11-10-31-16.json", import.meta.url), "utf8"));
  const pushed = cycleMarksOfRun(runBalance(src.rows, src.cdAir));
  assert.deepEqual(pushed.filter(m => m.kind === "watering").map(m => local(m.t)),
    ["10-18 14:00", "10-27 13:00", "11-05 15:00", "11-14 17:00"]);
  // A watering is only known once the hours after it exist, so the window reaches a day past the last one.
  const window = cycleMarks(fixture("sensor11").raw, begonia[2].t, begonia[3].t + 24 * H);
  // The mark before the window leads, so the page can count days since it.
  assert.deepEqual(window, begonia.slice(1, 4));
});

// 2026-12-15 (maintainer: "stranage single dots in the plots messing up scaling"): sensor 10 drew -63 % on 12-12 from
// a soil-like hour while it sat on the bench between pots (the model held it as "paused (return)"). Real rows,
// fixtures/water-left-stray-s10-12-12.json (sensor 10 from the Alocasia season to 12-13 12:00 PST).
test("history water left leaves out hours the model holds as paused (return)", async () => {
  const src = JSON.parse(readFileSync(new URL("./fixtures/water-left-stray-s10-12-12.json", import.meta.url), "utf8"));
  const { runBalance } = await import("../receiver-snapshot/water-balance.ts");
  const { DEFAULT_AIR_CD_PF, waterLeftHourly } = await import("../receiver-snapshot/slope.ts");
  const run = runBalance(src.rows, DEFAULT_AIR_CD_PF);
  const left = waterLeftHourly(run).left;
  const stray = run.state.flatMap((st, i) => st === "paused (return)" && left[i] !== null ? [i] : []);
  assert.ok(stray.length > 0, "the rule computes a value on such an hour");
  const raw = { sensorId: 10, airCdPf: DEFAULT_AIR_CD_PF, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  const drawn = new Set(waterLeftHistory(raw, 0, Infinity).map(p => p.t));
  for (const i of stray) assert.ok(!drawn.has((run.first + i + 1) * H), "History does not draw it");
});
