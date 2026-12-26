import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";

import { deriveRegion, REGION, REGION_OVERDUE_PERCENT, regionAutoCalRow, type RegionRawSensor } from "./region.ts";

const HOUR_MS = 3600_000;

// The Alocasia pot's sensor 3, 2026-08-09 to 2026-09-30, as hourly medians: seven waterings the
// maintainer judged (five on time, the fertilized sixth a little early), one knocked probe, one
// fertilizing. cloud/research/region_replay.mjs --fixture wrote it; water_now_replay.py is the
// Python reference the hours below were checked against.
const alocasia = JSON.parse(
  readFileSync(new URL("./fixtures/region-alocasia-sensor3-hourly.json", import.meta.url), "utf8"),
) as RegionRawSensor;

function at(sensor: RegionRawSensor, iso: string) {
  return deriveRegion(sensor, Date.parse(iso));
}

// What the display would have said in the hour before `iso`, and for how many hours running.
function saidBefore(sensor: RegionRawSensor, iso: string): { said: string; hours: number } {
  const end = Math.floor(Date.parse(iso) / HOUR_MS);
  const said = (hour: number): string => {
    const row = sensor.hours.find((entry) => entry[0] === hour);
    if (!row) return "no data";
    const region = deriveRegion(sensor, (hour + 1) * HOUR_MS);
    return !region.ready ? "-" : row[1] < region.bottom! ? "overdue" : row[1] <= region.top! ? "water now" : "not yet";
  };
  let hour = end - 1;
  while (said(hour) === "no data" && hour > end - 12) hour--;
  const last = said(hour);
  let run = 0;
  for (let k = end - 1; k > end - 96; k--) {
    const state = said(k);
    if (state === "no data") continue;
    if (state !== "water now" && state !== "overdue") break;
    run++;
  }
  return { said: last, hours: run };
}

test("overdue lands on one fixed percent of the scale the receiver draws", () => {
  assert.equal(REGION_OVERDUE_PERCENT, -21);
});

test("learns the watering line from the first two waterings and then stops", () => {
  const afterOne = at(alocasia, "2026-08-18T12:00:00Z");
  assert.equal(afterOne.ready, true);
  assert.equal(afterOne.taught, 1);
  assert.equal(afterOne.anchorToStore, null);

  const afterTwo = at(alocasia, "2026-08-26T12:00:00Z");
  assert.equal(afterTwo.taught, 2);
  assert.ok(Math.abs(afterTwo.anchorToStore! - 0.673) < 0.005, `anchor ${afterTwo.anchorToStore}`);

  // Five more waterings, one of them early and fertilized, do not move it.
  const atEnd = at(alocasia, "2026-10-01T00:00:00Z");
  assert.equal(atEnd.drop, afterTwo.drop);
});

// The probe was knocked on 08-28 and reads lower since. Until 2026-11-10 each later watering
// settled lower and lowered the line by half of the fall, which kept waterings 4-7 "on time". A
// line that never moves (rule 7) calls them overdue; a calibration reset is the fix for a knocked
// probe. So the on-time checks stop at the knock.
const KNOCK_MS = Date.parse("2026-08-28T00:00:00Z");

test("says water now before the on-time watering before the knock", () => {
  // The Python reference had it on for 21 h.
  const second = saidBefore(alocasia, "2026-08-24T19:35:00Z");
  assert.equal(second.said, "water now");
  assert.ok(second.hours >= 15 && second.hours <= 24, `watering 2: ${second.hours} h`);
});

test("never says overdue before the knock, where every watering was on time or early", () => {
  for (const [hour, reading] of alocasia.hours) {
    if (hour * HOUR_MS >= KNOCK_MS) break;
    const region = deriveRegion(alocasia, (hour + 1) * HOUR_MS);
    if (region.ready) assert.ok(reading >= region.bottom!, `overdue at hour ${hour}`);
  }
});

