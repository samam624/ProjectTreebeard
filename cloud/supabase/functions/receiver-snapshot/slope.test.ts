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
import {
  applyWaterDays, DEFAULT_AIR_CD_PF, levelOf, parseWaterDays, parseWaterLines, waterDaysOf, SLOPE, slopeAutoCalRow, slopeBounds, slopeHourly, slopeStatus, WATER_LEFT,
  waterLeftHourly, type SlopeStatus,
} from "./slope.ts";

const here = dirname(fileURLToPath(import.meta.url));
const fixtureDir = join(here, "fixtures");
const fixtures = readdirSync(fixtureDir).filter((f) => f.startsWith("slope-") && f.endsWith(".json"));

type Rows = { cdAir: number | null; rows: BalanceRow[] };
type Fixture = {
  name: string; rowsFrom: string; slope: typeof SLOPE; waterLeft: typeof WATER_LEFT; state: string[];
  percent: (number | null)[]; ratio: (number | null)[]; left: (number | null)[]; events: [number, string, number][];
  stateLine35: string[]; percentLine35: (number | null)[];
};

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

  test(`water left and a 35 % line, hour by hour: ${file}`, () => {
    const { fx, src } = load(file);
    assert.deepEqual(fx.waterLeft, WATER_LEFT, "constants match the reference");
    const run = runBalance(src.rows, src.cdAir === null ? autoAirCd(src.rows) : src.cdAir);
    const wl = waterLeftHourly(run);
    assert.equal(wl.events.length, fx.events.length, "step events");
    wl.events.forEach((e, k) => {
      assert.equal(e[0], fx.events[k][0]);
      assert.equal(e[1], fx.events[k][1]);
      assert.ok(close(e[2], fx.events[k][2]));
    });
    const l35 = slopeHourly(run, SLOPE, false, levelOf(35));
    const bad: string[] = [];
    for (let i = 0; i < fx.left.length; i++) {
      if (!close(wl.left[i], fx.left[i])) bad.push(`left hour ${i}: ${wl.left[i]} vs ${fx.left[i]}`);
      if (l35.state[i] !== fx.stateLine35[i] || !close(l35.percent[i], fx.percentLine35[i])) {
        bad.push(`line 35 hour ${i}: ${l35.state[i]} ${l35.percent[i]} vs ${fx.stateLine35[i]} ${fx.percentLine35[i]}`);
      }
    }
    assert.equal(bad.length, 0, bad.slice(0, 5).join("\n"));
  });
}

// 2026-12-15: a blade pushed deeper (R*C steady) 100 h into the Begonia's 10-27 cycle. Water-left-v1 took it as a
// watering and lost the cycle's WATER NOW; the depth-step clock keeps the cycle and the alert comes back.
for (const name of ["depth-push-s11-10-31-16", "depth-pull-reversed-s11-10-31-16"]) {
  test(`a depth step does not restart the clock: ${name}`, () => {
    const { src } = load(`slope-${name}.json`);
    const run = runBalance(src.rows, src.cdAir as number);
    const pushAt = run.hours.findIndex((h, i) => i + run.first === Date.parse("2026-10-31T23:00:00Z") / 3600000);
    const nextWater = Date.parse("2026-11-05T22:00:00Z") / 3600000 - run.first;
    const fires = (st: string[]) => st.slice(pushAt, nextWater).some((s, k, a) => s === "water now" && a[k - 1] === "ok");
    assert.ok(pushAt > 0);
    const v1 = slopeHourly(run, SLOPE, false, null, true, false);
    const fixed = slopeHourly(run);
    assert.equal(fires(v1.state), false, "water-left-v1 restarts the clock at the push and misses the alert");
    assert.equal(fires(fixed.state), true, "the fix keeps the cycle and alerts before the next watering");
    assert.equal(fixed.cycle[nextWater - 1], v1.cycle[pushAt - 1], "the cycle still dates from the 10-27 watering");
  });
}

test("levelOf: the card's line in percent, default 20, clamped to 5..60", () => {
  assert.equal(levelOf(undefined), 0.2);
  assert.equal(levelOf(null), 0.2);
  assert.equal(levelOf("x"), 0.2);
  assert.equal(levelOf(30), 0.3);
  assert.equal(levelOf("25"), 0.25);
  assert.equal(levelOf(1), 0.05);
  assert.equal(levelOf(99), 0.6);
});

test("parseWaterLines reads the receiver's sensor:percent pairs", () => {
  const m = parseWaterLines("11:30,14:25,bad,0:20,12:x,11:40");
  assert.deepEqual([...m.entries()], [[11, 30], [14, 25]]);
  assert.equal(parseWaterLines(null).size, 0);
});

