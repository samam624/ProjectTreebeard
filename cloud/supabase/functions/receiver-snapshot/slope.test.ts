// Parity: slope.ts must give the reference rule's state, display percent and ratio in every hour of
// every exported record (MSV4/scripts/msv4_slope_rule.py --export-parity <this fixtures dir>). Each
// slope-<name>.json names the water-balance-<name>.json whose rows it was computed from.
// Run: node --test supabase/functions/receiver-snapshot/slope.test.ts  (from cloud/)
import { test } from "node:test";
import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { autoAirCd, runBalance, type BalanceRow } from "./water-balance.ts";
import { DEFAULT_AIR_CD_PF, SLOPE, slopeAutoCalRow, slopeBounds, slopeHourly, slopeStatus, type SlopeStatus } from "./slope.ts";

const here = dirname(fileURLToPath(import.meta.url));
const fixtureDir = join(here, "fixtures");
const fixtures = readdirSync(fixtureDir).filter((f) => f.startsWith("slope-") && f.endsWith(".json"));

type Rows = { cdAir: number | null; rows: BalanceRow[] };
type Fixture = { name: string; rowsFrom: string; slope: typeof SLOPE; state: string[]; percent: (number | null)[]; ratio: (number | null)[] };

const load = (file: string) => {
  const fx = JSON.parse(readFileSync(join(fixtureDir, file), "utf-8")) as Fixture;
  const src = JSON.parse(readFileSync(join(fixtureDir, fx.rowsFrom), "utf-8")) as Rows;
  return { fx, src };
};
const close = (a: number | null, b: number | null) => (a === null && b === null) || (a !== null && b !== null && Math.abs(a - b) < 1e-6);

test("there are slope parity fixtures", () => {
  assert.ok(fixtures.length >= 4, `found ${fixtures.length}`);
});

for (const file of fixtures) {
  test(`parity hour by hour: ${file}`, () => {
    const { fx, src } = load(file);
    assert.deepEqual(fx.slope, SLOPE, "constants match the reference");
    const run = runBalance(src.rows, src.cdAir === null ? autoAirCd(src.rows) : src.cdAir);
    const sl = slopeHourly(run);
    assert.equal(sl.state.length, fx.state.length, "hours");
    const bad: string[] = [];
    for (let i = 0; i < fx.state.length; i++) {
      if (sl.state[i] !== fx.state[i] || !close(sl.percent[i], fx.percent[i]) || !close(sl.ratio[i], fx.ratio[i])) {
        bad.push(`hour ${i}: ${sl.state[i]} ${sl.percent[i]} ${sl.ratio[i]} vs ${fx.state[i]} ${fx.percent[i]} ${fx.ratio[i]}`);
      }
    }
    assert.equal(bad.length, 0, bad.slice(0, 5).join("\n"));
  });
}

test("the Begonia record fires on days 6.5, 6.6 and 6.4 and is overdue 48 h later", () => {
  const { fx } = load("slope-sensor11.json");
  const fires: number[] = [];
  for (let i = 1; i < fx.state.length; i++) if (fx.state[i - 1] === "ok" && fx.state[i] === "water now") fires.push(i);
  assert.equal(fires.length, 3);
  for (const f of fires) {
    assert.equal(fx.state[f + 47], "water now");
    assert.equal(fx.state[f + 48], "overdue");
  }
});

test("status at the end of a record is that record's last-hour state", () => {
  for (const file of fixtures) {
    const { src } = load(file);
    const air = src.cdAir === null ? autoAirCd(src.rows) : src.cdAir;
    const run = runBalance(src.rows, air);
    const sl = slopeHourly(run);
    const last = sl.state.length - 1;
    const st = slopeStatus(src.rows, src.cdAir, run.first + last);
    if (st.ready) {
      assert.equal(st.verdict, sl.state[last], file);
      if (st.verdict === "ok") assert.equal(st.percent, sl.percent[last], file);
    } else {
      assert.ok(st.learning || st.uncertain, `${file}: ${st.reason}`);
    }
  }
});

test("a record cut while drying gives ok with the display percent", () => {
  const { fx, src } = load("slope-sensor11.json");
  // the last hour before the second fire, with a percent between 0 and 100
  const i = fx.state.findIndex((s, k) => s === "ok" && fx.percent[k] !== null && (fx.percent[k] as number) > 0 && (fx.percent[k] as number) < 100);
  assert.ok(i > 0);
  const run = runBalance(src.rows, null);
  const cut = src.rows.filter((r) => r.hour <= run.first + i);
  const st = slopeStatus(cut, src.cdAir, run.first + i);
  assert.equal(st.ready, true);
  assert.equal(st.verdict, "ok");
  assert.ok(st.percent !== null && st.percent >= 0 && st.percent <= 100);
});