test("a knock keeps the region, and no watering after it moves the line", () => {
  // 08-28: 1000 -> 880 inside an hour, 28 % of the scale. Disturbed under the 20 % rule until
  // 2026-10-18; the maintainer would rather keep the calibration.
  const knocked = at(alocasia, "2026-08-29T06:00:00Z");
  assert.equal(knocked.ready, true);
  assert.equal(knocked.disturbed, false);

  const settledAgain = at(alocasia, "2026-08-31T12:00:00Z");
  assert.equal(settledAgain.ready, true);
  assert.equal(settledAgain.waterings[2].taughtDrop, null);
  assert.match(settledAgain.waterings[2].verdict, /region fixed, not lowered/);

  // Three lower waterings and a fertilized, higher one later, the line is where it was fixed.
  const atEnd = at(alocasia, "2026-10-01T00:00:00Z");
  assert.deepEqual([atEnd.top, atEnd.bottom, atEnd.settled], [settledAgain.top, settledAgain.bottom, settledAgain.settled]);
});

// Probe 7, 2026-09-22 to 2026-10-18 (live hourly medians, stored anchor as in the cloud). Watered
// 10-11, 10-14 and 10-17. On 10-18 the noon drydown fell 502 in an hour, 22 % of its scale, and
// the old 20 % guard called it disturbed (maintainer: the water spreads through the pot); before
// that, each watering had been held as a shift on an older range and never resolved.
const probe7 = JSON.parse(
  readFileSync(new URL("./fixtures/region-probe7-hourly.json", import.meta.url), "utf8"),
) as RegionRawSensor;

test("probe 7 keeps its calibration through the drydown after a watering", () => {
  // 30 h after the 10-17 watering: settled 44,822, reading 43,675. Not disturbed, and the wetter
  // settled level did not raise the line (rule 7).
  const nextDay = at(probe7, "2026-10-19T03:00:00Z");
  const dayBefore = at(probe7, "2026-10-17T19:00:00Z");
  assert.equal(nextDay.disturbed, false);
  assert.equal(nextDay.ready, true);
  assert.match(nextDay.waterings.at(-1)!.verdict, /region fixed, not raised/);
  assert.equal(nextDay.top, dayBefore.top);
  assert.equal(nextDay.scaleSettled, 44822);
  const reading = probe7.hours.at(-1)![1];
  assert.ok(reading > nextDay.top!, `probe 7 at ${reading} against ${nextDay.top}`);

  // Before each of its real waterings it was above the overdue line.
  for (const iso of ["2026-10-11T22:00:00Z", "2026-10-15T06:00:00Z", "2026-10-17T20:00:00Z"]) {
    const hour = Date.parse(iso) / HOUR_MS - 1;
    const before = deriveRegion({ ...probe7, hours: probe7.hours.filter((h) => h[0] <= hour) }, (hour + 1) * HOUR_MS);
    const level = probe7.hours.find((h) => h[0] === hour)![1];
    assert.ok(before.ready && level >= before.bottom!, `overdue before ${iso}`);
  }
});

test("a fertilized watering does not raise the region", () => {
  // 2026-10-11 to 10-21 it was rescaled to 976 / 890 / 1381 (until 10-18 a day later, as a held
  // shift). A wetter settled level cannot be told from water the pot kept because it was watered
  // early, and following that is the ratchet (rule 7). The cost: water now comes later while the
  // ions are in.
  const before = at(alocasia, "2026-09-22T17:00:00Z");
  const settled = at(alocasia, "2026-09-23T23:00:00Z");
  assert.match(settled.waterings[5].verdict, /region fixed, not raised/);
  assert.equal(settled.top, before.top);
  assert.equal(settled.bottom, before.bottom);
  assert.equal(settled.settled, before.settled);
  assert.ok(Math.abs(settled.scaleSettled! - 1381) <= 3);
});

// Probe 7 in the pot it went into after the Begonia, from 2026-10-11 00:00 PDT, as after a
// calibration reset there: its first two waterings in this pot, 10-11 and 10-14, then 10-17 and
// 10-19 (the maintainer waters when the display says to). Each settled wetter than the last
// (43,769, 43,788, 44,822, 46,902); until 2026-10-21 the line followed (42,623 -> 44,903) and the
// watering interval fell from 3.3 to 2.1 days.
const probe7Pot = JSON.parse(
  readFileSync(new URL("./fixtures/region-probe7-pot2-hourly.json", import.meta.url), "utf8"),
) as RegionRawSensor;

