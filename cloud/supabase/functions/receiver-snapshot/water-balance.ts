// The water-balance watering model for MSV4 probes (moisture scale 4), ported from
// MSV4/research/common/msv4_watering_model.py with its 2026-12-07 defaults: WINDOW "balance",
// REFILL_COMBINE "teach-weighted", LINE_ABOVE_DRY 1. That script is the reference; the
// water-balance.test.ts parity test replays its exported records hour by hour against this file
// (fixtures/water-balance-*.json, written by `msv4_watering_model.py --export-parity`).
//
// What it does, hour by hour and causally (record and scores: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md):
//  - Each hour is in soil, in AIR, HOT (sun, a hot bath) or a GAP. Advice holds through them.
//  - A step in the stored moisture number is an insertion (out of air), a watering (number,
//    soil capacitance and contact capacitance all rose), an unconfirmed rise (taken as a watering,
//    never teaches) or a shift (a knock, spliced out). A return to soil after an unheard absence is
//    spliced; after hours in AIR it is a new pot.
//  - The first two confirmed waterings teach: the usual interval, the usual step, and how
//    consistently each reading measured those two (full) refills.
//  - After teaching, the pot is a running water balance: what the last watering left, plus the
//    refill this watering measured (soil capacitance and stored number, weighted by that
//    consistency), drying exponentially so that from full it reaches the usual watering point
//    after the usual interval. The absolute level is never read again: after a small top-up
//    near the blade the level reads wetter than the pot for days, the refill does not.
//
// It needs the probe's direct capacitance in air (Cd, pF) for the soil capacitance. With Cp
// compiled into the firmware (every final MSV4 build) that is one number per board; when none
// is stored it is taken from the air hours before the first insertion, and without one the
// refill falls back to the stored number alone.

export type BalanceRow = {
  hour: number;              // hours since 1970-01-01 UTC
  n: number;                 // readings that hour
  open: number | null;       // share of them reading nothing conducting
  y: number | null;          // median stored moisture number (not open)
  cd: number | null;         // median direct capacitance, pF
  cm: number | null;         // median contact capacitance, pF (0 when open)
  rsoil: number | null;      // median Rsoil, ohm (not open)
  tip: number | null;        // median tip temperature, C
  cs?: number | null;        // test only: a soil capacitance given directly (overrides cd/cm)
};

export type BalanceHourOut = { state: string; balance: number | null };

export type BalanceStatus = {
  ready: boolean;                     // taught, in the soil, with a verdict
  reason: string;
  learning: boolean;                  // in soil, not yet taught
  uncertain: boolean;                 // out of the soil, or moved to new soil after it had learned
  fraction: number | null;            // share of the usable drop left (1 just watered, 0.075 water now, -0.12 overdue)
  verdict: string | null;             // "ok" | "water now" | "overdue"
  percent: number | null;             // display percent: 0 % at water now, -21 % at overdue
  step: number | null;                // taught step in stored-number units
  usualIntervalHours: number | null;
  lastWateredHour: number | null;
  hoursSinceWatering: number | null;
  soonerThanUsual: boolean;           // the verdict says water within a third of the usual interval
  cdAir: number | null;
  cdAirSource: "stored" | "auto" | "none";
  waterings: { hour: number; kind: string; dy: number; dcs: number | null; confirmed: boolean }[];
};

export const BALANCE = {
  AIR_CM_PF: 8.0,
  AIR_RSOIL_OHM: 30000.0,
  // Dry soil must never read as air: msv4_watering_model.py has the measurements behind these.
  AIR_RSOIL_ANY_OHM: 85000.0,
  AIR_CS_PF: 1.2,
  AIR_SURE_RSOIL_OHM: 110000.0,
  AIR_SURE_CS_PF: 0.5,
  AIR_JUMP_HOURS: 6,
  AIR_JUMP_READINGS: 3,
  AIR_JUMP_CS_PF: 1.0,
  AIR_JUMP_RSOIL: 1.35,
  HOT_ABOVE_C: 6.0,
  HOT_ABS_C: 32.0,
  CONTEXT_HOURS: 72,
  STEP_PRE_H: 4,
  STEP_POST_H: 3,
  STEP_SIGMA: 10.0,
  STEP_FLOOR: 500.0,
  NOISE_FLOOR: 25.0,
  SETTLE_H: [12, 24] as const,
  STEP_AT: [12, 24] as const,
  SPLICE_MAX_GAP_H: 48,
  RETURN_SETTLE_H: 3,
  TEACH: 2,
  F_OPEN: 0.075,
  F_OVERDUE: -0.12,
  BALANCE_CAP: 1.0,
  PROVISIONAL_FROM_H: 6,
  REFILL_WETTER: true,
  SPREAD_FLOOR: 0.05,
  WEIGHT_RANGE: [0.1, 0.9] as const,
  LINE_ABOVE_DRY: 1.0,
  AIR_REF_RSOIL_OHM: 50000.0,
  AIR_REF_MIN_HOURS: 3,
  SOONER_THAN_USUAL: 1 / 3,          // display note only: never changes the verdict (2026-12-07)
};

