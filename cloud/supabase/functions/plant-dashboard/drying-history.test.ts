import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { historyCharts } from "./drying-history.ts";
import type { BalanceRow } from "../receiver-snapshot/water-balance.ts";

const H = 3600000;

test("history without a completed hour returns three empty series", () => {
  const empty = { dryingRate: [], waterLeft: [], cycleMarks: [] };
  assert.deepEqual(historyCharts(undefined, 0, H), empty);
  assert.deepEqual(historyCharts({ sensorId: 11, balanceRows: [[0, 1]] }, 0, H - 1), empty);
});

test("signed 24-hour drop paired hour by hour, previous-day context and complete hours", () => {
  // Cd-air=1, Cm=1/(Csoil-1) gives precisely the desired soil capacitance.
  const check = (direction: number) => {
    const rows = Array.from({ length: 65 }, (_, i) =>
      [i, 6, 0, 12000, 11, 1 / (20 + direction * i / 24 - 1), 10000, 20]);
    const raw = { sensorId: 14, airCdPf: 10, balanceRows: rows };
    const all = historyCharts(raw, 0, 65 * H).dryingRate;
    assert.equal(all[0].t, 48 * H);
    assert.ok(all.every(p => Math.abs(p.v + direction) < 1e-8 && !p.waterNowStart));
    assert.deepEqual(historyCharts(raw, 60 * H, 64.5 * H).dryingRate, all.filter(p => p.t >= 60 * H && p.t <= 64 * H));
    // Fewer than 18 of 24 hours in yesterday's window: no point.
    const missing = rows.filter(r => r[0] < 33 || r[0] > 40);
    assert.ok(!historyCharts({ ...raw, balanceRows: missing }, 0, 65 * H).dryingRate.some(p => p.t === 65 * H));
    // Three missing hours change neither window's centre: each hour is paired with the same hour a day earlier.
    const holes = historyCharts({ ...raw, balanceRows: rows.filter(r => r[0] < 33 || r[0] > 35) }, 0, 65 * H).dryingRate;
    assert.ok(holes.length > 10 && holes.every(p => Math.abs(p.v + direction) < 1e-8));
  };
  check(-1);
  check(1);
});

test("drying rate corrects both daily windows through a heat excursion", () => {
  const rows = Array.from({ length: 76 }, (_, i) => {
    // A heat excursion today and a smaller warm spell in yesterday's comparison window.
    const tip = i >= 50 && i <= 54 ? 29 : i >= 26 && i <= 30 ? 23 : 20;
    const cs = (20 - i / 24) * Math.exp(0.0143 * (tip - 20));
    return [i, 6, 0, 12000, 11, 1 / (cs - 1), 10000, tip];
  });
  const raw = { sensorId: 14, airCdPf: 10, balanceRows: rows };
  const points = historyCharts(raw, 50 * H, 61 * H).dryingRate;
  assert.deepEqual(points.map(p => p.t), Array.from({ length: 12 }, (_, i) => (50 + i) * H));
  assert.ok(points.every(p => Math.abs(p.v - 1) < 1e-8 && !p.waterNowStart));
});

test("a recorded Begonia's three drydowns each start one WATER NOW, slow and with little water left", () => {
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-sensor11.json", import.meta.url), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  const starts = historyCharts(raw, 0, Infinity).dryingRate.filter(p => p.waterNowStart);
  assert.deepEqual(starts.map(p => new Date(p.t).toISOString().slice(0, 10)), ["2026-10-26", "2026-11-04", "2026-11-12"]);
  for (const p of starts) {
    assert.ok(p.ratio !== null && p.ratio <= 0.25);
    assert.ok(p.left !== null && p.left <= 25);
  }
});

test("the drying chart retains the legacy slope state, water left and line", async () => {
  const { runBalance, balanceRowsFrom, autoAirCd } = await import("../receiver-snapshot/water-balance.ts");
  const { slopeHourly, SLOPE, levelOf } = await import("../receiver-snapshot/slope.ts");
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-sensor11.json", import.meta.url), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  for (const line of [null, "30"]) {
    const points = historyCharts(raw, 0, Infinity, line).dryingRate;
    const rows = balanceRowsFrom(raw);
    const run = runBalance(rows, raw.airCdPf ?? autoAirCd(rows));
    const prod = slopeHourly(run, SLOPE, false, levelOf(line));
    assert.ok(points.length > 100);
    for (const p of points) {
      const i = p.t / 3600000 - 1 - run.first;
      assert.equal(p.state, prod.state[i]);
      assert.equal(p.left, prod.left[i]);
      assert.equal(p.line, levelOf(line));
    }
    const starts = points.filter(p => p.waterNowStart);
    assert.ok(starts.length >= 1);
    for (const p of starts) assert.ok(p.state === "water now" || p.state === "overdue");
  }
});
