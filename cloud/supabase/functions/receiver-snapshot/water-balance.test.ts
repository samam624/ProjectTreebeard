// Parity: water-balance.ts must give the reference replay's state and balance in every hour of
// every exported record (MSV4/research/common/msv4_watering_model.py --export-parity <this fixtures dir>).
// Run: node --test supabase/functions/receiver-snapshot/water-balance.test.ts  (from cloud/)
import { test } from "node:test";
import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import {
  autoAirCd, balanceAutoCalRow, balanceBounds, balanceStatus, BALANCE, runBalance, type BalanceRow,
} from "./water-balance.ts";

const here = dirname(fileURLToPath(import.meta.url));
const fixtureDir = join(here, "fixtures");
const fixtures = readdirSync(fixtureDir).filter((f) => f.startsWith("water-balance-") && f.endsWith(".json"));

type Fixture = { name: string; cdAir: number | null; autoCdAir: number | null; rows: BalanceRow[]; state: string[]; balance: (number | null)[] };

test("there are parity fixtures", () => {
  assert.ok(fixtures.length >= 4, `found ${fixtures.length}`);
});

for (const file of fixtures) {
  test(`parity hour by hour: ${file}`, () => {
    const fx = JSON.parse(readFileSync(join(fixtureDir, file), "utf-8")) as Fixture;
    const auto = autoAirCd(fx.rows);
    if (fx.cdAir === null) {
      assert.equal(auto === null, fx.autoCdAir === null, "auto air presence");
      if (auto !== null) assert.ok(Math.abs(auto - (fx.autoCdAir as number)) < 1e-9, `auto air ${auto} vs ${fx.autoCdAir}`);
    }
    const run = runBalance(fx.rows, fx.cdAir === null ? auto : fx.cdAir);
    assert.equal(run.state.length, fx.state.length, "hours");
    const bad: string[] = [];
    for (let i = 0; i < fx.state.length; i++) {
      const b = run.balance[i];
      const e = fx.balance[i];
      const balanceOk = (b === null && e === null) || (b !== null && e !== null && Math.abs(b - e) < 1e-6);
      if (run.state[i] !== fx.state[i] || !balanceOk) {
        bad.push(`hour ${i} (${run.first + i}): ${run.state[i]} ${b} vs ${fx.state[i]} ${e}`);
      }
    }
    assert.deepEqual(bad.slice(0, 5), [], `${bad.length} hours differ`);
  });
}

test("bounds give the receiver's percent at the latest reading", () => {
  const status = {
    ready: true, reason: "ok", learning: false, uncertain: false, fraction: 0.5, verdict: "ok",
    percent: ((0.5 - BALANCE.F_OPEN) / (1 - BALANCE.F_OPEN)) * 100, step: 5400, usualIntervalHours: 198,
    lastWateredHour: 0, hoursSinceWatering: 90, soonerThanUsual: false, cdAir: 13.7, cdAirSource: "auto" as const, waterings: [],
  };
  const b = balanceBounds(status, 17000);
  assert.ok(b);
  const pct = ((17000 - b.dry) * 100) / (b.wet - b.dry);
  assert.ok(Math.abs(pct - (status.percent as number)) < 0.1, `percent ${pct}`);
  // overdue maps to the receiver's -21 % danger line, water now to 0 %
  assert.ok(Math.abs(((BALANCE.F_OVERDUE - BALANCE.F_OPEN) / (1 - BALANCE.F_OPEN)) * 100 + 21.08) < 0.01);
  assert.equal(balanceBounds({ ...status, ready: false }, 17000), null);
  assert.equal(balanceBounds(status, null), null);
  for (const pct of [0, -0.17, -20.9]) {
    const bounds = balanceBounds({ ...status, verdict: "water now", percent: pct }, 17000);
    assert.ok(bounds);
    const shown = Math.round((17000 - bounds.dry) * 100 / (bounds.wet - bounds.dry));
    assert.ok(shown >= -20 && shown <= -1, `displayed ${shown} at ${pct}%`);
  }
  assert.equal(balanceBounds({ ...status, verdict: "overdue", percent: -30 }, 65535), null);
});

test("status: a probe that has not learned says so and gives no advice", () => {
  const fx = JSON.parse(readFileSync(join(fixtureDir, "water-balance-sensor14.json"), "utf-8")) as Fixture;
  const last = fx.rows[fx.rows.length - 1].hour;
  const s = balanceStatus(fx.rows, null, last);
  assert.equal(s.ready, false);
  assert.equal(s.learning, true);
  assert.equal(s.cdAirSource, "auto");
  assert.equal(balanceBounds(s, 13000), null);
});