type Ctx = "gap" | "air" | "soil" | "hot";

type Watering = {
  i: number;
  pre: number | null;
  stepRaw: number;
  settled: number | null;
  nextI: number | null;
  preCs: number | null;
  settledCs: number | null;
  confirmed: boolean;
  carried: number | null;
  settleFrom: number | null;
};

type Taught = {
  at: number;
  line: number;
  sref: number;
  step: number;
  intervalH: number;
  csLine?: number;
  csStep?: number;
  ySpread?: number;
  csSpread?: number;
};

type Segment = { start: number; waterings: Watering[]; taught: Taught | null };

const anchorOf = (w: Watering) => (w.settleFrom === null ? w.i : w.settleFrom);

// Python's statistics.median over the non-null values, or null below `minimum` of them.
export function med(values: (number | null | undefined)[], minimum = 1): number | null {
  const v = values.filter((x): x is number => x !== null && x !== undefined).sort((a, b) => a - b);
  if (v.length < minimum || v.length === 0) return null;
  const m = v.length >> 1;
  return v.length % 2 ? v[m] : (v[m - 1] + v[m]) / 2;
}

const mean = (v: number[]) => v.reduce((a, b) => a + b, 0) / v.length;

// Python slice semantics (negative indices count from the end; bounds clamp).
function pySlice<T>(arr: T[], start: number, stop: number): T[] {
  const n = arr.length;
  const norm = (x: number) => (x < 0 ? Math.max(0, n + x) : Math.min(n, x));
  return arr.slice(norm(start), norm(stop));
}

const range = (a: number, b: number) => {
  const out: number[] = [];
  for (let x = a; x < b; x++) out.push(x);
  return out;
};

export function soilCapacitance(cd: number | null, cm: number | null, cdAir: number | null): number | null {
  if (cd === null || cm === null || cdAir === null || cm <= 0) return null;
  const cx = cd - cdAir;
  return cx * (1 + cx / cm);
}

// The air value when none is stored: the median Cd of the air hours before the first in-soil hour.
export function autoAirCd(rows: BalanceRow[]): number | null {
  const air: number[] = [];
  for (const r of rows) {
    if (r.n === 0) continue;
    const dry = (r.open ?? 0) >= 0.5 || r.y === null || (r.rsoil !== null && r.rsoil > BALANCE.AIR_REF_RSOIL_OHM);
    if (!dry) break;
    if (r.cd !== null) air.push(r.cd);
  }
  return air.length >= BALANCE.AIR_REF_MIN_HOURS ? med(air) : null;
}

type Hour = { n: number; open: number | null; y: number | null; cs: number | null; cm: number | null; rsoil: number | null; tip: number | null };

function denseHours(rows: BalanceRow[], cdAir: number | null): { first: number; hours: Hour[] } {
  const sorted = [...rows].sort((a, b) => a.hour - b.hour);
  const first = sorted[0].hour;
  const last = sorted[sorted.length - 1].hour;
  const byHour = new Map(sorted.map((r) => [r.hour, r]));
  const hours: Hour[] = [];
  for (let h = first; h <= last; h++) {
    const r = byHour.get(h);
    if (!r || r.n === 0) {
      hours.push({ n: 0, open: null, y: null, cs: null, cm: null, rsoil: null, tip: null });
      continue;
    }
    const cs = r.cs !== undefined ? r.cs : ((r.open ?? 0) >= 0.5 ? null : soilCapacitance(r.cd, r.cm, cdAir));
    hours.push({ n: r.n, open: r.open, y: r.y, cs, cm: r.cm, rsoil: r.rsoil, tip: r.tip });
  }
  return { first, hours };
}

export function verdictOf(value: number): string {
  if (value <= BALANCE.F_OVERDUE) return "overdue";
  return value <= BALANCE.F_OPEN ? "water now" : "ok";
}

export function balanceEstimate(T: Taught, w: Watering, elapsed: number, full: number, provisional: number | null = null): number {
  const span = T.csStep;
  const interval = T.intervalH;
  const rcOk = !!(span && span > 0 && w.preCs !== null);
  if (!rcOk && !(T.step && w.pre !== null)) return full;
  const carried = w.carried !== null ? w.carried : BALANCE.BALANCE_CAP;
  let refill: number | null;
  if (rcOk) {
    const settled = w.settledCs !== null ? w.settledCs : provisional;
    refill = settled === null ? null : Math.max(0, settled - (w.preCs as number)) / (span as number);
  } else {
    refill = w.settled === null ? null : Math.max(0, w.settled - (w.pre as number)) / T.step;
  }
  if (rcOk && refill !== null && w.settled !== null && T.step && T.csSpread !== undefined && T.ySpread !== undefined) {
    // Weight each reading by how consistently it measured the two (full) teaching refills.
    const ry = Math.max(0, w.settled - (w.pre as number)) / T.step;
    const wc = 1 / Math.max(BALANCE.SPREAD_FLOOR, T.csSpread) ** 2;
    const wy = 1 / Math.max(BALANCE.SPREAD_FLOOR, T.ySpread) ** 2;
    const share = Math.min(BALANCE.WEIGHT_RANGE[1], Math.max(BALANCE.WEIGHT_RANGE[0], wc / (wc + wy)));
    refill = share * refill + (1 - share) * ry;
  } else if (rcOk && refill !== null && BALANCE.REFILL_WETTER && w.settled !== null && T.step) {
    refill = Math.max(refill, Math.max(0, w.settled - (w.pre as number)) / T.step);
  }
  const a = BALANCE.LINE_ABOVE_DRY;
  const k = Math.log((1 + a) / a) / interval;
  const top = BALANCE.BALANCE_CAP + a;
  const water = refill === null ? top : Math.min(top, Math.max(0, carried + a) + refill);
  return water * Math.exp(-k * elapsed) - a;
}