const decode = (dry: number, wet: number, reading: number) => (reading - dry) * 100 / (wet - dry);
const verdictOf = (pct: number) => (pct <= -21 ? "overdue" : pct < 0 ? "water now" : "ok");

test("bounds encode the verdict and percent for every reading the receiver can see", () => {
  const base: SlopeStatus = {
    ready: true, reason: "ok", learning: false, uncertain: false, verdict: "ok", percent: 0, ratio: null,
    lastWateredHour: 0, hoursSinceWatering: 0, cdAir: null, cdAirSource: "none",
  };
  for (const reading of [60, 500, 3000, 10599, 20000, 40000, 65000, 65535]) {
    for (const [verdict, percent] of [["ok", 100], ["ok", 73.4], ["ok", 0.4], ["ok", 0], ["water now", -10], ["overdue", -30]] as const) {
      const b = slopeBounds({ ...base, verdict, percent }, reading);
      if (b === null) {
        // only where the 16-bit range cannot hold a span of 50 around this reading
        assert.ok(reading < 50 * Math.max(percent / 100, 0) || 65535 - reading < 50 * (1 - percent / 100),
          `no range at ${reading} for ${verdict} ${percent}`);
        continue;
      }
      assert.ok(b.dry >= 0 && b.wet <= 65535 && b.wet > b.dry);
      const pct = decode(b.dry, b.wet, reading);
      assert.equal(verdictOf(Math.round(pct)), verdict, `${verdict} ${percent} at ${reading}: ${pct}`);
      if (verdict === "ok") assert.ok(Math.abs(pct - percent) < 1, `${percent} at ${reading} decodes to ${pct}`);
    }
  }
});

test("a reading that moves 100 units between pulls moves the bar by at most a few percent", () => {
  const st: SlopeStatus = {
    ready: true, reason: "ok", learning: false, uncertain: false, verdict: "ok", percent: 50, ratio: 0.6,
    lastWateredHour: 0, hoursSinceWatering: 0, cdAir: null, cdAirSource: "none",
  };
  const b = slopeBounds(st, 12000) as { dry: number; wet: number };
  assert.ok(Math.abs(decode(b.dry, b.wet, 11900) - 50) < 1.0);
});

test("the receiver row is not ready while learning and carries no habit fields", () => {
  const { src } = load("slope-sensor14.json");
  const nowMs = (Math.max(...src.rows.map((r) => r.hour)) + 1) * 3600000;
  const raw = {
    sensorId: 14, scale: 4, latestMoisture: 10599, airCdPf: null,
    balanceRows: src.rows.map((r) => [r.hour, r.n, r.open, r.y, r.cd ?? null, r.cm, r.rsoil, r.tip]),
  };
  const row = slopeAutoCalRow(raw, nowMs, true) as Record<string, unknown>;
  assert.equal(row.ready, false);
  assert.equal(row.soonerThanUsual, false);
  assert.equal(row.usualIntervalDays, null);
  assert.equal(row.model, "slope");
  // the air Cd the rule used goes to the receiver for its own copy of the rule
  assert.equal(row.airCdPf, autoAirCd(src.rows));
  assert.ok((row.airCdPf as number) > 0);
});

// 2026-12-09 (maintainer): a probe with no air reference of its own uses the global default (sensor
// 14's air Cd) instead of reading "no air reference" until someone supplies one.
test("no air reference of its own: the global default, never sent to receivers as the probe's", () => {
  const { src } = load("slope-sensor11.json");
  const nowMs = (Math.max(...src.rows.map((r) => r.hour)) + 1) * 3600000;
  // sensor 11's record with its leading air hours dropped and no stored value
  let first = 0;
  while (first < src.rows.length && (src.rows[first].open >= 0.5 || src.rows[first].y === null)) first++;
  const rows = src.rows.slice(first + 200);
  const st = slopeStatus(rows, null, Math.floor(nowMs / 3600000));
  assert.equal(st.cdAirSource, "default");
  assert.equal(st.cdAir, DEFAULT_AIR_CD_PF);
  assert.notEqual(st.reason, "no air reference");
  const row = slopeAutoCalRow({ sensorId: 11, scale: 4, latestMoisture: 20000, airCdPf: null, balanceRows: asRaw(rows) }, nowMs, true) as Record<string, unknown>;
  assert.equal(row.slopeCdAirSource, "default");
  assert.equal(row.airCdPf, null);
  // a one-hour record in soil: the default, not "no air reference"
  const forced = slopeStatus([{ hour: 1, n: 6, open: 0, y: 1000, cd: 20, cm: 30, rsoil: 9000, tip: 20 }], null, 1);
  assert.notEqual(forced.reason, "no air reference");
  assert.equal(forced.cdAir, DEFAULT_AIR_CD_PF);
  // its own air hours, a stored value or one from before a reset all still win
  assert.equal(slopeStatus(rows, 20, 1).cdAirSource, "stored");
  assert.equal(slopeStatus(rows, null, 1, 21).cdAir, 21);
});