test("a pot watered at the line, settling wetter each time, does not drag the line up", () => {
  const fixedAt = at(probe7Pot, "2026-10-16T07:00:00Z");     // 10-14's watering has settled
  assert.equal(fixedAt.fixed, true);
  assert.equal(fixedAt.taught, 2);
  assert.ok(Math.abs(fixedAt.top! - 42761) <= 2, `line ${fixedAt.top}`);
  assert.deepEqual(fixedAt.lineToStore, { top: fixedAt.top, bottom: fixedAt.bottom, full: fixedAt.settled, hour: fixedAt.waterings[1].atMs / HOUR_MS });

  const end = deriveRegion(probe7Pot, (probe7Pot.hours.at(-1)![0] + 1) * HOUR_MS);
  assert.equal(end.waterings.length, 4);
  assert.equal(end.top, fixedAt.top);
  assert.equal(end.bottom, fixedAt.bottom);
  assert.equal(end.settled, fixedAt.settled);
  assert.equal(end.scaleSettled, 46902);
  // 10-21 23:00 PDT: 44,694, where the old rule said water now (-10 %); the pot is far above the line.
  assert.ok(probe7Pot.hours.at(-1)![1] > end.settled!);
});

test("a stored region is used as it stands; only a lower one is offered for storing", () => {
  const stored = { top: 42761, bottom: 42545, full: 43788 };
  const withStored = { ...probe7Pot, regionDrop: 0.3376, regionMode: "share", regionTop: stored.top, regionBottom: stored.bottom, regionFull: stored.full };
  const early = at(withStored, "2026-10-13T07:00:00Z");     // only one watering settled in the record
  assert.equal(early.ready, true);
  assert.equal(early.top, stored.top);
  assert.equal(early.lineStored, true);
  assert.equal(early.lineToStore, null);
  const end = deriveRegion(withStored, (probe7Pot.hours.at(-1)![0] + 1) * HOUR_MS);
  assert.deepEqual([end.top, end.bottom, end.settled], [stored.top, stored.bottom, stored.full]);
  assert.equal(end.lineToStore, null);

  // A stored region above where later waterings settle is kept as it stands (until 2026-11-10 it
  // was lowered by half of the fall and offered for storing).
  const higher = { ...withStored, regionTop: 44000, regionBottom: 43800, regionFull: 46000 };
  const kept = deriveRegion(higher, (probe7Pot.hours.at(-1)![0] + 1) * HOUR_MS);
  assert.deepEqual([kept.top, kept.bottom, kept.settled], [44000, 43800, 46000]);
  assert.equal(kept.lineToStore, null);
  assert.match(kept.waterings[2].verdict, /region fixed, not lowered/);
});

test("a stored anchor is used as it stands and nothing is offered for storing", () => {
  const stored = at({ ...alocasia, regionDrop: 0.6, regionMode: "share" }, "2026-09-20T12:00:00Z");
  assert.equal(stored.drop, 0.6);
  assert.equal(stored.anchorStored, true);
  assert.equal(stored.anchorToStore, null);
  // settled 1084, base 730: top = 730 + (1 - 0.925 * 0.6) * 354
  assert.ok(Math.abs(stored.top! - Math.round(730 + (1 - REGION.TOP * 0.6) * (stored.settled! - 730))) <= 1);
});

// ---- synthetic records: [hour, reading] built from a list of (hours, level) stretches
function record(...stretches: [number, number | ((hour: number) => number)][]): [number, number][] {
  const out: [number, number][] = [];
  let hour = 500_000;
  for (const [length, level] of stretches) {
    for (let k = 0; k < length; k++) out.push([hour++, Math.round(typeof level === "function" ? level(k) : level)]);
  }
  return out;
}
const endOf = (hours: [number, number][]) => (hours[hours.length - 1][0] + 1) * HOUR_MS;