export type BalanceRun = {
  first: number;
  ctx: Ctx[];
  state: string[];
  balance: (number | null)[];
  segments: Segment[];
  events: { i: number; kind: string; dy: number; dcs: number | null }[];
  hours: Hour[];
  ys: (number | null)[];                // stored moisture with handling offsets spliced out
  cs: (number | null)[];                // soil capacitance, spliced like the stored number
};

// Whether any reading of the hour can tell soil from air. A repeated packet carries the last moisture number without the
// values behind it: an hour of nothing else is a gap, not air.
const located = (h: Hour) => h.n > 0 && (h.y !== null || (h.open ?? 0) > 0);

// Whether hour i was measured in air; ctx is filled up to i. Sure, or likely AND reached in a jump: soil
// dries over hours, a pull is sudden.
function isAir(hours: Hour[], ctx: Ctx[], i: number): boolean {
  const B = BALANCE;
  const h = hours[i];
  if ((h.open ?? 0) >= 0.5 || h.y === null) return true;
  if (h.rsoil !== null && h.rsoil > B.AIR_SURE_RSOIL_OHM && (h.cs === null || h.cs < B.AIR_SURE_CS_PF)) return true;
  const likely = (h.cs === null || h.cs < B.AIR_CS_PF) && (
    (h.rsoil !== null && h.rsoil > B.AIR_RSOIL_ANY_OHM) ||
    (h.cm !== null && h.cm < B.AIR_CM_PF && (h.rsoil === null || h.rsoil > B.AIR_RSOIL_OHM)));
  if (!likely) return false;
  // Already in air, or nothing recent in the soil to compare with: the limits decide.
  const from = Math.max(0, i - B.AIR_JUMP_HOURS);
  let last = i - 1;
  while (last >= from && ctx[last] === "gap") last--;
  if (last < from || ctx[last] === "air") return true;
  const recent: Hour[] = [];
  for (let j = i - 1; j >= from && recent.length < B.AIR_JUMP_READINGS; j--) if (ctx[j] === "soil") recent.push(hours[j]);
  const wasCs = med(recent.map((r) => r.cs));
  const wasRsoil = med(recent.map((r) => r.rsoil));
  if (h.cs === null || wasCs === null) return true;
  return wasCs - h.cs >= B.AIR_JUMP_CS_PF ||
    (h.rsoil !== null && wasRsoil !== null && h.rsoil >= B.AIR_JUMP_RSOIL * wasRsoil);
}

