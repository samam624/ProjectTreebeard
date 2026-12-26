// Rain, replayed on the recorded MSV4 dry-downs (2026-12-24; no MSV4 has been rained on yet). Two questions:
//   1. Is there one green line per rain, and none for heat?
//   2. Does rain raise the card and end WATER NOW, and does the reminder still come when the pot dries out again?
// Both use plant-dashboard waterLeftOfRun, which DisplayCenter/scripts/verify_water_left.mjs holds equal to the receiver.
// Record: cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md. Run from the repo root, after refreshing the raw caches
// (fetch_supabase_history.py --raw --cache, sensors 10 11 13 14):  node cloud/scripts/rain_replay_test.mjs
import { execFileSync } from "node:child_process";
import { pathToFileURL } from "node:url";
const FN = pathToFileURL(process.cwd() + "/cloud/supabase/functions/").href;
const { runBalance } = await import(FN + "receiver-snapshot/water-balance.ts");
const { waterLeftOfRun } = await import(FN + "plant-dashboard/water-left-history.ts");
const PY = "import sys,json; sys.path.insert(0,'MSV4/research/common'); import msv4_watering_model as m; print(json.dumps({s:m.cloud_hour_rows(s) for s in (10,11,13,14)}))";
const all = JSON.parse(execFileSync("python", ["-c", PY], { maxBuffer: 1 << 29 }));
const AIR = { 10: 15.20, 11: 15.13, 13: 15.11, 14: 23.7825 };
// How the soil wetted, hour by hour, in 11 rains at outdoor sensor 1 (10-22 to 12-03; share of each rain's own rise).
const RAINS = [
  [0, 0.88, 1.0],
  [0, 0.15, 0.15, 0.36, 0.98, 0.98, 0.98, 0.98, 0.98, 1.0],
  [0, 0.65, 1.0],
  [0, 0.49, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 0.86, 1.0],
  [0, 0.02, 0.26, 0.26, 0.26, 0.51, 0.85, 1.0],
  [0, 0.31, 1.0],
  [0, 0.55, 0.55, 0.55, 0.55, 0.55, 0.55, 0.55, 0.55, 0.55, 1.0],
  [0, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.28, 1.0],
  [0, 0.11, 0.21, 0.21, 0.21, 0.21, 0.21, 0.56, 1.0],
  [0, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.01, 0.44, 0.45, 0.76, 1.0],
  [0, 0.43, 0.45, 0.76, 1.0]
];
const ramp = (h) => Array.from({ length: h + 1 }, (_, i) => i / h);
const KINDS = [["real rain shapes", RAINS], ["12 and 24 h drizzle", [ramp(12), ramp(24)]], ["1 h pour", [ramp(1)]]];
const SOAKS = [[1, "full soak"], [0.5, "half (log scale)"], [0.25, "a quarter"]];

const dryDowns = [];
for (const s in all) {
  const run = runBalance(all[s], AIR[s]), R = run.hours.map(h => h.rsoil), w = [];
  for (let i = 3; i < R.length; i++) if (R[i] && R[i - 1] && run.ctx[i] === "soil" && R[i] < 0.45 * R[i - 1] && (!w.length || i - w.at(-1) > 24)) w.push(i);
  w.forEach((a, k) => {
    const d = [];
    for (let i = a + 2; i < (w[k + 1] ?? R.length) - 2; i++) {
      const h = run.hours[i];
      if (run.ctx[i] === "air" || !h.rsoil || !(h.cs > 0) || h.tip === null) break;
      d.push(h);
    }
    if (d.length > 96) dryDowns.push(d);
  });
}
const ruleOf = (h) => waterLeftOfRun({ first: 0, hours: h, ctx: h.map(() => "soil") });
const linesOf = (h) => ruleOf(h).marks;
// The dry-down up to hour t, then rain p taking R and C the share `soak` of the way back to just-watered, then the drying after it.
const rained = (d, t, p, soak) => {
  const A = d[t], B = d[4], lr = soak * Math.log(B.rsoil / A.rsoil), lc = soak * Math.log(B.cs / A.cs), h = d.slice(0, t + 1);
  p.forEach((v, i) => { if (i) h.push({ ...A, tip: d[Math.min(t + i, d.length - 1)].tip, rsoil: A.rsoil * Math.exp(v * lr), cs: A.cs * Math.exp(v * lc) }); });
  const end = h.at(-1);
  for (let i = 1; i < 30; i++) { const x = d[Math.min(4 + i, d.length - 1)]; h.push({ ...end, rsoil: end.rsoil * x.rsoil / B.rsoil, cs: end.cs * x.cs / B.cs }); }
  return h;
};
const pct = (a, n) => `${(100 * a / n).toFixed(0)} %`;