// 2026-12-15: the Alocasia's one slope alert (11-09, ~40 % water left, its scale still well above the
// Begonia's at watering) is held by the water-left check; the Begonia's three are not.
test("water left holds the Alocasia's slope alert and not the Begonia's", () => {
  for (const [file, before, after] of [["slope-sensor10.json", 1, 0], ["slope-sensor11.json", 3, 3]] as const) {
    const { src } = load(file);
    const run = runBalance(src.rows, src.cdAir === null ? autoAirCd(src.rows) : src.cdAir);
    const fires = (st: string[]) => st.filter((s, i) => i > 0 && s === "water now" && st[i - 1] === "ok").length;
    assert.equal(fires(slopeHourly(run, SLOPE, false, null, false).state), before, `${file} without the check`);
    assert.equal(fires(slopeHourly(run).state), after, `${file} with it`);
  }
});

test("the card percent while ok is water left, 1..100", () => {
  const { fx } = load("slope-sensor11.json");
  for (let i = 0; i < fx.state.length; i++) {
    if (fx.state[i] !== "ok" || fx.percent[i] === null) continue;
    assert.ok((fx.percent[i] as number) >= 1 && (fx.percent[i] as number) <= 100, `hour ${i}: ${fx.percent[i]}`);
  }
});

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

// Sensor 10, 2026-12-12/13: 22 days out of the pot, one wet-blade hour that read as soil, 28 hours in
// air, then a new pot. The stray hour must not turn the new pot into a return to the old one.
test("one stray soil hour does not join a new pot to the old one", () => {
  const { src } = load("slope-sensor10.json");
  const soil = src.rows.filter((r) => r.y !== null && (r.open ?? 0) < 0.5).slice(-8);
  const last = src.rows[src.rows.length - 1].hour;
  const air = (hour: number): BalanceRow => ({ ...soil[0], hour, open: 1, y: null, cm: 0, rsoil: null });
  const back = last + 530;
  const rows = [...src.rows, { ...soil[0], hour: back }];
  for (let h = 1; h <= 28; h++) rows.push(air(back + h));
  soil.forEach((r, k) => rows.push({ ...r, hour: back + 29 + k }));
  const st = slopeStatus(rows, src.cdAir, rows[rows.length - 1].hour);
  assert.equal(st.reason, "waiting for a watering");
  assert.equal(st.learning, true);
  assert.equal(st.lastWateredHour, null);
});

// The old pot's answer must not follow the probe into another pot (maintainer 2026-12-14).
test("a probe seen in air for a few hours starts its next pot fresh", () => {
  const { fx, src } = load("slope-sensor11.json");
  const first = src.rows[0].hour;
  const out = fx.state.indexOf("overdue");
  assert.ok(out > 0);
  const wet = src.rows.filter((r) => r.hour - first >= 140 && r.hour - first < 260);
  for (const gone of [1, 3, 12, 30]) {
    const rows: BalanceRow[] = src.rows.filter((r) => r.hour - first < out + 5);
    const base = rows[rows.length - 1];
    for (let h = 1; h <= gone; h++) rows.push({ ...base, hour: base.hour + h, open: 0, y: 5000, cm: 20, rsoil: 130000, cd: 13.6, tip: 20 });
    wet.forEach((r, k) => rows.push({ ...r, hour: base.hour + gone + 1 + k }));
    const st = slopeStatus(rows, src.cdAir, rows[rows.length - 1].hour);
    assert.equal(st.reason, "waiting for a watering", `out ${gone} h`);
    assert.equal(st.lastWateredHour, null);
  }
});

// What a card says around a pot move (maintainer 2026-12-14): NOT IN SOIL while the probe is out, then
// LEARNING from its first hour back, never UNCERTAIN in between. Hours nobody measured are not "out".
test("a pulled probe says not in soil until it is back, then learning", () => {
  const { fx, src } = load("slope-sensor11.json");
  const first = src.rows[0].hour;
  const kept = src.rows.filter((r) => r.hour - first < fx.state.indexOf("overdue") + 5);
  const base = kept[kept.length - 1];
  const wet = src.rows.filter((r) => r.hour - first >= 140 && r.hour - first < 152);
  const says = (rows: BalanceRow[]) => {
    const st = slopeStatus(rows, src.cdAir, rows[rows.length - 1].hour);
    return st.outOfSoil ? "not in soil" : st.uncertain ? "uncertain" : st.learning ? "learning" : st.verdict;
  };
  assert.equal(says(kept), "overdue");
  const rows = [...kept];
  for (let h = 1; h <= 12; h++) {
    rows.push({ ...base, hour: base.hour + h, open: 0, y: 5000, cm: 20, rsoil: 130000, cd: 13.6, tip: 20 });
    assert.equal(says(rows), "not in soil", `out ${h} h`);
  }
  wet.forEach((r, k) => {
    rows.push({ ...r, hour: base.hour + 13 + k });
    assert.equal(says(rows), "learning", `back ${k + 1} h`);
  });
  // silent for 12 h, never seen in air: the old cycle may still be joined
  assert.equal(says([...kept, { ...wet[0], hour: base.hour + 13 }]), "uncertain");
  // a probe that has only ever been in air
  assert.equal(says(rows.slice(kept.length, kept.length + 12)), "not in soil");
});