export function runBalance(rows: BalanceRow[], cdAir: number | null): BalanceRun {
  const { first, hours } = denseHours(rows, cdAir);
  const n = hours.length;
  const B = BALANCE;
  const ctx: Ctx[] = new Array(n).fill("gap");
  for (let i = 0; i < n; i++) {
    if (!located(hours[i])) continue;
    ctx[i] = isAir(hours, ctx, i) ? "air" : "soil";
  }
  for (let i = 0; i < n; i++) {
    const h = hours[i];
    if (ctx[i] !== "soil" || h.tip === null) continue;
    const past: number[] = [];
    for (let j = Math.max(0, i - B.CONTEXT_HOURS); j < i; j++) {
      if (ctx[j] === "soil" && hours[j].tip !== null) past.push(hours[j].tip as number);
    }
    const base = med(past);
    if (h.tip > B.HOT_ABS_C || (base !== null && past.length >= 12 && h.tip - base > B.HOT_ABOVE_C)) ctx[i] = "hot";
  }

  let offset = 0;
  let csOffset = 0;
  const cs: (number | null)[] = new Array(n).fill(null);
  const ys: (number | null)[] = new Array(n).fill(null);
  const tips = hours.map((h) => h.tip);
  const events: BalanceRun["events"] = [];
  const segments: Segment[] = [];
  let seg: Segment | null = null;
  let lastSoil: number | null = null;
  let skipUntil = -1;
  let steadyFrom = -1;
  let pending: { ir: number; before: number | null; rBefore: number | null; il: number; gap: number } | null = null;
  const balance: (number | null)[] = new Array(n).fill(null);
  const state: string[] = new Array(n).fill("-");

  const soilWindow = (a: number, b: number) => {
    const out: number[] = [];
    for (let j = Math.max(0, a); j < Math.min(n, b); j++) if (ctx[j] === "soil" && ys[j] !== null) out.push(ys[j] as number);
    return out;
  };
  const noise = (i: number) => {
    const vals: number[] = [];
    for (let j = Math.max(0, i - B.CONTEXT_HOURS); j < i; j++) if (ctx[j] === "soil" && hours[j].y !== null) vals.push(hours[j].y as number);
    const diffs = vals.slice(1).map((b, k) => b - vals[k]);
    if (diffs.length < 6) return 100;
    const m = med(diffs) as number;
    return Math.max(B.NOISE_FLOOR, 1.4826 * (med(diffs.map((d) => Math.abs(d - m))) as number));
  };
  const rate24 = (i: number) => {
    const a = med(soilWindow(i - 2, i + 1));
    const b = med(soilWindow(i - 26, i - 23));
    if (a === null || b === null || seg === null) return null;
    if (seg.waterings.some((w) => w.i <= i && w.i > i - 26)) return null;
    return (a - b) / 24;
  };
  const returnChange = (last: number, now: number, since: number, series: (number | null)[]) => {
    const change = (values: (number | null)[], lag: number) => {
      const a = pySlice(values, last - lag - 2, last - lag + 1);
      const b = pySlice(values, now - lag - 1, now - lag + 1);
      if (!a.includes(null) && !b.includes(null)) {
        const mb = med(b);
        const ma = med(a);
        if (mb === null || ma === null) return null;
        return mb - ma;
      }
      return null;
    };
    const tipChange = change(tips, 0);
    const candidates: [number, number, number][] = [];
    for (let lag = 24; lag <= B.CONTEXT_HOURS; lag += 24) {
      if (last - lag - 2 < since || now - lag >= last) continue;
      if (pySlice(ctx, last - lag - 2, now - lag + 1).some((c) => c !== "soil")) continue;
      const delta = change(series, lag);
      if (delta !== null) {
        const temp = change(tips, lag);
        const distance = temp !== null && tipChange !== null ? Math.abs(temp - tipChange) : Infinity;
        candidates.push([distance, lag, delta]);
      }
    }
    if (!candidates.length) return null;
    candidates.sort((p, q) => p[0] - q[0] || p[1] - q[1] || p[2] - q[2]);
    return candidates[0][2];
  };

  const bookWatering = (k: number, dy: number, confirmed: boolean) => {
    const s = seg as Segment;
    if (!confirmed && s.taught === null) s.waterings.length = 0;
    const preS = med(soilWindow(k - 6, k));
    if (s.waterings.length) s.waterings[s.waterings.length - 1].nextI = k;
    const preCs = med(pySlice(cs, Math.max(s.start, k - 6), k), 3);
    let carried: number | null = null;
    if (s.taught) {
      for (let j = k - 1; j >= Math.max(s.start, k - 72); j--) {
        if (balance[j] !== null) { carried = balance[j]; break; }
      }
    }
    s.waterings.push({ i: k, pre: preS, stepRaw: dy, settled: null, nextI: null, preCs, settledCs: null,
      confirmed, carried, settleFrom: null });
  };

  for (let i = 0; i < n; i++) {
    const h = hours[i];
    const c = ctx[i];
    if (c === "soil") {
      let hotOnly = lastSoil !== null;
      if (lastSoil !== null) for (let j = lastSoil + 1; j < i; j++) if (ctx[j] !== "hot") { hotOnly = false; break; }
      if (lastSoil !== null && i - lastSoil > 1 && seg !== null && !hotOnly) {
        // A return that never settled (RETURN_SETTLE_H) does not end the absence: it runs on from the
        // same last settled soil hour. 2026-12-12: one wet-blade hour on the bench counted as a return,
        // and sensor 10's insertion a day later was spliced onto a pot it had left 22 days before.
        if (pending) pending = Object.assign({}, pending, { ir: i, gap: i - pending.il - 1 });
        else {
          let il = lastSoil;
          // 2026-12-23: the last hour heard was itself the first of a rise the step test had no time to judge (a
          // receiver restart in the hour after a watering). Measure from the hour before it, or that wet hour
          // hides the watering.
          const y1 = hours[il].y;
          const y0 = il - 1 >= seg.start && ctx[il - 1] === "soil" ? hours[il - 1].y : null;
          const lastW = seg.waterings.length ? seg.waterings[seg.waterings.length - 1].i : -1;
          if (y1 !== null && y0 !== null && lastW < il && y1 - y0 > Math.max(B.STEP_SIGMA * noise(il), B.STEP_FLOOR)) il -= 1;
          pending = { ir: i, before: med(soilWindow(il - 2, il + 1)), rBefore: rate24(il), il, gap: i - il - 1 };
        }
      }
      if (seg === null) {
        seg = { start: i, waterings: [], taught: null };
        segments.push(seg);
        events.push({ i, kind: "insertion", dy: 0, dcs: null });
        skipUntil = i + 24;
        steadyFrom = i;
      }
      if (pending && i >= pending.ir + B.RETURN_SETTLE_H) {
        const { ir, before, rBefore, il, gap } = pending;
        const after = med([i - 1, i].filter((j) => ctx[j] === "soil" && hours[j].y !== null).map((j) => hours[j].y));
        let unseen = true;
        for (let j = il + 1; j < ir; j++) if (ctx[j] === "air") { unseen = false; break; }
        // Measured in AIR means handled, and nothing says it went back into the same pot: always a new
        // segment (maintainer 2026-12-14). Only an unheard absence is spliced.
        if (unseen && gap <= B.SPLICE_MAX_GAP_H && before !== null && after !== null) {
          const since = seg.waterings.length ? seg.waterings[seg.waterings.length - 1].i + B.SETTLE_H[0] : seg.start;
          const change = returnChange(il, i, since, ys);
          const expect = before + (change !== null ? change : (rBefore ?? 0) * (i - il));
          const delta = (after - offset) - expect;
          const beforeCs = med(pySlice(cs, Math.max(seg.start, il - 2), il + 1));
          const afterCs = med([hours[i - 1].cs, hours[i].cs]);
          let newCsOffset: number | null = null;
          if (beforeCs !== null && afterCs !== null) newCsOffset = afterCs - beforeCs - (returnChange(il, i, since, cs) ?? 0);
          const preCm: number[] = [];
          for (let j = Math.max(seg.start, il - 3); j < il + 1; j++) if (ctx[j] === "soil" && hours[j].cm !== null) preCm.push(hours[j].cm as number);
          const postCm = med([hours[i - 1].cm, hours[i].cm]);
          const gapDcs = newCsOffset === null ? null : newCsOffset - csOffset;
          const capFloor = Math.max(0.5, 0.1 * (seg.taught?.csStep ?? 0));
          const watered = unseen && delta > Math.max(B.STEP_SIGMA * noise(il + 1), B.STEP_FLOOR) &&
            gapDcs !== null && gapDcs > capFloor && preCm.length > 0 && postCm !== null && postCm > Math.max(...preCm);
          if (!watered) {
            offset += delta;
            if (newCsOffset !== null) csOffset = newCsOffset;
          }
          for (let j = ir; j < i; j++) if (hours[j].y !== null && ctx[j] === "soil") ys[j] = (hours[j].y as number) - offset;
          steadyFrom = ir;
          if (watered) {
            const lastW = seg.waterings.length ? seg.waterings[seg.waterings.length - 1] : null;
            if (lastW !== null && lastW.nextI === null && ir - anchorOf(lastW) < B.SETTLE_H[1]) {
              lastW.settleFrom = ir;
              lastW.stepRaw += delta;
              events.push({ i: ir, kind: "pour merged", dy: delta, dcs: gapDcs });
            } else {
              bookWatering(ir, delta, true);
              events.push({ i: ir, kind: "watering", dy: delta, dcs: gapDcs });
            }
          } else {
            events.push({ i: ir, kind: "return (spliced)", dy: delta, dcs: null });
          }
        } else {
          seg = { start: ir, waterings: [], taught: null };
          segments.push(seg);
          offset = 0;
          csOffset = 0;
          for (let j = ir; j < i; j++) if (hours[j].y !== null && ctx[j] === "soil") ys[j] = hours[j].y;
          events.push({ i: ir, kind: "insertion", dy: 0, dcs: null });
          skipUntil = ir + 24;
          steadyFrom = ir;
        }
        pending = null;
        skipUntil = Math.max(skipUntil, i + B.STEP_PRE_H);
        for (let j = ir; j < i; j++) cs[j] = hours[j].cs !== null ? (hours[j].cs as number) - csOffset : null;
      }
      lastSoil = i;
      ys[i] = h.y !== null ? h.y - offset : null;
      cs[i] = h.cs !== null ? h.cs - csOffset : null;
    }

    // step detection, confirmed STEP_POST_H - 1 hours after the step hour
    let k = i - (B.STEP_POST_H - 1);
    if (seg !== null && k > seg.start + B.STEP_PRE_H && k > skipUntil && pending === null) {
      const postIdx = range(k, i + 1).filter((j) => ctx[j] === "soil" && hours[j].y !== null);
      const preIdx: number[] = [];
      for (let j = k - 1; j >= Math.max(seg.start, steadyFrom, k - 12); j--) {
        if (ctx[j] === "soil" && hours[j].y !== null) preIdx.push(j);
        if (preIdx.length === B.STEP_PRE_H) break;
      }
      preIdx.reverse();
      if (postIdx.length === B.STEP_POST_H && preIdx.length >= 3) {
        const pre = med(preIdx.map((j) => hours[j].y)) as number;
        const post = med(postIdx.map((j) => hours[j].y)) as number;
        const trend: number[] = [];
        for (let j = k - 13; j < k; j++) {
          if (j > 0 && ctx[j] === "soil" && ctx[j - 1] === "soil" && hours[j].y !== null && hours[j - 1].y !== null) {
            trend.push((hours[j].y as number) - (hours[j - 1].y as number));
          }
        }
        const centres = mean(postIdx) - mean(preIdx);
        const dy = post - pre - (trend.length >= 6 ? (med(trend) as number) * centres : 0);
        if (Math.abs(dy) > Math.max(B.STEP_SIGMA * noise(k), B.STEP_FLOOR)) {
          const preCs = med(preIdx.map((j) => hours[j].cs));
          const postCs = med(postIdx.map((j) => hours[j].cs));
          const dcs = preCs === null || postCs === null ? null : postCs - preCs;
          // place the step on the hour of the biggest jump in its direction (first on ties)
          let best: number | null = null;
          let bestVal = -Infinity;
          for (let j = k - 1; j < i + 1; j++) {
            if (j - 1 < 0) continue;
            const a = hours[j].y;
            const b = hours[j - 1].y;
            if (a === null || b === null) continue;
            const d = dy > 0 ? a - b : -(a - b);
            if (d > bestVal) { bestVal = d; best = j; }
          }
          if (best !== null) k = best;
          const capFloor = Math.max(0.5, 0.1 * (seg.taught?.csStep ?? 0));
          const preCm = preIdx.map((j) => hours[j].cm).filter((v): v is number => v !== null);
          const postCm = med(postIdx.map((j) => hours[j].cm));
          const cmRise = preCm.length > 0 && postCm !== null && postCm > Math.max(...preCm);
          let kind: string;
          if (dy > 0 && (dcs === null || dcs > capFloor) && cmRise) kind = "watering";
          else if (dy > 0 && (dcs === null || dcs > 0.5 || cmRise)) kind = "unconfirmed rise";
          else kind = "shift";
          const lastW = seg.waterings.length ? seg.waterings[seg.waterings.length - 1] : null;
          const rawKind = kind;
          if ((kind === "watering" || kind === "unconfirmed rise") && lastW !== null && lastW.nextI === null &&
            k - anchorOf(lastW) < B.SETTLE_H[1]) {
            kind = "pour merged";
          }
          events.push({ i: k, kind, dy, dcs });
          skipUntil = k + 6;
          if (kind === "shift") {
            steadyFrom = k;
            offset += dy;
            csOffset += dcs ?? 0;
            for (let j = k; j < i + 1; j++) {
              if (hours[j].y !== null) ys[j] = (hours[j].y as number) - offset;
              if (hours[j].cs !== null) cs[j] = (hours[j].cs as number) - csOffset;
            }
          } else if (kind === "pour merged") {
            (lastW as Watering).settleFrom = k;
            (lastW as Watering).stepRaw += dy;
            if (rawKind === "unconfirmed rise") (lastW as Watering).confirmed = false;
          } else {
            bookWatering(k, dy, kind === "watering");
          }
        }
      }
    }

    // settle bookkeeping and teaching
    if (seg !== null) {
      for (const w of seg.waterings) {
        if (i === anchorOf(w) + B.STEP_AT[1] && w.nextI === null && pending === null) {
          const least = Math.min(7, B.STEP_AT[1] - B.STEP_AT[0]);
          w.settled = med(soilWindow(anchorOf(w) + B.STEP_AT[0], i + 1), least);
          w.settledCs = med(pySlice(cs, anchorOf(w) + B.STEP_AT[0], i + 1), least);
        }
      }
      const ws = seg.waterings.slice(-B.TEACH);
      if (seg.taught === null && ws.length === B.TEACH && ws.every((w) => w.confirmed) &&
        ws.every((w) => w.settled !== null && w.pre !== null && w.settled > w.pre)) {
        const steps = ws.map((w) => (w.settled as number) - (w.pre as number));
        const step = mean(steps);
        const T: Taught = {
          at: i,
          line: mean(ws.map((w) => w.pre as number)),
          sref: mean(ws.map((w) => w.settled as number)),
          step,
          intervalH: (ws[ws.length - 1].i - ws[0].i) / (B.TEACH - 1),
        };
        if (ws.every((w) => w.preCs !== null && w.settledCs !== null)) {
          const csSteps = ws.map((w) => (w.settledCs as number) - (w.preCs as number));
          T.csLine = mean(ws.map((w) => w.preCs as number));
          T.csStep = mean(csSteps);
          T.ySpread = (Math.max(...steps) - Math.min(...steps)) / step;
          T.csSpread = (Math.max(...csSteps) - Math.min(...csSteps)) / T.csStep;
        }
        seg.taught = T;
      }
    }

    // the verdict
    const lv = c === "soil" ? med(soilWindow(i - 2, i + 1)) : null;
    if (c !== "soil" || pending) {
      state[i] = `paused (${c !== "soil" ? c : "return"})`;
      continue;
    }
    if (seg === null || seg.taught === null) {
      state[i] = "-";
      continue;
    }
    const T = seg.taught;
    const cur = seg.waterings[seg.waterings.length - 1];
    const since = i - cur.i;
    if (i - anchorOf(cur) < B.SETTLE_H[0]) {
      state[i] = "settling";
      continue;
    }
    const e3 = cur.settled !== null && cur.pre !== null
      ? 1 - since / (T.intervalH * Math.max(0.2, (cur.settled - cur.pre) / T.step))
      : 1 - since / T.intervalH;
    const pair = [lv !== null ? (lv - T.line) / (T.sref - T.line) : null, e3].filter((v): v is number => v !== null);
    const fused2 = mean(pair);
    const provisional = cur.settledCs === null ? med(pySlice(cs, cur.i + B.PROVISIONAL_FROM_H, i + 1), 1) : null;
    balance[i] = balanceEstimate(T, cur, since, fused2, provisional);
    state[i] = verdictOf(balance[i] as number);
  }
  return { first, ctx, state, balance, segments, events, hours, cs, ys };
}