console.log(`${dryDowns.length} dry-downs\n\n1. Lines: share of rains with a line (with two)`);
for (const [soak, how] of SOAKS.slice(0, 2)) for (const [kind, ps] of KINDS) {
  const out = [];
  for (const [lo, hi, label] of [[1.1, 1.65, "still wet, under 1.65x"], [1.65, 2.7, "to 2.7x"], [2.7, 5, "to 5x"], [5, 999, "over 5x"]]) {
    let n = 0, one = 0, two = 0;
    for (const d of dryDowns) for (let t = 30; t < d.length - 2; t += 7) {
      const x = d[t].rsoil / d[4].rsoil; if (x < lo || x >= hi) continue;
      for (const p of ps) { const m = linesOf((rained(d, t, p, soak))).filter(k => k.t / 3600000 > t).length; n++; if (m) one++; if (m > 1) two++; }
    }
    out.push(`${label}: ${pct(one, n)} (${pct(two, n)}) of ${n}`);
  }
  console.log(`  ${kind}, ${how}. Resistance before the rain against just watered: ${out.join("; ")}`);
}
for (const swing of [10, 20, 30]) for (const k of [0.003, 0.02, 0.03]) {
  const bad = dryDowns.filter(d => linesOf((d.map((x, i) => { const dT = swing * Math.max(0, Math.sin(2 * Math.PI * i / 24)); return { ...x, tip: x.tip + dT, rsoil: x.rsoil * Math.exp(-k * dT) }; }))).length > 1).length;
  console.log(`  no rain, +${swing} C every noon, soil ${(100 * k).toFixed(1)} %/C: false lines in ${bad} of ${dryDowns.length}`);
}

console.log("\n2. The card (reminder at 10 %), on the dry-downs that reach it");
const SPAN = 4.25, LINE = 10, CLEAR = 10;
const y = (x) => Math.log(x.rsoil / x.cs) + 0.033 * (x.tip - 20);
const mid = (a) => { a = [...a].sort((p, q) => p - q); return (a[(a.length - 1) >> 1] + a[a.length >> 1]) / 2; };
// The soil's real level, on the scale the dry-down started with; then the card's WATER NOW (WaterLeft.h decide), by hour.
const real = (h, wet) => h.map((_, i) => 100 * (1 - (mid(h.slice(Math.max(0, i - 5), i + 1).map(y)) - wet) / SPAN));
const card = (h) => {
  const { left, marks } = ruleOf(h), watered = new Set(marks.filter(m => m.kind === "watering").map(m => m.t / 3600000));
  let since = -1, last = -1;
  return left.map((v, i) => {
    if (watered.has(i)) { since = -1; last = i; }
    if (v !== null && i >= 11 && (last < 0 || i - last >= 6)) {
      if (since >= 0 && v >= LINE + CLEAR) since = -1;
      if (since < 0 && v <= LINE) since = i;
    }
    return { left: v, since };
  });
};
const dry = dryDowns.map(d => ({ d, wet: mid(d.slice(4, 10).map(y)) })).filter(({ d, wet }) => mid(real(d, wet).slice(-12)) <= 8);
const wetTo = (d, h, p, soak) => {              // rain p onto the end of h; returns the hour of d as wet as it left the pot
  const A = h.at(-1), B = d[4], lr = soak * Math.log(B.rsoil / A.rsoil), lc = soak * Math.log(B.cs / A.cs);
  for (const v of p.slice(1)) h.push({ ...A, rsoil: A.rsoil * Math.exp(v * lr), cs: A.cs * Math.exp(v * lc) });
  return soak === 1 ? 4 : d.findIndex((x, i) => i > 4 && x.rsoil >= h.at(-1).rsoil);
};
for (const [soak, how] of SOAKS) for (const [kind, ps] of KINDS) {
  let n = 0, stuck = 0, three = 0, none = 0; const off = [], late = [];
  for (const { d, wet } of dry) for (const p of ps) {
    const h = d.slice(), T = real(d, wet);
    wetTo(d, h, p, soak);
    for (let i = 0; i < 12; i++) h.push(h.at(-1));
    const now = card(h).at(-1), is = real(h, wet).at(-1);
    n++; off.push(now.left - is); if (is >= 20 && now.since >= 0) stuck++;
    // Three such rains, each when the pot is down to 25 %, then it dries out.
    const at = T.findIndex((v, i) => i > 30 && v <= 25), g = d.slice(0, at + 1);
    for (let r = 0; r < 3; r++) {
      const k = wetTo(d, g, p, soak), next = r < 2 ? T.findIndex((v, i) => i > k && v <= 25) : d.length;
      g.push(...d.slice(k + 1, next));
    }
    const { since } = card(g).at(-1), G = real(g, wet);
    three++; if (since < 0) none++; else late.push((since - 1 - G.findLastIndex(v => v > LINE)) / 24);
  }
  const range = (a) => `${Math.min(...a).toFixed(1)} to ${Math.max(...a).toFixed(1)}`;
  console.log(`  ${kind}, ${how}: 12 h later WATER NOW is still on though the soil is over 20 % in ${stuck} of ${n}, card minus soil ${range(off)} points; after three such rains no reminder by the end of the record in ${none} of ${three}, otherwise ${late.length ? range(late) : "-"} days from the real 10 %`);
}