test("MSV4: going into soil is not a watering; the first watering teaches a span", () => {
  const hours = record(
    [20, 0],                                   // in air: nothing conducting
    [45, (k) => 13000 + Math.min(k, 10) * 140], // into dry soil, closing on the blade
    [30, (k) => 21500 - k * 12],               // watered
  );
  const region = deriveRegion({ sensorId: 10, scale: 4, hours }, endOf(hours));
  assert.equal(region.mode, "span");
  assert.equal(region.waterings.length, 1);
  assert.ok(Math.abs(region.waterings[0].levelBefore - 14400) < 50);
  assert.equal(region.ready, true);
  assert.equal(region.taught, 1);
  const drop = region.settled! - 14400;
  assert.ok(Math.abs(region.top! - (region.settled! - REGION.TOP * drop)) <= 2);
  assert.ok(Math.abs(region.bottom! - (region.settled! - REGION.BOTTOM * drop)) <= 2);
});

test("MSV4: a wetter settled level, ions or kept water, does not slide the region up", () => {
  // Until 2026-10-21 the region slid up 3000 with this settled level (rule 4); now it is fixed
  // after the second watering (rule 7).
  const dryDown = (from: number) => (k: number) => from - k * 40;
  const hours = record(
    [30, 14000], [170, dryDown(21000)],        // watering 1 at 14000, settles ~20400
    [170, dryDown(21000)],                     // watering 2 at ~14240
    [60, dryDown(24000)],                      // watering 3, fertilized: +3000 on a log scale
  );
  const before = deriveRegion({ sensorId: 10, scale: 4, hours: hours.slice(0, 360) }, (hours[359][0] + 1) * HOUR_MS);
  const after = deriveRegion({ sensorId: 10, scale: 4, hours }, endOf(hours));
  assert.equal(after.taught, 2);
  assert.equal(before.fixed, true);
  assert.ok(Math.abs(after.scaleSettled! - before.settled! - 3000) < 60, `scale moved ${after.scaleSettled! - before.settled!}`);
  assert.deepEqual([after.top, after.bottom, after.settled], [before.top, before.bottom, before.settled]);
});

test("a small watering after the region is fixed does not lower the line", () => {
  const dryDown = (from: number) => (k: number) => from - k * 40;
  const hours = record(
    [30, 14000], [170, dryDown(21000)],
    [170, dryDown(21000)],
    [60, dryDown(17500)],                      // a half watering
  );
  const full = deriveRegion({ sensorId: 10, scale: 4, hours: hours.slice(0, 360) }, (hours[359][0] + 1) * HOUR_MS);
  const small = deriveRegion({ sensorId: 10, scale: 4, hours }, endOf(hours));
  // Sensor 10, 2026-10-30: a 192 g watering (against ~462 g) settled lower and, under the old
  // rule, lowered the line ~1,150 below where the pot had been watered twice.
  assert.deepEqual([small.top, small.bottom, small.settled], [full.top, full.bottom, full.settled]);
  assert.match(small.waterings[2].verdict, /region fixed, not lowered/);
});

// Sensor 1 (MSV2, outdoors), from its 2026-10-07 calibration reset to 2026-11-19 23:00 PST: one
// watering 11-13 from the dry level (278), then a week of rain. It reads in steps of 7-9 counts.
const sensor1 = JSON.parse(
  readFileSync(new URL("./fixtures/region-sensor1-outdoors-hourly.json", import.meta.url), "utf8"),
) as RegionRawSensor;

test("outdoors: rain on soil that has not dried teaches nothing (rule 8)", () => {
  const end = deriveRegion(sensor1, endOf(sensor1.hours));
  // Until 2026-11-19 the 11-16 rain (from 315 against a scale of 316) taught a drop of 1, and the
  // mean of 38 and 1 put water now at 312: WATER NOW at 308 after a week of rain.
  const rain = end.waterings.find((w) => new Date(w.atMs).toISOString() === "2026-11-16T23:00:00.000Z")!;
  assert.equal(rain.taughtDrop, null);
  assert.match(rain.verdict, /teaches nothing/);
  assert.equal(end.taught, 1);
  assert.equal(Math.round(end.drop!), 38);
  assert.ok(sensor1.hours.at(-1)![1] > end.top!, `reading ${sensor1.hours.at(-1)![1]} against ${end.top}`);
});