test("status: the Alocasia record answers at its last hour, and the note is display-only", () => {
  const fx = JSON.parse(readFileSync(join(fixtureDir, "water-balance-sensor10.json"), "utf-8")) as Fixture;
  const last = fx.rows[fx.rows.length - 1].hour;
  const s = balanceStatus(fx.rows, null, last);
  assert.equal(s.ready, true);
  assert.ok(s.fraction !== null && s.usualIntervalHours !== null && Math.abs(s.usualIntervalHours - 198) < 1);
  // soonerThanUsual never changes the verdict
  assert.equal(s.verdict, s.fraction <= BALANCE.F_OVERDUE ? "overdue" : s.fraction <= BALANCE.F_OPEN ? "water now" : "ok");
  // later with no new readings: the balance keeps drying
  const later = balanceStatus(fx.rows, null, last + 48);
  assert.ok((later.fraction as number) < (s.fraction as number));
});

function displayRow(rows: BalanceRow[], cdAir: number | null, nowHour = rows.at(-1)!.hour) {
  return balanceAutoCalRow({
    sensorId: 10,
    airCdPf: cdAir,
    latestMoisture: rows.at(-1)!.y,
    balanceRows: rows.map((r) => [r.hour, r.n, r.open, r.y, r.cd, r.cm, r.rsoil, r.tip]),
  }, nowHour * 3600000, true);
}

function assertHeld(row: ReturnType<typeof displayRow>) {
  assert.equal(row.uncertain, true);
  assert.equal(row.ready, false);
  assert.equal(row.region, false);
  assert.deepEqual([row.dryBound, row.wetBound], [0, 0]);
  assert.equal(row.soonerThanUsual, false);
  assert.ok("balanceVerdict" in row && row.balanceVerdict === null);
}

test("display holds the old pot's verdict until the return is classified", () => {
  const fx: Fixture = JSON.parse(readFileSync(join(fixtureDir, "water-balance-sensor10.json"), "utf8"));
  const overdueHour = fx.rows[0].hour + fx.state.indexOf("overdue");
  const beforeGap = fx.rows.filter((r) => r.hour <= overdueHour);
  assert.equal(displayRow(beforeGap, fx.cdAir).ready, true);
  const sample = beforeGap.at(-1)!;
  const inAir = { ...sample, hour: sample.hour + 1, open: 1, y: null };
  assertHeld(displayRow([...beforeGap, inAir], fx.cdAir));
  for (const gap of [4, 95]) {
    const rows = [...beforeGap];
    const firstReturn = sample.hour + gap + 1;
    for (let h = 0; h < BALANCE.RETURN_SETTLE_H; h++) {
      rows.push({ ...sample, hour: firstReturn + h });
      assertHeld(displayRow(rows, fx.cdAir));
    }
    // Neither elapsed time nor an intervening hot reading resolves a pending return.
    assertHeld(displayRow(rows, fx.cdAir, firstReturn + 24));
    assertHeld(displayRow([...rows, { ...sample, hour: firstReturn + 3, tip: 45 }], fx.cdAir));
    rows.push({ ...sample, hour: firstReturn + BALANCE.RETURN_SETTLE_H });
    const resolved = displayRow(rows, fx.cdAir);
    assert.equal(resolved.ready, gap <= BALANCE.SPLICE_MAX_GAP_H);
    assert.equal(resolved.uncertain, gap > BALANCE.SPLICE_MAX_GAP_H);
  }
});

test("display waits for the post-watering settling window and resumes on a usable hour", () => {
  const fx: Fixture = JSON.parse(readFileSync(join(fixtureDir, "water-balance-sensor10.json"), "utf8"));
  const start = fx.state.indexOf("settling");
  assert.ok(start >= 0);
  const end = fx.state.findIndex((s, i) => i > start && s !== "settling");
  assert.ok(end > start);
  for (const i of [start, end - 1]) {
    const rows = fx.rows.filter((r) => r.hour <= fx.rows[0].hour + i);
    const row = displayRow(rows, fx.cdAir);
    assertHeld(row);
    assert.ok(row.lastWateredAtMs !== null);
  }
  assert.equal(displayRow(fx.rows.filter((r) => r.hour <= fx.rows[0].hour + end), fx.cdAir).ready, true);
});
