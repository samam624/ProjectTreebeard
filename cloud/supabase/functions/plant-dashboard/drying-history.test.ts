import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { dryingHistory } from "./drying-history.ts";
import type { BalanceRow } from "../receiver-snapshot/water-balance.ts";

const H = 3600000;

test("signed 24-hour drop paired hour by hour, previous-day context and complete hours", () => {
  // Cd-air=1, Cm=1/(Csoil-1) gives precisely the desired soil capacitance.
  const check = (direction: number) => {
    const rows = Array.from({ length: 65 }, (_, i) =>
      [i, 6, 0, 12000, 11, 1 / (20 + direction * i / 24 - 1), 10000, 20]);
    const raw = { sensorId: 14, airCdPf: 10, balanceRows: rows };
    const all = dryingHistory(raw, 0, 65 * H);
    assert.equal(all[0].t, 48 * H);
    assert.ok(all.every(p => Math.abs(p.v + direction) < 1e-8 && !p.fired));
    assert.deepEqual(dryingHistory(raw, 60 * H, 64.5 * H), all.filter(p => p.t >= 60 * H && p.t <= 64 * H));
    // Fewer than 18 of 24 hours in yesterday's window: no point.
    const missing = rows.filter(r => r[0] < 33 || r[0] > 40);
    assert.ok(!dryingHistory({ ...raw, balanceRows: missing }, 0, 65 * H).some(p => p.t === 65 * H));
    // Three missing hours change neither window's centre: each hour is paired with the same hour a day earlier.
    const holes = dryingHistory({ ...raw, balanceRows: rows.filter(r => r[0] < 33 || r[0] > 35) }, 0, 65 * H);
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
  const points = dryingHistory(raw, 50 * H, 61 * H);
  assert.deepEqual(points.map(p => p.t), Array.from({ length: 12 }, (_, i) => (50 + i) * H));
  assert.ok(points.every(p => Math.abs(p.v - 1) < 1e-8 && !p.fired));
});

test("a recorded Begonia drydown confirms three refills and resets the preview on watering", () => {
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-sensor11.json", import.meta.url), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  const points = dryingHistory(raw, 0, Infinity);
  const starts = points.filter((p, i) => p.fired && !points[i - 1]?.fired);
  assert.deepEqual(starts.map(p => new Date(p.t).toISOString()), [
    "2026-10-25T19:00:00.000Z", "2026-11-03T14:00:00.000Z", "2026-11-12T13:00:00.000Z",
  ]);
  for (const p of starts) {
    assert.ok(p.remaining !== null && p.remaining <= 0.25);
    assert.ok(p.ratio !== null && p.ratio <= 0.2);
  }
});

test("each point carries the production rule's state, water left and the card's line", async () => {
  const { runBalance, balanceRowsFrom, autoAirCd } = await import("../receiver-snapshot/water-balance.ts");
  const { slopeHourly, SLOPE, levelOf } = await import("../receiver-snapshot/slope.ts");
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-sensor11.json", import.meta.url), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  for (const line of [null, "30"]) {
    const points = dryingHistory(raw, 0, Infinity, line);
    const rows = balanceRowsFrom(raw);
    const run = runBalance(rows, raw.airCdPf ?? autoAirCd(rows));
    const prod = slopeHourly(run, SLOPE, false, levelOf(line));      // exactly what the card runs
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