test("outdoors: one-step wiggles are not waterings, rain and waterings are (rule 9)", () => {
  // The line set by hand on 2026-11-19 at the maintainer's word (dry level 278 = overdue).
  const stored = { ...sensor1, regionDrop: 44.3, regionMode: "span", regionTop: 289, regionBottom: 278, regionFull: 330, regionLineHour: 498575 };
  const end = deriveRegion(stored, endOf(sensor1.hours));
  // 34 at 0.15 of a drop of 19.5: every 7-9 count step and the nightly 278 <-> 289.
  const local = end.waterings.map((w) => new Date(w.atMs).toLocaleString("sv-SE", { timeZone: "America/Los_Angeles" }).slice(5, 13));
  assert.deepEqual(local, ["10-10 16", "10-22 07", "11-03 13", "11-13 11", "11-15 17", "11-16 15", "11-18 09", "11-18 23", "11-19 05"]);
  assert.deepEqual([end.top, end.bottom, end.settled], [289, 278, 330]);
  assert.ok(sensor1.hours.at(-1)![1] > end.top!);
});

test("a watering that taught nothing does not stop the region being fixed later", () => {
  const dryDown = (from: number, rate = 40) => (k: number) => from - k * rate;
  const hours = record(
    [30, 14000], [60, dryDown(21000)],         // watering 1 at 14000, settles ~20300
    [250, dryDown(24000)],                     // rain at ~18600, near the scale: teaches nothing
    [60, dryDown(21000)],                      // watering 3 from ~14000 completes the teaching
  );
  const region = deriveRegion({ sensorId: 10, scale: 4, hours }, endOf(hours));
  assert.equal(region.waterings.length, 3);
  assert.match(region.waterings[1].verdict, /teaches nothing/);
  assert.equal(region.taught, 2);
  assert.equal(region.fixed, true);
  assert.match(region.waterings[2].verdict, /region fixed here/);
});

test("nothing is ready before a watering has settled", () => {
  const hours = record([40, 14000], [10, 21000]);
  const region = deriveRegion({ sensorId: 10, scale: 4, hours }, endOf(hours));
  assert.equal(region.ready, false);
  assert.equal(region.waterings.length, 1);
  assert.match(region.reason, /settled/);
});

test("the receiver's row carries the region in the names it has always read", async () => {
  const { regionAutoCalRow } = await import("./region.ts");
  const ready = regionAutoCalRow(at(alocasia, "2026-09-20T12:00:00Z"));
  assert.deepEqual(Object.keys(ready), ["sensorId", "ready", "dryBound", "wetBound", "daysSinceLastWatering", "lastWateredAtMs", "region", "uncertain"]);
  assert.equal(ready.ready, true);
  assert.equal(ready.region, true);
  assert.ok(ready.dryBound! > 0 && ready.wetBound! > ready.dryBound!);
  assert.ok(JSON.stringify(ready).length < 200, "sixteen of these must fit the receiver's 4 kB document");

  const unsettled = regionAutoCalRow(at(alocasia, "2026-08-12T12:00:00Z"));
  assert.equal(unsettled.ready, false);
  assert.equal(unsettled.region, false);
  assert.equal(unsettled.dryBound, 0);
});

test("a disturbed probe is reported as uncertain, not as learning", () => {
  // A drydown, a watering that settles, then a fall of a whole scale within an hour 40 h later.
  const hours: [number, number][] = [];
  let h = 480000;
  for (let k = 0; k < 30; k++) hours.push([h++, 13000 - 10 * k]);
  for (let k = 0; k < 60; k++) hours.push([h++, 16000 - 10 * k]);
  for (let k = 0; k < 20; k++) hours.push([h++, 9000]);
  const region = deriveRegion({ sensorId: 14, scale: 4, hours }, h * 3600_000);
  assert.equal(region.disturbed, true);
  const row = regionAutoCalRow(region);
  assert.equal(row.ready, false);
  assert.equal(row.uncertain, true);
  const calm = regionAutoCalRow(deriveRegion({ sensorId: 14, scale: 4, hours: hours.slice(0, 90) }, (h - 20) * 3600_000));
  assert.equal(calm.uncertain, false);
});
