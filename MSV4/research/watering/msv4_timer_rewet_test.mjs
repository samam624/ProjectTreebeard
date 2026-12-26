// Does a watering restart the watering timer's clock? Offline, on recorded history (2026-12-23).
// Takes each recorded drydown of a probe, cuts it at every 4th hour, and appends the first 40 real hours
// that followed the real watering of the same drydown. Counts how often slope.ts restarts the clock, and
// why not when it does not: no step seen, or a step taken for the blade being pushed deeper
// (keepClockThroughDepth). Record: DisplayCenter/docs/PARENTS_UNIT_HANDOVER_PLAN_2026-12-23.md
// Run from the repo root, after refreshing the raw caches:
//   node MSV4/research/watering/msv4_timer_rewet_test.mjs [sensor airCdPf]     (no arguments: all four probes)
import { execFileSync } from "node:child_process";
import { pathToFileURL } from "node:url";
const d = process.cwd() + "/cloud/supabase/functions/receiver-snapshot";
const { runBalance } = await import(pathToFileURL(d + "/water-balance.ts"));
const { slopeHourly } = await import(pathToFileURL(d + "/slope.ts"));
const PY = "import sys,json; sys.path.insert(0,'MSV4/research/common'); import msv4_watering_model as m; print(json.dumps(m.cloud_hour_rows(int(sys.argv[1]))))";
// Sensor 13's one watering (2026-12-17 21 h PST) came at its insertion, so the rule has no record of it.
const UNSEEN = { 13: [499325] };
const FROM = { 14: 498900 };       // sensor 14 in soil from here
const all = process.argv.length > 3 ? [[Number(process.argv[2]), Number(process.argv[3])]]
  : [[10, 15.20], [11, 15.13], [13, 15.11], [14, 23.7825]];
for (const [s, air] of all) {
  const rows = JSON.parse(execFileSync("python", ["-c", PY, String(s)], { maxBuffer: 1 << 28 }));
  const by = new Map(rows.map((r) => [r.hour, r]));
  const run = runBalance(rows, air);
  const waters = (UNSEEN[s] ?? []).map((h) => ({ h, unseen: true }));
  for (const g of run.segments) for (const w of g.waterings) if (run.first + w.i > (FROM[s] ?? 0)) waters.push({ h: run.first + w.i });
  let n = 0, kept = 0, noStep = 0, depth = 0;
  for (const w of waters) {
    const start = w.h + (w.unseen ? 1 : 0);
    const end = Math.min(rows.at(-1).hour, (waters.find((x) => x.h > w.h)?.h ?? 1e9) - 1);
    for (let t = start + 36; t <= end; t += 4) {
      const dry = by.get(t - 1), wet = by.get(start + 1);
      if (!dry || !wet || dry.y === null || wet.y === null || wet.y - dry.y < 700) continue;
      const seq = [];
      for (let h = Math.max(rows[0].hour, start - (w.unseen ? 0 : 60)); h < t; h++) if (by.has(h)) seq.push(by.get(h));
      for (let k = 0; k < 40; k++) if (by.has(start + k)) seq.push({ ...by.get(start + k), hour: t + k });
      const r = runBalance(seq, air);
      const step = r.events.some((e) => Math.abs(r.first + e.i - t) <= 3 && /watering|unconfirmed|merged/.test(e.kind));
      const c = slopeHourly(r).cycle.at(-1);
      n++;
      if (c !== null && Math.abs(r.first + c - t) <= 3) kept++;
      else if (step) depth++;
      else noStep++;
    }
  }
  console.log(`sensor ${s}, air Cd ${air} pF: ${n} waterings; clock restarted ${kept}; taken for a depth push ${depth}; no step seen ${noStep}`);
}