// What the displays get for one MSV4 sensor at the latest hour of its record.
export function balanceStatus(rows: BalanceRow[], storedCdAir: number | null, nowHour: number): BalanceStatus {
  const none = (reason: string, extra: Partial<BalanceStatus> = {}): BalanceStatus => ({
    ready: false, reason, learning: false, uncertain: false, fraction: null, verdict: null, percent: null,
    step: null, usualIntervalHours: null, lastWateredHour: null, hoursSinceWatering: null, soonerThanUsual: false,
    cdAir: null, cdAirSource: "none", waterings: [], ...extra,
  });
  if (!rows.length) return none("no hours");
  const auto = storedCdAir === null ? autoAirCd(rows) : null;
  const cdAir = storedCdAir ?? auto;
  const cdAirSource = storedCdAir !== null ? "stored" : auto !== null ? "auto" : "none";
  const run = runBalance(rows, cdAir);
  const base = { cdAir, cdAirSource } as const;
  const waterings = run.segments.flatMap((s) => s.waterings.map((w) => ({
    hour: run.first + w.i,
    kind: "watering",
    dy: w.stepRaw,
    dcs: null as number | null,
    confirmed: w.confirmed,
  })));
  const seg = run.segments[run.segments.length - 1];
  if (!seg) return none("never in soil", { ...base, learning: true });
  const lastIdx = run.ctx.length - 1;
  // Hot hours and missing readings cannot resolve a return or confirm a settled refill.
  let latest = lastIdx;
  while (latest > 0 && (run.ctx[latest] === "gap" || run.ctx[latest] === "hot")) latest--;
  const outOfSoil = run.ctx[latest] === "air";
  const learnedBefore = run.segments.slice(0, -1).some((s) => s.taught !== null);
  if (seg.taught === null) {
    return none(learnedBefore ? "new soil: learning again" : "learning", {
      ...base, learning: true, uncertain: learnedBefore || outOfSoil, waterings,
      lastWateredHour: seg.waterings.length ? run.first + seg.waterings[seg.waterings.length - 1].i : null,
    });
  }
  const T = seg.taught;
  const cur = seg.waterings[seg.waterings.length - 1];
  const lastWateredHour = run.first + cur.i;
  const since = nowHour - lastWateredHour;
  const timing = { lastWateredHour, hoursSinceWatering: since, usualIntervalHours: T.intervalH };
  const state = run.state[latest];
  if (outOfSoil || state === "paused (return)" || state === "settling") {
    return none(outOfSoil ? "out of the soil" : state, { ...base, ...timing, waterings, uncertain: true });
  }
  // The balance needs only the time since the watering and that watering's refill, so it runs on
  // through hot or missing hours, where the hour-by-hour verdict above pauses. Its own value is
  // used when the last hour of the record has one and is the current hour.
  const lastHour = run.first + lastIdx;
  let fraction: number | null = lastHour >= nowHour ? run.balance[lastIdx] : null;
  if (fraction === null) {
    const lv = med(run.hours.slice(Math.max(0, latest - 2), latest + 1).map((h) => h.y));
    const e3 = cur.settled !== null && cur.pre !== null
      ? 1 - since / (T.intervalH * Math.max(0.2, (cur.settled - cur.pre) / T.step))
      : 1 - since / T.intervalH;
    const pair = [lv !== null ? (lv - T.line) / (T.sref - T.line) : null, e3].filter((v): v is number => v !== null);
    const provisional = cur.settledCs === null ? med(pySlice(run.cs, cur.i + BALANCE.PROVISIONAL_FROM_H, lastIdx + 1), 1) : null;
    fraction = balanceEstimate(T, cur, since, mean(pair), provisional);
  }
  const verdict = verdictOf(fraction);
  const percent = ((fraction - BALANCE.F_OPEN) / (1 - BALANCE.F_OPEN)) * 100;
  return {
    ready: true,
    reason: "ok",
    learning: false,
    uncertain: false,
    fraction,
    verdict,
    percent,
    step: T.step,
    ...timing,
    soonerThanUsual: verdict !== "ok" && since < BALANCE.SOONER_THAN_USUAL * T.intervalH,
    ...base,
    waterings,
  };
}

