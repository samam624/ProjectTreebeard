// Parity: slope.ts must give the reference rule's state, display percent and ratio in every hour of
// every exported record (MSV4/research/common/msv4_slope_rule.py --export-parity <this fixtures dir>). Each
// slope-<name>.json names the water-balance-<name>.json whose rows it was computed from.
// Run: node --test supabase/functions/receiver-snapshot/slope.test.ts  (from cloud/)
import { test } from "node:test";
import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { autoAirCd, runBalance, type BalanceRow } from "./water-balance.ts";
import {
  applyWaterDays, DEFAULT_AIR_CD_PF, levelOf, parseWaterDays, parseWaterLines, waterDaysOf, WATER_TIMER, SLOPE, slopeAutoCalRow, slopeBounds, slopeHourly, slopeStatus, WATER_LEFT,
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

test("levelOf: the card's line in percent, default 25, clamped to 5..60", () => {
  assert.equal(levelOf(undefined), 0.25);
  assert.equal(levelOf(null), 0.25);
  assert.equal(levelOf("x"), 0.25);
  assert.equal(levelOf(30), 0.3);
  assert.equal(levelOf("20"), 0.2);
  assert.equal(levelOf(1), 0.05);
  assert.equal(levelOf(99), 0.6);
});

test("parseWaterLines reads the receiver's sensor:percent pairs", () => {
  const m = parseWaterLines("11:30,14:25,bad,0:20,12:x,11:40");
  assert.deepEqual([...m.entries()], [[11, 30], [14, 25]]);
  assert.equal(parseWaterLines(null).size, 0);
});

// 2026-12-23 (maintainer): WATER NOW after 3 days at or below 25 % of the cycle's fastest speed. The Alocasia was
// judged overwatered throughout, so it must stay quiet; the Begonia's three full drydowns must not.
test("three slow days alert on the Begonia's drydowns and never on the Alocasia", () => {
  for (const [file, want] of [["slope-sensor10.json", 0], ["slope-sensor11.json", 3]] as const) {
    const { src } = load(file);
    const run = runBalance(src.rows, src.cdAir === null ? autoAirCd(src.rows) : src.cdAir);
    const fires = (st: string[]) => st.filter((s, i) => i > 0 && s === "water now" && st[i - 1] === "ok").length;
    assert.equal(fires(slopeHourly(run).state), want, file);
    assert.equal(fires(slopeHourly(run, SLOPE, false, null, false).state), want, `${file} without the water-left check`);
  }
});

// Drying that stops for days in cold, dark weather is not a dry pot: the water-left check holds the alert.
test("a five-day stop in drying does not alert while the soil still holds water", () => {
  const { src } = load("slope-sensor11.json");
  const air = src.cdAir === null ? autoAirCd(src.rows) : src.cdAir;
  const water = runBalance(src.rows, air).first + (slopeHourly(runBalance(src.rows, air)).cycle.find((c) => c !== null) as number);
  let held = 0;
  for (let from = 48; from <= 96; from += 12) {
    const kept = src.rows.filter((r) => r.hour <= water + from);
    const last = kept[kept.length - 1];
    const rows = [...kept];
    for (let h = 1; h <= 120; h++) rows.push({ ...last, hour: last.hour + h });
    const run = runBalance(rows, air);
    const now = slopeHourly(run), noCheck = slopeHourly(run, SLOPE, false, null, false);
    const end = now.state.length - 1;
    assert.ok((now.left[end] as number) > SLOPE.HOLD_LEFT, `from ${from} h: ${now.left[end]} % left`);
    assert.equal(now.state[end], "ok", `stopped from ${from} h`);
    if (noCheck.state[end] !== "ok") held++;
  }
  assert.ok(held > 0, "without the check the same stop alerts, so the check is what holds it");
});

test("the card percent while ok is water left, 1..100", () => {
  const { fx } = load("slope-sensor11.json");
  for (let i = 0; i < fx.state.length; i++) {
    if (fx.state[i] !== "ok" || fx.percent[i] === null) continue;
    assert.ok((fx.percent[i] as number) >= 1 && (fx.percent[i] as number) <= 100, `hour ${i}: ${fx.percent[i]}`);
  }
});

test("the Begonia record fires on days 7.9, 7.5 and 6.8 and is overdue 48 h later", () => {
  const { fx, src } = load("slope-sensor11.json");
  const sl = slopeHourly(runBalance(src.rows, src.cdAir === null ? autoAirCd(src.rows) : src.cdAir));
  const fires: number[] = [];
  for (let i = 1; i < fx.state.length; i++) if (fx.state[i - 1] === "ok" && fx.state[i] === "water now") fires.push(i);
  assert.deepEqual(fires.map((f) => ((f - (sl.cycle[f] as number)) / 24).toFixed(1)), ["7.9", "7.5", "6.8"]);
  // The next watering can come first; until it does, OVERDUE starts exactly 48 h after WATER NOW.
  let overdue = 0;
  for (const f of fires) {
    let end = f;
    while (end < fx.state.length && sl.cycle[end] === sl.cycle[f]) end++;
    for (let i = f; i < end; i++) assert.equal(fx.state[i], i - f >= 48 ? "overdue" : "water now");
    if (end - f > 48) overdue++;
  }
  assert.ok(overdue >= 1);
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

// 2026-12-23 (maintainer): the 14-day reminder also needs little water left. The bare Dugtrio pot (243 real hours,
// 2163 g and still moist at the end) would have said WATER NOW on 12-27 with 68 % left.
const dugtrio = JSON.parse(readFileSync(new URL("./fixtures/slow-pot-sensor10.json", import.meta.url), "utf8")) as Rows;
test("a slow, still wet pot is never told to water: the Dugtrio's record, carried on to day 40", () => {
  const rows = [...dugtrio.rows];
  const day = rows.slice(-24);
  while (rows[rows.length - 1].hour - rows[0].hour < 40 * 24) {
    const at = rows[rows.length - 1].hour;
    day.forEach((r, k) => rows.push({ ...r, hour: at + 1 + k }));
  }
  const sl = slopeHourly(runBalance(rows, dugtrio.cdAir as number));
  assert.ok(!sl.state.includes("water now") && !sl.state.includes("overdue"));
  assert.ok(sl.left[sl.left.length - 1] as number > 60);
});

test("a dry pot is still told at 14 days when its speed never slows", () => {
  // Soil C falls at one steady speed from 40 to 2 pF while the resistance climbs: always 100 % of the fastest speed.
  const N = 16 * 24 + 2;
  const at = (hours: number) => {
    const rows: BalanceRow[] = Array.from({ length: hours }, (_, h) => {
      const cs = 40 - 38 * h / N;
      const cm = 200, cx = (-cm + Math.sqrt(cm * cm + 4 * cm * cs)) / 2;    // cs = cx * (1 + cx / cm)
      return { hour: 490000 + h, n: 6, open: 0, y: 24000 - 40 * h, cd: 13 + cx, cm, rsoil: 1700 * Math.exp(3.2 * h / N), tip: 20 };
    });
    return slopeStatus(rows, 13, 490000 + hours - 1);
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
    // 2026-12-23: the timer holds while the number stays near its peak, so its clock is the rule's watering
    // or up to a day later (never earlier).
    const heldH = ((ok.lastWateredAtMs as number) - (plain.lastWateredAtMs as number)) / 3600000;
    assert.ok(heldH >= 0 && heldH <= 24, `${file} held ${heldH} h`);
    const timedH = (nowMs - (ok.lastWateredAtMs as number)) / 3600000;
    assert.equal(ok.ready, true, file);
    assert.equal(ok.slopeVerdict, "ok", file);
    assert.equal(ok.slopeWaterDays, dueDays, file);
    const pct = decode(ok.dryBound as number, ok.wetBound as number, ok.slopeLatestMoisture as number);
    assert.ok(Math.abs(pct - Math.max(1, 100 * (1 - Math.floor(timedH) / (dueDays * 24)))) < 1, `${file} ${pct}`);
    const due = slopeAutoCalRow(raw, nowMs, true, undefined, Math.max(1, Math.floor(timedH / 24))) as Record<string, unknown>;
    if (timedH >= 24) assert.ok(due.slopeVerdict === "water now" || due.slopeVerdict === "overdue", file);
    checked++;
  }
  assert.ok(checked >= 2, `only ${checked} records end with a known watering`);
});

// 2026-12-23 (maintainer): the simple timer. Any wetting restarts it, and rain that holds the soil saturated keeps
// it full until the number falls. On the Hoya's real record (watered within the hour it went in).
const hoya = JSON.parse(readFileSync(new URL("./fixtures/timer-sensor13.json", import.meta.url), "utf8")) as
  { cdAir: number; rows: BalanceRow[] };
const wetAt = hoya.rows.findIndex((r) => r.rsoil !== null && r.rsoil < 2500);
const timerAt = (rows: BalanceRow[], days = 7) => {
  const now = rows[rows.length - 1].hour;
  return applyWaterDays(slopeStatus(rows, hoya.cdAir, now), days, now);
};
// The record up to `dryH` hours after its watering, then `make(k)` for each later hour k = 0, 1, ...
const thenRows = (dryH: number, count: number, make: (k: number) => BalanceRow) => {
  const out = hoya.rows.slice(0, wetAt + dryH);
  const next = out[out.length - 1].hour + 1;
  for (let k = 0; k < count; k++) out.push({ ...make(k), hour: next + k });
  return { rows: out, next };
};

test("simple timer: a watering right after the insertion starts the clock, and the drydown never restarts it", () => {
  const wetHour = hoya.rows[wetAt].hour;
  for (let end = wetAt + 6; end <= hoya.rows.length; end += 3) {
    const st = timerAt(hoya.rows.slice(0, end), 5);
    if (st.outOfSoil) assert.fail("in soil");
    assert.equal(st.ready, true);
    assert.ok(Math.abs((st.lastWateredHour as number) - wetHour) <= 5, `hour ${end}: clock ${st.lastWateredHour} vs ${wetHour}`);
  }
  assert.equal(timerAt(hoya.rows, 5).verdict, "water now");
});

test("simple timer: every real rewetting restarts it, from 1.5 days dry to finger-dry", () => {
  for (let dryH = 36; wetAt + dryH <= hoya.rows.length; dryH += 4) {
    const { rows, next } = thenRows(dryH, 40, (k) => hoya.rows[wetAt + k]);
    const st = timerAt(rows);
    assert.equal(st.verdict, "ok", `${dryH} h`);
    assert.ok((st.lastWateredHour as number) >= next && (st.lastWateredHour as number) <= next + 24, `${dryH} h dry`);
  }
});

// 2026-12-23: the slope rule itself. 12 of these 27 waterings had a steady R*C and were taken for the blade being
// pushed deeper, which left WATER NOW standing after the pot was watered.
test("every rewetting of the dried-out Hoya restarts the slope rule and fills the card", () => {
  for (let dryH = 36; wetAt + dryH <= hoya.rows.length; dryH += 4) {
    const { rows, next } = thenRows(dryH, 12, (k) => hoya.rows[wetAt + k]);
    const st = slopeStatus(rows, hoya.cdAir, next + 11);
    assert.equal(st.verdict, "ok", `${dryH} h dry: ${st.verdict} ${st.reason}`);
    assert.ok(Math.abs((st.lastWateredHour as number) - next) <= 1, `${dryH} h dry: from ${st.lastWateredHour}, not ${next}`);
    assert.ok((st.percent as number) >= 85, `${dryH} h dry: ${st.percent} % after 12 h`);
  }
});

// 2026-12-23: a receiver restart loses the running hour. Losing exactly the one after a watering hid the watering.
test("a watering is still seen when any hours just after it are lost", () => {
  for (const lost of [[0], [1], [2], [3], [1, 2], [1, 3], [1, 2, 3, 4], [1, 2, 3, 4, 5, 6, 7, 8]]) {
    const { rows, next } = thenRows(120, 24, (k) => hoya.rows[wetAt + k]);
    const kept = rows.filter((r) => !lost.includes(r.hour - next));
    const st = slopeStatus(kept, hoya.cdAir, next + 23);
    assert.equal(st.verdict, "ok", `lost ${lost}: ${st.verdict} ${st.reason}`);
    assert.ok((st.lastWateredHour as number) >= next && (st.lastWateredHour as number) <= next + 9, `lost ${lost}`);
  }
});

// The same gap with nothing poured: a dry last hour, or a knock just before it, must not become a watering.
test("lost hours without a watering, and a knock before them, are not a watering", () => {
  for (const [name, bump] of [["nothing", 0], ["knock", 3000]] as [string, number][]) {
    const at = wetAt + 100;
    const rows = hoya.rows.filter((_, i) => i !== at + 1)
      .map((r) => r.hour >= hoya.rows[at].hour && r.y !== null ? { ...r, y: r.y + bump } : r);
    const run = runBalance(rows, hoya.cdAir);
    assert.equal(run.segments.at(-1)!.waterings.length, 0, `${name}: ${JSON.stringify(run.events)}`);
  }
});

test("simple timer: rain that keeps the soil saturated holds it full, and it counts from when the rain stops", () => {
  const wet = hoya.rows.slice(wetAt, wetAt + 2);
  for (const rainH of [12, 48, 120, 240]) {
    const wetHold = (k: number) => ({ ...wet[k % 2] });
    const during = thenRows(96, rainH, wetHold);
    const inRain = timerAt(during.rows, 3);
    assert.equal(inRain.verdict, "ok", `${rainH} h of rain`);
    assert.ok((inRain.hoursSinceWatering as number) <= 1, `${rainH} h of rain: ${inRain.hoursSinceWatering} h`);
    const after = thenRows(96, rainH + 90, (k) => k < rainH ? wetHold(k) : hoya.rows[wetAt + 2 + k - rainH]);
    const st = timerAt(after.rows, 3);
    assert.equal(st.verdict, "water now", `${rainH} h of rain, 90 h later`);
    assert.ok(Math.abs((st.lastWateredHour as number) - (after.next + rainH - 1)) <= 4, `${rainH} h of rain: stop not timed`);
  }
});

test("simple timer: slow rain with no step restarts it; a drizzle below the rise limit does not", () => {
  const base = hoya.rows[wetAt + 95];
  const ramp = (rise: number, hours: number) => thenRows(96, hours + 6, (k) => {
    const y = (base.y as number) + rise * Math.min(1, (k + 1) / hours);
    return { ...base, y, rsoil: (base.rsoil as number) * Math.exp(-(y - (base.y as number)) / 4310) };
  });
  for (const hours of [6, 12, 20]) {
    const soak = ramp(2000, hours);
    assert.ok((timerAt(soak.rows).lastWateredHour as number) >= soak.next, `2000 over ${hours} h`);
    const drizzle = ramp(WATER_TIMER.RISE * 0.6, hours);
    assert.ok((timerAt(drizzle.rows).lastWateredHour as number) < drizzle.next, `drizzle over ${hours} h`);
  }
});

// The Hoya (2026-12-17 to 23): watered within the hour it went in, dry by touch on day 6. The rule before 2026-12-23
// never alerted on it; its speed had already slowed by the time that rule took its reference.
test("a pot that dries in days, watered as the probe went in, alerts on day 5.3", () => {
  const sl = slopeHourly(runBalance(hoya.rows, hoya.cdAir));
  const run = runBalance(hoya.rows, hoya.cdAir);
  const at = sl.state.indexOf("water now");
  assert.ok(at > 0);
  assert.equal(((at - run.segments[0].start) / 24).toFixed(1), "5.3");
  const st = slopeStatus(hoya.rows, hoya.cdAir, hoya.rows[hoya.rows.length - 1].hour);
  assert.equal(st.verdict, "water now");
  assert.equal(st.lastWateredHour, null, "no watering was seen, so none is claimed");
  assert.notEqual(st.timerHour, null);
});

// 2026-12-23 (maintainer: "hoya shows 1% right now even though i just watered it"). The hours the cloud had, in order.
test("the card reads full from the hour a watering is recognised, not the last dry value", () => {
  const wet: BalanceRow[] = [
    { hour: 499468, n: 6, open: 0, y: 24551.5, cd: 64.285, cm: 223.7, rsoil: 1680.05, tip: 16.75 },
    { hour: 499469, n: 1, open: 0, y: 24428, cd: 61.76, cm: 219.9, rsoil: 1738.4, tip: 16.5 }];
  const rows = [...hoya.rows, wet[0]];
  for (let k = 0; k < 12; k++) rows.push({ ...wet[1], hour: wet[1].hour + k });
  for (let end = hoya.rows.length + 2; end <= rows.length; end++) {
    const now = rows[end - 1].hour;
    const st = slopeStatus(rows.slice(0, end), hoya.cdAir, now);
    assert.equal(st.verdict, "ok", `hour ${now}`);
    assert.equal(st.lastWateredHour, 499468);
    assert.equal(st.percent, 100, `hour ${now}: ${st.percent}`);
  }
});

// 2026-12-24 (maintainer: "i watered and it went up to yellow and then back down to red instead of up to 100% again").
// Board 5, dry for days, watered at 23:55 PST five hours after its room warmed 6 C. The warming read as a shift, and
// the step test looks away for 6 h after one: the card would have stayed OVERDUE until 04:00.
const late = JSON.parse(readFileSync(new URL("./fixtures/late-watering-sensor14.json", import.meta.url), "utf8")) as
  { cdAir: number; rows: BalanceRow[] };
const lateWet = late.rows[late.rows.length - 1];
const lateDry = late.rows.slice(0, -1);
const statusAt = (rows: BalanceRow[], cdAir: number) => slopeStatus(rows, cdAir, rows[rows.length - 1].hour);

test("a watering hidden behind a warming room fills the card in its own hour, and it stays", () => {
  assert.equal(statusAt(lateDry, late.cdAir).verdict, "overdue", "the hour before");
  const rows = [...late.rows];
  for (let k = 0; k <= 48; k++) {
    if (k > 0) rows.push({ ...lateWet, hour: lateWet.hour + k });
    const st = statusAt(rows, late.cdAir);
    assert.equal(st.verdict, "ok", `${k} h after`);
    assert.equal(st.percent, 100, `${k} h after`);
    assert.ok(Math.abs((st.lastWateredHour as number) - lateWet.hour) <= 1, `${k} h after: ${st.lastWateredHour}`);
  }
});

test("a watering is not missed however long after a shift it comes", () => {
  const lastDry = lateDry[lateDry.length - 1];
  for (let wait = 0; wait <= 10; wait++) {
    // the shift was at 19:00, the last dry hour is 23:00: drop or repeat dry hours so the watering comes 1-14 h later
    const rows = wait < 4 ? lateDry.slice(0, lateDry.length - 4 + wait) : [...lateDry];
    for (let k = 4; k < wait; k++) rows.push({ ...lastDry, hour: rows[rows.length - 1].hour + 1 });
    const at = rows[rows.length - 1].hour + 1;
    for (let k = 0; k <= 30; k++) {
      rows.push({ ...lateWet, hour: at + k });
      const st = statusAt(rows, late.cdAir);
      assert.equal(st.verdict, "ok", `wait ${wait}, ${k} h after`);
      assert.ok(Math.abs((st.lastWateredHour as number) - at) <= 1, `wait ${wait}, ${k} h after`);
    }
  }
});

test("one wet hour that does not last leaves the alert and the last watering as they were", () => {
  const before = statusAt(lateDry, late.cdAir);
  const lastDry = lateDry[lateDry.length - 1];
  const rows = [...late.rows];
  assert.equal(statusAt(rows, late.cdAir).verdict, "ok", "shown while it lasts");
  for (let k = 1; k <= 12; k++) {
    rows.push({ ...lastDry, hour: lateWet.hour + k });
    const st = statusAt(rows, late.cdAir);
    assert.equal(st.verdict, "overdue", `${k} h after the glitch`);
    assert.equal(st.lastWateredHour, before.lastWateredHour, `${k} h after the glitch`);
  }
});

test("a watering shows at once on the dried-out Hoya and on the watering timer", () => {
  for (let dryH = 48; wetAt + dryH <= hoya.rows.length; dryH += 6) {
    const { rows, next } = thenRows(dryH, 1, (k) => hoya.rows[wetAt + k]);
    const st = slopeStatus(rows, hoya.cdAir, next);
    assert.equal(st.verdict, "ok", `${dryH} h dry`);
    assert.equal(st.lastWateredHour, next, `${dryH} h dry`);
    const timed = applyWaterDays(st, 3, next);
    assert.equal(timed.percent, 100, `${dryH} h dry, timer`);
    assert.equal(timed.lastWateredHour, next, `${dryH} h dry, timer`);
  }
});

// The hour-by-hour records: nothing but a real watering may ever show as one, whichever hour the card is asked in.
test("no hour of a recorded drydown shows a watering that was not one", () => {
  let shown = 0;
  for (const file of ["slope-sensor10.json", "slope-sensor11.json", "slope-depth-push-s11-10-31-16.json"]) {
    const { src } = load(file);
    const air = (src.cdAir === null ? autoAirCd(src.rows) : src.cdAir) as number;
    const booked = slopeHourly(runBalance(src.rows, air)).cycle;
    const first = src.rows[0].hour;
    for (let end = 100; end < src.rows.length; end += 1) {
      const a = src.rows[end - 2], b = src.rows[end - 1];
      // only an hour that jumps can show one; the others cannot be the start of a step
      if (a.y === null || b.y === null || (b.y as number) - (a.y as number) < 300) continue;
      const wl = waterLeftHourly(runBalance(src.rows.slice(0, end), air));
      if (wl.fresh === null) continue;
      shown++;
      const at = b.hour - first;
      assert.ok(booked.slice(at, at + 4).some((c) => c !== null && Math.abs(c - at) <= 2), `${file} hour ${at}`);
    }
  }
  assert.ok(shown >= 6, `only ${shown} waterings shown at once`);
});