// 2026-12-08 review: the cloud placed the bounds around the latest RAW reading (history.moisture),
// while the dashboard and the receiver decode them with the DISPLAYED reading (display_moisture). On
// the same observation an OK at 0 % with raw 32000 and display 31500 decoded to -1 %: WATER NOW.
const asRaw = (rows: BalanceRow[]) => rows.map((r) => [r.hour, r.n, r.open, r.y, r.cd ?? null, r.cm, r.rsoil, r.tip]);
const readyCut = (rows: BalanceRow[], cdAir: number | null) => {
  const hours = rows.map((r) => r.hour);
  for (let end = Math.max(...hours); end > Math.min(...hours); end -= 7) {
    const cut = rows.filter((r) => r.hour <= end);
    const st = slopeStatus(cut, cdAir, end);
    if (st.ready && st.verdict === "ok" && st.percent !== null && st.percent > 10 && st.percent < 90) return { cut, end };
  }
  throw new Error("no ready OK hour in the fixture");
};

test("the bounds are placed around the DISPLAYED reading, which is what both clients decode with", () => {
  const { src } = load("slope-sensor10.json");
  const { cut, end } = readyCut(src.rows, src.cdAir);
  const raw = { sensorId: 10, scale: 4, latestMoisture: 32000, latestDisplayMoisture: 31500, airCdPf: src.cdAir, balanceRows: asRaw(cut) };
  const row = slopeAutoCalRow(raw, (end + 0.5) * 3600000, true) as Record<string, number | boolean | string>;
  assert.equal(row.ready, true);
  const shown = decode(row.dryBound as number, row.wetBound as number, 31500);
  assert.ok(Math.abs(shown - (row.slopePercent as number)) < 0.5, `display decodes to ${shown}, the rule says ${row.slopePercent}`);
  // a row from before the field existed still uses the stored reading
  const old = slopeAutoCalRow({ ...raw, latestDisplayMoisture: undefined }, (end + 0.5) * 3600000, true) as Record<string, number>;
  assert.ok(Math.abs(decode(old.dryBound, old.wetBound, 32000) - old.slopePercent) < 0.5);
});

// 2026-12-08 review: a calibration reset made with the probe in soil cuts the served record at the
// reset, so the air hours before the first insertion (the probe's air reference) were gone and the
// rule read "no air reference" for good. The read now also serves those air hours (airRows).
test("a calibration reset in soil keeps the probe's air reference", () => {
  const { src } = load("slope-sensor14.json");
  const rows = [...src.rows].sort((a, b) => a.hour - b.hour);
  const firstSoil = rows.find((r) => !((r.open ?? 0) >= 0.5 || r.y === null || (r.rsoil !== null && r.rsoil > 50000)))!.hour;
  const resetHour = firstSoil + 48;
  const before = rows.filter((r) => r.hour < resetHour);
  const after = rows.filter((r) => r.hour >= resetHour);
  const expected = autoAirCd(rows);
  assert.ok(expected !== null && expected > 0);
  assert.equal(autoAirCd(after), null, "the fixture's post-reset rows hold no air hours");
  const nowMs = (Math.max(...rows.map((r) => r.hour)) + 1) * 3600000;
  const airRows = asRaw(before.slice(0, before.findIndex((r) => r.hour >= firstSoil)));
  const row = slopeAutoCalRow({ sensorId: 14, scale: 4, latestMoisture: 10599, airCdPf: null, balanceRows: asRaw(after), airRows }, nowMs, true) as Record<string, unknown>;
  assert.equal(row.airCdPf, expected);
  assert.notEqual(row.slopeReason, "no air reference");
  // a stored value still wins, and fresh air hours after the reset still come first
  const stored = slopeAutoCalRow({ sensorId: 14, scale: 4, latestMoisture: 10599, airCdPf: 20, balanceRows: asRaw(after), airRows }, nowMs, true) as Record<string, unknown>;
  assert.equal(stored.airCdPf, 20);
  const fresh = after.map((r) => ({ ...r }));
  const reAir = [0, 1, 2, 3].map((k) => ({ hour: resetHour - 10 + k, n: 6, open: 1, y: null, cd: 30, cm: 0, rsoil: null, tip: 20 }));
  const withFresh = slopeAutoCalRow({ sensorId: 14, scale: 4, latestMoisture: 10599, airCdPf: null, balanceRows: asRaw([...reAir, ...fresh]), airRows }, nowMs, true) as Record<string, unknown>;
  assert.equal(withFresh.airCdPf, 30);
});