// The receiver and the dashboard compute percent = (reading - dryBound) / (wetBound - dryBound)
// from their own latest reading, with WATER NOW below 0 % and danger at -21 %. Bounds placed
// around the latest reading make that percent the balance's, with no firmware change; between
// pulls it moves with the live reading at the taught scale.
export function balanceBounds(status: BalanceStatus, latestReading: number | null): { dry: number; wet: number } | null {
  if (!status.ready || status.percent === null || status.step === null || latestReading === null) return null;
  // Clients round to whole percentages. Keep WATER NOW in the displayed -20..-1 band:
  // a small negative fraction would round to 0, and -20.9 would flash as overdue.
  const percent = status.verdict === "water now" ? Math.max(-20, Math.min(-1, status.percent)) : status.percent;
  const span = Math.max(1, Math.round((1 - BALANCE.F_OPEN) * status.step));
  let dry = Math.round(latestReading - (percent / 100) * span);
  if (dry < 0) dry = 0;
  let wet = dry + span;
  if (wet > 65535) {
    wet = 65535;
    dry = Math.max(0, wet - span);
  }
  if (wet <= dry) return null;
  const encoded = (latestReading - dry) * 100 / (wet - dry);
  // The two clients round negative half-integers differently. With clipped bounds, only
  // publish a range if both can display the verdict at the reading it was built for.
  const displaysVerdict = (pct: number) =>
    (pct <= -21 ? "overdue" : pct < 0 ? "water now" : "ok") === status.verdict;
  return displaysVerdict(Math.round(encoded)) && displaysVerdict(-Math.round(-encoded)) ? { dry, wet } : null;
}