test("the row carries outOfSoil beside uncertain, so an older receiver still shows no advice", () => {
  const { src } = load("slope-sensor11.json");
  const base = src.rows[src.rows.length - 1];
  const raw = (rows: BalanceRow[]) => ({ sensorId: 11, scale: 4, latestMoisture: 20000, airCdPf: src.cdAir, balanceRows: asRaw(rows) });
  const at = (h: number) => (base.hour + h) * 3600000;
  const out = slopeAutoCalRow(raw([...src.rows, { ...base, hour: base.hour + 1, open: 0, y: 5000, cm: 20, rsoil: 130000, cd: 13.6, tip: 20 }]), at(1));
  assert.deepEqual([out.ready, out.uncertain, out.outOfSoil], [false, true, true]);
  assert.equal(slopeAutoCalRow(raw(src.rows), at(0)).outOfSoil, false);
});

test("a pot that is never watered is told at 14 days, not left at LEARNING", () => {
  const { src } = load("slope-sensor10.json");
  const day = src.rows.filter((r) => r.y !== null && (r.open ?? 0) < 0.5).slice(600, 624);
  const at = (hours: number) => {
    const rows = Array.from({ length: hours }, (_, h) => ({ ...day[h % 24], hour: 490000 + h }));
    return slopeStatus(rows, 12.97, 490000 + hours - 1);
  };
  assert.equal(at(14 * 24).reason, "waiting for a watering");
  assert.equal(at(14 * 24 + 1).verdict, "water now");
  assert.equal(at(14 * 24 + 1).lastWateredHour, null, "no watering was seen, so none is claimed");
  assert.equal(at(16 * 24 + 1).verdict, "overdue");
});

