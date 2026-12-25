import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { historyCharts } from "./drying-history.ts";
import { waterLeftOfRun } from "./water-left-history.ts";
import { autoAirCd, type BalanceRow, runBalance } from "../receiver-snapshot/water-balance.ts";

const H = 3600000;
const fixture = (name: string) => {
  const dir = new URL("../receiver-snapshot/fixtures/", import.meta.url);
  const src = JSON.parse(readFileSync(new URL(`water-balance-${name}.json`, dir), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  return { raw, src };
};

test("first-day gaps and heat recover from settled hours, never from later dry soil", () => {
  for (const cause of ["gap", "heat", "no evidence"]) {
    const rows: BalanceRow[] = [];
    for (let hour = 0; hour <= 240; hour++) {
      const age = hour < 48 ? hour : hour - 48;
      const blocked = age >= (cause === "no evidence" ? 3 : 11) && age < 24;
      if (blocked && cause !== "heat") continue;
      const tip = blocked ? 33 : 20;
      const rsoil = (hour < 48 ? 15000 : 1500 * Math.exp(4.1 * age / 192)) / (1 + 0.02 * (tip - 20));
      rows.push({ hour, n: 6, y: 20000, open: 0, cd: 25, cm: 30, tip, rsoil });
    }
    const rule = waterLeftOfRun(runBalance(rows, 15));
    assert.ok(rule.left[48] !== null && rule.left[48] >= 100, "watering shows immediately, unclamped");
    if (cause === "no evidence") {
      assert.equal(rule.left[48], 100);
      assert.equal(rule.floor[240], null);
      assert.equal(rule.left[72], null, "the provisional value expires after a day");
      assert.equal(rule.left[240], null);
    } else {
      assert.ok(rule.floor[24] !== null && rule.floor[72]! < rule.floor[24]!, cause);
      assert.ok(rule.left[240] !== null && rule.left[240] < 10, cause);
    }
  }
});

test("history water left is one scale per soil and ends on the card's number", () => {
  const { raw, src } = fixture("sensor11");
  const rule = waterLeftOfRun(runBalance(src.rows, src.cdAir ?? autoAirCd(src.rows)));
  const { waterLeft: points } = historyCharts(raw, 0, Infinity);
  const floors = rule.floor.filter(f => f !== null) as number[];
  assert.ok(new Set(floors).size > 1, "the fixture's 100 % level changes at least once");
  assert.ok(Math.abs(points.at(-1)!.v - (rule.left.at(-1) as number)) <= 0.05 + 1e-9);
  // One scale: a point's distance from the last one is its level's, whatever counted as 100 % at the time.
  const levels = rule.level.filter((y, i) => y !== null && rule.stretch[i] === rule.stretch.at(-1)) as number[];
  assert.equal(points.length, levels.length);
  points.forEach((p, k) => assert.ok(Math.abs(p.v - points.at(-1)!.v - 100 * (levels.at(-1)! - levels[k]) / 4.25) <= 0.1 + 1e-9));
});

test("history water left clips to the window and to completed hours", () => {
  const { raw } = fixture("sensor11");
  const { waterLeft: all } = historyCharts(raw, 0, Infinity);
  const from = all[200].t, until = all[300].t + H / 2;
  const { waterLeft: part } = historyCharts(raw, from, until);
  assert.ok(part.length > 0 && part[0].t >= from && part[part.length - 1].t <= until);
  // Later waterings can change the display scale. Compare against the
  // same completed hours, and check timestamps against the full record.
  const { waterLeft: complete } = historyCharts(raw, 0, all[300].t);
  assert.deepEqual(part.map(p => p.t), all.filter(p => p.t >= from && p.t <= until).map(p => p.t));
  assert.deepEqual(part.map(p => p.v), complete.filter(p => p.t >= from).map(p => p.v));
});

test("Board 5's heat excursion stays in Water Left history without starting a step or cycle", async () => {
  const { balanceRowsFrom } = await import("../receiver-snapshot/water-balance.ts");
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
  const { waterLeft: points, cycleMarks } = historyCharts(raw, since, Infinity);
  assert.deepEqual(points.map(p => p.t), [25, 26, 27, 28, 29, 30].map(i => (first + i) * H));
  assert.ok(points.at(-1)!.v < points[0].v);
  assert.deepEqual(cycleMarks.map(m => m.kind), ["in soil"]);
});

test("cycle marks: the Begonia's four waterings and its insertion; only a hard push of the blade adds a line", async () => {
  const local = (t: number) => new Date(t).toLocaleString("sv-SE", { timeZone: "America/Los_Angeles" }).slice(5, 16);
  const begonia = historyCharts(fixture("sensor11").raw, 0, Infinity).cycleMarks;
  assert.deepEqual(begonia.filter(m => m.kind === "watering").map(m => local(m.t)),
    ["10-18 13:00", "10-27 12:00", "11-05 15:00", "11-14 17:00"]);
  assert.ok(begonia.some(m => m.kind === "in soil"));
  // The push fixture carries soil C directly (a simulated record), so run it as slope.test.ts does.
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-depth-push-s11-10-31-16.json", import.meta.url), "utf8"));
  // It cuts the resistance to 59 %, as much as water would: accepted 2026-12-24 (bumps are not sorted out here).
  const pushed = waterLeftOfRun(runBalance(src.rows, src.cdAir)).marks;
  assert.deepEqual(pushed.filter(m => m.kind === "watering").map(m => local(m.t)),
    ["10-18 13:00", "10-27 12:00", "10-31 16:00", "11-05 15:00", "11-14 17:00"]);
  const window = historyCharts(fixture("sensor11").raw, begonia[2].t, begonia[3].t + 24 * H).cycleMarks;
  // The mark before the window leads, so the page can count days since it.
  assert.deepEqual(window, begonia.slice(1, 4));
});

// 2026-12-24 (maintainer: "why was this watering on unsealed not picked up anymore"): sensor 14's 12-11 line vanished
// when its 12-23 23:55 watering was booked late. Every line must show in its own hour and never move or go away.
test("cycle marks: a later watering never moves or removes an earlier line (sensor 14)", async () => {
  const local = (t: number) => new Date(t).toLocaleString("sv-SE", { timeZone: "America/Los_Angeles" }).slice(5, 16);
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-late-watering-s14.json", import.meta.url), "utf8"));
  const marksTo = (n: number) => waterLeftOfRun(runBalance(src.rows.slice(0, n), src.cdAir)).marks.map(m => `${m.kind} ${local(m.t)}`);
  const all = marksTo(src.rows.length);
  assert.deepEqual(all, ["in soil 12-04 22:00", "watering 12-11 18:00", "watering 12-24 00:00"]);
  let shown: string[] = [];
  for (let n = 1; n <= src.rows.length; n++) {
    const now = marksTo(n);
    assert.deepEqual(now.slice(0, shown.length), shown, `after ${n} rows`);
    if (now.length > shown.length) assert.equal(now.at(-1)!.slice(-11), local(src.rows[n - 1].hour * H), "shown in its own hour");
    shown = now;
  }
});

test("cycle marks: water in a pour or in slow rain gets one line; heat, cold, air and more water the same day get none", async () => {
  // Only what the rule reads. null = no readings that hour.
  const marks = (r: (number | null)[], opts: { air?: number[]; tip?: number[] } = {}) => waterLeftOfRun({
    first: 0, hours: r.map((rsoil, i) => ({ n: rsoil === null ? 0 : 6, rsoil, cs: 10, tip: rsoil === null ? null : opts.tip?.[i] ?? 20 })),
    ctx: r.map((v, i) => opts.air?.includes(i) ? "air" : v === null ? "gap" : "soil"),
  } as never).marks.filter(m => m.kind === "watering").map(m => m.t / H);
  const dry = Array(30).fill(40000);
  const wet = Array(60).fill(8000);
  assert.deepEqual(marks([...dry, ...wet]), [30]);
  assert.deepEqual(marks([...dry, 25000, 25000]), [], "not enough water");
  assert.deepEqual(marks([...dry, 30000, 8000]), [31], "the pour began late in the hour before");
  const rain = (hours: number) => Array.from({ length: hours }, (_, i) => 40000 * Math.exp(Math.log(8000 / 40000) * (i + 1) / hours));
  for (const hours of [2, 6, 12, 24]) assert.equal(marks([...dry, ...rain(hours), ...wet]).length, 1, `${hours} h of rain`);
  assert.deepEqual(marks([...dry, ...Array(40).fill(null), 8000]), [70], "the receiver was off");
  assert.deepEqual(marks([...dry, 20000, 20000, 20000, ...wet]), [30], "a second pour the same day");
  assert.deepEqual(marks([40000, 40000, ...wet]), [], "the first day in soil already has its line");
  assert.deepEqual(marks([...dry, 130000, ...wet], { air: [30] }), [], "moved to a wet pot");
  // A day-night swing of 30 C, in moist soil (3 %/C) and in very dry soil that does not follow it.
  const tip = Array.from({ length: 240 }, (_, i) => 10 + 30 * Math.max(0, Math.sin(2 * Math.PI * i / 24)));
  assert.deepEqual(marks(tip.map(t => 9000 * Math.exp(-0.03 * (t - 10))), { tip }), []);
  assert.deepEqual(marks(tip.map(() => 70000), { tip }), []);
});

// 2026-12-15 (maintainer: "stranage single dots in the plots messing up scaling"): sensor 10 drew -63 % on 12-12 from
// a soil-like hour while it sat on the bench between pots (the model held it as "paused (return)"). Real rows,
// fixtures/water-left-stray-s10-12-12.json (sensor 10 from the Alocasia season to 12-13 12:00 PST).
test("history water left leaves out a probe handled on the bench, and draws no line for it", () => {
  const src = JSON.parse(readFileSync(new URL("./fixtures/water-left-stray-s10-12-12.json", import.meta.url), "utf8"));
  const air = 23.7825, run = runBalance(src.rows, air), rule = waterLeftOfRun(run);
  const stray = rule.stretch.flatMap((start, i) => start >= 0 && run.ctx.slice(start, start + 11).includes("air") ? [i] : []);
  assert.ok(stray.length > 0, "the record has such an hour");
  const raw = { sensorId: 10, airCdPf: air, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  const { waterLeft, cycleMarks } = historyCharts(raw, 0, Infinity);
  const drawn = new Set(waterLeft.map(p => p.t));
  const lines = new Set(cycleMarks.map(m => m.t));
  for (const i of stray) {
    assert.ok(!drawn.has((run.first + i + 1) * H), "no point");
    assert.ok(!lines.has((run.first + i) * H), "no line");
  }
});