// One sensor as msv2_read_sensor_hourly_moisture serves it (migration 046).
export type BalanceRawSensor = {
  sensorId: number;
  scale?: number | null;
  latestMoisture?: number | null;
  // The latest reading as the display showed it (history.display_moisture, migration 047). Both
  // clients decode the bounds with their DISPLAYED reading, so the bounds go around this one.
  latestDisplayMoisture?: number | null;
  latestAtMs?: number | null;
  airCdPf?: number | null;
  // [hour, readings, open share, stored number, Cd pF, Cm pF, Rsoil ohm, tip C]
  balanceRows?: (number | null)[][] | null;
  // The same columns for the air hours at the start of the probe's record, served (migration 047)
  // only when a calibration reset cuts balanceRows after them.
  airRows?: (number | null)[][] | null;
};

// The reading to place display bounds around: what the display showed (2026-12-08 review: placing
// them around the raw reading made an OK at 0 % decode to WATER NOW on the same observation), or the
// stored reading for a row from before migration 047.
export function latestShownMoisture(raw: BalanceRawSensor): number | null {
  const shown = raw.latestDisplayMoisture;
  if (shown !== null && shown !== undefined && Number.isFinite(Number(shown))) return Number(shown);
  return raw.latestMoisture === null || raw.latestMoisture === undefined ? null : Number(raw.latestMoisture);
}

