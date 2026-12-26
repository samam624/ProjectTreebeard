import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { historyCharts } from "./drying-history.ts";
import { balanceRowsFrom, autoAirCd, runBalance, type BalanceRow } from "../receiver-snapshot/water-balance.ts";
import { SLOPE, slopeHourly } from "../receiver-snapshot/slope.ts";

const H = 3600000;

test("history without a completed hour returns three empty series", () => {
  const empty = { dryingRate: [], waterLeft: [], cycleMarks: [] };
  assert.deepEqual(historyCharts(undefined, 0, H), empty);
  assert.deepEqual(historyCharts({ sensorId: 11, balanceRows: [[0, 1]] }, 0, H - 1), empty);
});

test("a pot that dries at one speed: 100 % from two days in, whatever part of it is asked for", () => {
  // Cd-air = 1, so Cm = 1 / (Csoil - 1) gives the soil capacitance wanted: 1 pF less every day.
  const rows = Array.from({ length: 96 }, (_, i) => [i, 6, 0, 12000, 11, 1 / (20 - i / 24 - 1), 10000, 20]);
  const raw = { sensorId: 14, airCdPf: 10, balanceRows: rows };
  const all = historyCharts(raw, 0, 96 * H).dryingRate;
  assert.deepEqual(all, Array.from({ length: 49 }, (_, k) => ({ t: (48 + k) * H, ratio: 1 })));
  assert.deepEqual(historyCharts(raw, 60 * H, 64.5 * H).dryingRate, all.filter(p => p.t >= 60 * H && p.t <= 64 * H));
  // No point in the hours the receiver heard nothing.
  const heard = historyCharts({ ...raw, balanceRows: rows.filter(r => r[0] < 70 || r[0] > 75) }, 0, 96 * H).dryingRate;
  assert.ok(heard.length > 20 && !heard.some(p => p.t > 70 * H && p.t <= 76 * H));
});

test("a recorded Begonia: the speed of slope.ts, only the two fields the page reads, starting again at each watering", () => {
  const src = JSON.parse(readFileSync(new URL("../receiver-snapshot/fixtures/water-balance-sensor11.json", import.meta.url), "utf8"));
  const raw = { sensorId: 11, airCdPf: src.cdAir, balanceRows: src.rows.map((r: BalanceRow) =>
    [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]) };
  const { dryingRate: points, cycleMarks } = historyCharts(raw, 0, Infinity);
  const rows = balanceRowsFrom(raw);
  const run = runBalance(rows, raw.airCdPf ?? autoAirCd(rows));
  const { ratio } = slopeHourly(run, SLOPE, true);
  assert.ok(points.length > 500);
  for (const p of points) {
    assert.deepEqual(Object.keys(p), ["t", "ratio"]);
    assert.ok(Math.abs(p.ratio - (ratio[p.t / H - 1 - run.first] as number)) <= 0.00005);
  }
  const waterings = cycleMarks.filter(m => m.kind === "watering").map(m => m.t);
  assert.ok(waterings.length >= 4);
  for (const t of waterings) assert.ok(!points.some(p => p.t > t + 2 * H && p.t <= t + 46 * H), "no speed in the first two days");
  for (let k = 1; k < waterings.length; k++) {
    const cycle = points.filter(p => p.t > waterings[k - 1] && p.t <= waterings[k]);
    if (cycle.length > 72) assert.ok(Math.max(...cycle.map(p => p.ratio)) === 1 && cycle.at(-1)!.ratio < 0.25);
  }
});