// Sensor 14's pothos, 2026-12-11, the driest soil measured so far, then drier still: a dry pot must keep
// its alert, and pulling the probe out of it must still read as air.
test("soil drying out never reads as air", () => {
  const { src } = load("slope-sensor11.json");
  const base = src.rows[src.rows.length - 1];
  const air = 13.535;
  const dry = (rsoilEnd: number, csEnd: number) => Array.from({ length: 100 }, (_, k) => {
    const f = (k + 1) / 100;
    return { ...base, hour: base.hour + k + 1, open: 0, y: 9000 - 10 * k, cm: 15, tip: 22, rsoil: 20000 * (rsoilEnd / 20000) ** f, cd: air + 7 + (csEnd - 7) * f };
  });
  for (const [rsoil, cs] of [[52000, 2.5], [84000, 1.7], [105000, 1.3]]) {
    const rows = [...src.rows, ...dry(rsoil, cs)];
    const ctx = runBalance(rows, air).ctx;
    assert.ok(!ctx.slice(-100).includes("air"), `${rsoil} ohm, +${cs} pF`);
    const pulled = runBalance([...rows, { ...base, hour: base.hour + 101, open: 0, y: 5000, cm: 20, tip: 22, rsoil: 130000, cd: air + 0.1 }], air).ctx;
    assert.equal(pulled[pulled.length - 1], "air");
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

// 2026-12-17 (maintainer): the watering timer. The rule's watering detection, the card's days.
const timerBase = (extra: Partial<SlopeStatus> = {}): SlopeStatus => ({
  ready: true, reason: "ok", learning: false, uncertain: false, outOfSoil: false, verdict: "ok", percent: 60,
  ratio: 0.7, waterLeft: 60, level: 0.2, lastWateredHour: 1000, hoursSinceWatering: 0, cdAir: 23, cdAirSource: "stored",
  ...extra,
});

test("watering timer: no days, the slope rule's status unchanged", () => {
  const st = timerBase({ verdict: "water now", percent: -10 });
  assert.deepEqual(applyWaterDays(st, null, 1100), st);
});

test("watering timer: ok, then WATER NOW at exactly N days, OVERDUE 48 h later, whatever the slope rule says", () => {
  const st = timerBase({ verdict: "water now", percent: -10 });   // the slope rule already alerting
  const at = (h: number) => applyWaterDays(st, 7, 1000 + h);
  assert.equal(at(0).verdict, "ok");
  assert.equal(at(0).percent, 100);
  assert.equal(at(84).verdict, "ok");
  assert.ok(Math.abs((at(84).percent as number) - 50) < 1e-9);
  assert.equal(at(167).verdict, "ok");
  assert.equal(at(167).percent, 1);                                   // never 0: 0 decodes as WATER NOW's edge
  assert.equal(at(168).verdict, "water now");
  assert.equal(at(168 + 47).verdict, "water now");
  assert.equal(at(168 + 48).verdict, "overdue");
  assert.equal(at(168).hoursSinceWatering, 168);
  assert.equal(at(168).waterDays, 7);
  // and a slope rule still learning does not hold the timer back once a watering is known
  const learning = timerBase({ ready: false, reason: "waiting for a watering", learning: true, verdict: null, percent: null });
  assert.equal(applyWaterDays(learning, 2, 1000 + 49).verdict, "water now");
});

test("watering timer: no watering seen reads LEARNING; out of soil stays NOT IN SOIL", () => {
  const none = applyWaterDays(timerBase({ lastWateredHour: null, hoursSinceWatering: null }), 5, 1200);
  assert.equal(none.ready, false);
  assert.equal(none.learning, true);
  assert.equal(none.verdict, null);
  const air = timerBase({ ready: false, reason: "out of the soil", outOfSoil: true, uncertain: true, verdict: null, percent: null });
  const out = applyWaterDays(air, 5, 1000 + 500);
  assert.equal(out.ready, false);
  assert.equal(out.outOfSoil, true);
});

test("watering timer: days parse and clamp", () => {
  assert.deepEqual([...parseWaterDays("11:7,14:3.6,x:2,12:0").entries()], [[11, 7], [14, 3.6]]);
  assert.equal(waterDaysOf(3.6), 4);
  assert.equal(waterDaysOf("90"), 60);
  assert.equal(waterDaysOf(0.4), 1);
  assert.equal(waterDaysOf(0), null);
  assert.equal(waterDaysOf(""), null);
  assert.equal(waterDaysOf(undefined), null);
  // lines still parse as before
  assert.deepEqual([...parseWaterLines("11:30").entries()], [[11, 30]]);
});

test("watering timer on a real record: counts from the rule's own last watering, bar decodes to the days left", () => {
  let checked = 0;
  for (const file of fixtures) {
    const { src } = load(file);
    const last = Math.max(...src.rows.map((r) => r.hour));
    const raw = {
      sensorId: 14, scale: 4, latestMoisture: 10599, airCdPf: src.cdAir,
      balanceRows: src.rows.map((r) => [r.hour, r.n, r.open, r.y, r.cd ?? null, r.cm, r.rsoil, r.tip]),
    };
    const nowMs = (last + 1) * 3600000;
    const plain = slopeAutoCalRow(raw, nowMs, true) as Record<string, unknown>;
    if (plain.lastWateredAtMs === null) continue;
    const sinceH = (nowMs - (plain.lastWateredAtMs as number)) / 3600000;
    const dueDays = Math.ceil(sinceH / 24) + 1;               // not yet due
    const ok = slopeAutoCalRow(raw, nowMs, true, undefined, dueDays) as Record<string, unknown>;
    if (ok.slopeReason === "out of the soil") continue;
    assert.equal(ok.lastWateredAtMs, plain.lastWateredAtMs, file);
    assert.equal(ok.ready, true, file);
    assert.equal(ok.slopeVerdict, "ok", file);
    assert.equal(ok.slopeWaterDays, dueDays, file);
    const pct = decode(ok.dryBound as number, ok.wetBound as number, ok.slopeLatestMoisture as number);
    assert.ok(Math.abs(pct - Math.max(1, 100 * (1 - Math.floor(sinceH) / (dueDays * 24)))) < 1, `${file} ${pct}`);
    const due = slopeAutoCalRow(raw, nowMs, true, undefined, Math.max(1, Math.floor(sinceH / 24))) as Record<string, unknown>;
    if (sinceH >= 24) assert.ok(due.slopeVerdict === "water now" || due.slopeVerdict === "overdue", file);
    checked++;
  }
  assert.ok(checked >= 2, `only ${checked} records end with a known watering`);
});