export function balanceRowsFrom(raw: BalanceRawSensor): BalanceRow[] {
  return (raw.balanceRows ?? []).map((r) => ({
    hour: Number(r[0]),
    n: Number(r[1] ?? 0),
    open: r[2] === null || r[2] === undefined ? null : Number(r[2]),
    y: r[3] === null || r[3] === undefined ? null : Number(r[3]),
    cd: r[4] === null || r[4] === undefined ? null : Number(r[4]),
    cm: r[5] === null || r[5] === undefined ? null : Number(r[5]),
    rsoil: r[6] === null || r[6] === undefined ? null : Number(r[6]),
    tip: r[7] === null || r[7] === undefined ? null : Number(r[7]),
  }));
}

// The row the receiver and the dashboard read: the same names region.ts rows use, so every
// receiver build already shows it (ready + bounds; LEARNING / UNCERTAIN when not ready).
export function balanceAutoCalRow(raw: BalanceRawSensor, nowMs: number, verbose = false) {
  const rows = balanceRowsFrom(raw);
  const nowHour = Math.floor(nowMs / 3600000);
  const status = balanceStatus(rows, raw.airCdPf === null || raw.airCdPf === undefined ? null : Number(raw.airCdPf), nowHour);
  const latest = latestShownMoisture(raw);
  const bounds = balanceBounds(status, latest);
  const ready = status.ready && bounds !== null;
  const lastWateredAtMs = status.lastWateredHour === null ? null : status.lastWateredHour * 3600000;
  const row = {
    sensorId: raw.sensorId,
    ready,
    dryBound: ready ? (bounds as { dry: number }).dry : 0,
    wetBound: ready ? (bounds as { wet: number }).wet : 0,
    daysSinceLastWatering: lastWateredAtMs === null ? null : Math.max(0, (nowMs - lastWateredAtMs) / 86400000),
    lastWateredAtMs,
    region: ready,
    uncertain: status.uncertain || (status.ready && !bounds),
    soonerThanUsual: ready && status.soonerThanUsual,
    usualIntervalDays: status.usualIntervalHours === null ? null : status.usualIntervalHours / 24,
  };
  if (!verbose) return row;
  return {
    ...row,
    model: "water-balance",
    balanceReason: status.ready && !bounds ? "no usable display range" : status.reason,
    balanceFraction: status.fraction,
    balanceVerdict: ready ? status.verdict : null,
    balancePercent: status.percent,
    balanceStep: status.step,
    balanceCdAir: status.cdAir,
    balanceCdAirSource: status.cdAirSource,
    balanceLatestMoisture: latest,
    waterings: status.waterings,
  };
}
