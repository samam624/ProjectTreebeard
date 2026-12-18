// The slope water-now rule for MSV4 probes (moisture scale 4), chosen by the maintainer for the
// DisplayCenter on 2026-12-08. Port of MSV4/scripts/msv4_slope_rule.py (the reference); slope.test.ts
// replays its exported fixtures hour by hour against this file.
//
// It uses only the SHAPE of the drydown, never its size: no absolute level, no step size, no learned
// habit. The watering model's run (water-balance.ts runBalance: air / hot / gap context, watering
// detection, splices, spliced soil capacitance) supplies the record; on it, per cycle:
//  - a cycle starts at every rise the model takes as a watering (confirmed or not), and at every new
//    segment (hours in air, or a long absence), which reads LEARNING until a watering there, or until
//    the same rule and backstop, run from the insertion, say WATER NOW;
//  - rate = (median soil C of the 24 h ending 48 h ago - median of the last 24 h) / 2, per day, from
//    in-soil hours only; the reference is the first positive rate from 84 h after the watering;
//  - WATER NOW once rate / reference <= 0.2 has held 12 h, or 14 days after the watering (backstop);
//    OVERDUE 48 h after that;
//  - the display percent maps the last 24 h's median ratio from 1 (100 %) to 0.2 (0 %), never rising
//    within a cycle, and is 100 % until the reference exists.
// Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Slope rule replay" and "Slope rule live".
//
// 2026-12-15 (maintainer approved; MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md): the C rate stays the
// trigger and a slower signal checks it:
//  - LEVEL is per plant: the card's moisture.waterLine percent (default 20), served by the receiver config;
//  - water left, from temperature-corrected ln(Rsoil / soil C) against the segment's wet floor, with sudden
//    steps classified by R*C (wetter kept; depth or disturbed contact spliced out);
//  - WATER NOW also needs water left <= HOLD_LEFT (no water left: the slope rule alone); the backstop is
//    unchanged; the card percent while "ok" is water left, clamped to 1..100.
// 2026-12-15 (maintainer approved, outside review): a rise taken as a watering within one hour of a wetward DEPTH
// step (R*C steady: the blade pushed deeper) does not restart the clock; soil C from there on is divided by the
// step's gain and anchored at the value before it (keepClockThroughDepth).

import {
  autoAirCd, balanceRowsFrom, latestShownMoisture, med, runBalance,
  type BalanceRawSensor, type BalanceRow, type BalanceRun,
} from "./water-balance.ts";

export const SLOPE = {
  LEVEL: 0.2,              // maintainer 2026-12-08: "15-20 %"; 0.15 fired once in seven weighed cycles
  REF_AT_H: 12 + 72,
  HOLD_H: 12,
  BACKSTOP_H: 14 * 24,     // maintainer 2026-12-08: a slow pot is never silent forever
  OVERDUE_AFTER_H: 48,     // maintainer 2026-12-08: OVERDUE 2 days after WATER NOW
  DISPLAY_MEDIAN_H: 24,
  MIN_PER_WINDOW: 8,
  HOLD_LEFT: 25.0,
};

// Water left from R/C. The reference's WATER_LEFT, constant for constant.
export const WATER_LEFT = {
  // 2026-12-16: 3.3 %/C, fitted against the Alocasia's weighings (32 intervals; the Begonia's 8 give
  // 5.4 +/- 2.1). The old 0.012 came from a within-day fit, which sun-timed drying pulls low.
  TEMP_K: 0.033,
  SPAN: 4.25,
  ONSET: 0.10,
  STEP: 0.30,
  RC_STEADY: 0.04,
  RC_GAP: 0.06,
  GAP_DY: 0.05,
  REFRACTORY_H: 6,
  FLOOR_N: 24,
  FLOOR_MIN: 12,
  SHOW_H: 6,
  SETTLE_H: 6,             // the floor ignores the first 6 h after a watering (free water draining; 2026-12-15)
};

export const DEFAULT_WATER_LINE_PERCENT = 20;

// The card's moisture.waterLine (percent) as the rule's LEVEL: default 20, clamped to 5..60.
export function levelOf(waterLinePercent: unknown): number {
  let v = typeof waterLinePercent === "number" ? waterLinePercent
    : typeof waterLinePercent === "string" && waterLinePercent.trim() !== "" ? Number(waterLinePercent)
    : NaN;
  if (!Number.isFinite(v)) v = DEFAULT_WATER_LINE_PERCENT;
  return Math.max(5, Math.min(60, v)) / 100;
}

// 2026-12-17 (maintainer): WATERING-TIMER mode. "the sensor can detect waterings with 100% certainty from
// the data ive seen so far. The issue comes in telling when the soil is 'dry' for that pot at that time
// under random conditions." A card with moisture.waterDays set keeps the rule's watering detection (the
// cycle start below: depth steps, pot moves and air hours handled exactly as for the slope rule) and drops
// its dryness verdict: WATER NOW once waterDays days have passed since the last detected watering, OVERDUE
// OVERDUE_AFTER_H after that. Set once per pot; nothing to log per watering.
export const WATER_DAYS = { MIN: 1, MAX: 60 };

// The card's moisture.waterDays as whole days (1..60), or null: the timer is off and the slope rule runs.
export function waterDaysOf(value: unknown): number | null {
  const v = typeof value === "number" ? value
    : typeof value === "string" && value.trim() !== "" ? Number(value)
    : NaN;
  if (!Number.isFinite(v) || v <= 0) return null;
  return Math.max(WATER_DAYS.MIN, Math.min(WATER_DAYS.MAX, Math.round(v)));
}

// The slope rule's status turned into the timer's. Out of soil stays NOT IN SOIL (the probe cannot see
// a watering there); no watering seen since the probe went into this pot reads LEARNING until one.
export function applyWaterDays(st: SlopeStatus, waterDays: number | null, nowHour: number, S = SLOPE): SlopeStatus {
  if (waterDays === null) return st;
  const timer = { ...st, waterDays };
  if (st.outOfSoil || st.reason === "no hours") return timer;
  if (st.lastWateredHour === null) {
    return { ...timer, ready: false, reason: "waiting for a watering", learning: true, uncertain: false,
             verdict: null, percent: null, ratio: null };
  }
  const since = nowHour - st.lastWateredHour;
  const dueH = waterDays * 24;
  const verdict = since >= dueH + S.OVERDUE_AFTER_H ? "overdue" : since >= dueH ? "water now" : "ok";
  // While "ok" the bar is the time left: 100 % just after the watering, 1 % in the hour before it is due.
  const percent = verdict === "ok" ? Math.max(1, Math.min(100, 100 * (1 - since / dueH)))
    : verdict === "water now" ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  return { ...timer, ready: true, reason: "ok", learning: false, uncertain: false, verdict, percent,
           hoursSinceWatering: since };
}

// "sensor:value" pairs separated by commas, as a map. Malformed pairs are skipped.
function parseSensorPairs(value: string | null): Map<number, number> {
  const out = new Map<number, number>();
  if (!value) return out;
  for (const pair of value.split(",").slice(0, 32)) {
    const m = /^\s*(\d{1,3})\s*:\s*(\d{1,3}(?:\.\d+)?)\s*$/.exec(pair);
    if (!m) continue;
    const sensor = Number(m[1]);
    const percent = Number(m[2]);
    if (sensor >= 1 && sensor <= 255 && percent > 0 && !out.has(sensor)) out.set(sensor, percent);
  }
  return out;
}

// The receiver's "lines" query value ("sensor:percent"); a plant left out keeps the default.
export function parseWaterLines(value: string | null): Map<number, number> {
  return parseSensorPairs(value);
}

// The receiver's "days" query value ("sensor:days", 2026-12-17); a plant left out runs the slope rule.
export function parseWaterDays(value: string | null): Map<number, number> {
  return parseSensorPairs(value);
}

export type WaterLeftHourly = {
  left: (number | null)[];          // null on hours left out of the curve
  shown: (number | null)[];         // the latest value in the segment
  events: [number, string, number][];
  floors: (number | null)[];        // the floor each left was measured against (History draws one scale per segment)
};

export function waterLeftHourly(run: BalanceRun, W = WATER_LEFT): WaterLeftHourly {
  const { hours, ctx } = run;
  const n = hours.length;
  const y: (number | null)[] = new Array(n).fill(null);
  const lrc: (number | null)[] = new Array(n).fill(null);
  let inSoil = false;
  for (let i = 0; i < n; i++) {
    const h = hours[i];
    if (ctx[i] !== "hot") inSoil = ctx[i] === "soil";
    if (inSoil && h.rsoil !== null && h.rsoil > 0 && h.cs !== null && h.cs > 0 && h.tip !== null) {
      y[i] = Math.log(h.rsoil / h.cs) + W.TEMP_K * (h.tip - 20);
      // A hot hour still has a corrected water-left value. Only ordinary soil hours supply step evidence.
      if (ctx[i] === "soil") lrc[i] = Math.log(h.rsoil * h.cs);
    }
  }
  // Reject a step if temperature correction alone creates or reverses its direction.
  const supportsStep = (a: number, b: number, dy: number) =>
    dy * ((hours[b].rsoil as number) / (hours[b].cs as number) -
          (hours[a].rsoil as number) / (hours[a].cs as number)) > 0;
  const starts = new Set(run.segments.map((s) => s.start));
  const left: (number | null)[] = new Array(n).fill(null);
  const shown: (number | null)[] = new Array(n).fill(null);
  const zs: (number | null)[] = new Array(n).fill(null);
  const floors: (number | null)[] = new Array(n).fill(null);
  const events: [number, string, number][] = [];
  let seg0: number | null = null;
  let shift = 0;
  let floor: number | null = null;
  let last = -99;
  let pending: number | null = null;
  let vals: number[] = [];
  let latest: number | null = null;
  let wet = -99;  // the last wetter step (a watering): the floor skips the draining hours after it
  for (let i = 0; i < n; i++) {
    if (starts.has(i)) {
      seg0 = i; shift = 0; floor = null; last = -99; pending = null; vals = []; latest = null; wet = -99;
    }
    if (seg0 === null) continue;
    let skip = false;
    if (pending !== null && pending === i - 1) {
      const k = pending;
      const a = y[k - 1], b = y[i], ra = lrc[k - 1], rb = lrc[i];
      if (a !== null && b !== null && ra !== null && rb !== null && supportsStep(k - 1, i, b - a)) {
        const dy = b - a;
        const drc = rb - ra;
        let kind: string | null = null;
        if (dy <= -W.STEP && drc <= -W.RC_STEADY) kind = "wetter";
        else if (Math.abs(dy) >= W.STEP && Math.abs(drc) < W.RC_STEADY) kind = "depth";
        else if (drc >= W.RC_GAP && dy >= W.GAP_DY) kind = "contact";
        if (kind !== null) {
          events.push([k, kind, dy]);
          last = k;
          skip = true;
          if (kind !== "wetter") shift += dy;
          else wet = k;
        }
      }
    }
    pending = null;
    const yi = y[i], yp = i > 0 ? y[i - 1] : null;
    if (!skip && i - 1 >= seg0 && i - last >= W.REFRACTORY_H && yi !== null && yp !== null &&
        lrc[i - 1] !== null && lrc[i] !== null && Math.abs(yi - yp) >= W.ONSET && supportsStep(i - 1, i, yi - yp)) {
      pending = i;
      skip = true;
    }
    if (yi !== null && !skip) {
      const z = yi - shift;
      zs[i] = z;
      // 2026-12-15 (maintainer: "be careful with the inital transient"): the first SETTLE_H hours after a watering
      // read up to 16 points wetter than 12 h later, decaying like drainage; they are drawn but do not move the floor.
      const settled = i - wet >= W.SETTLE_H;
      if (settled) {
        vals.push(z);
        if (vals.length > W.FLOOR_N) vals = vals.slice(-W.FLOOR_N);
      }
      if (settled && vals.length >= W.FLOOR_MIN) {
        const md = med(vals) as number;
        floor = floor === null ? md : Math.min(floor, md);
      }
      const w = med(zs.slice(Math.max(seg0, i - W.SHOW_H + 1), i + 1));
      // 2026-12-15 (maintainer chose it): the floor also follows the shown 6 h median (of settled hours only), so
      // the curve reads about 100 % after a watering instead of over 100 % while the 24-value median catches up.
      const lo = Math.max(seg0, i - W.SHOW_H + 1, W.SETTLE_H ? wet + W.SETTLE_H : seg0);
      const ws = med(zs.slice(lo, i + 1));
      if (floor !== null && ws !== null && settled) floor = Math.min(floor, ws);
      if (floor !== null && w !== null) {
        left[i] = 100 * (1 - (w - floor) / W.SPAN);
        floors[i] = floor;
        latest = left[i];
      }
    }
    shown[i] = latest;
  }
  return { left, shown, events, floors };
}

// (soil C for the rate, the waterings that restart the clock). The reference's keep_clock_through_depth: a
// watering within one hour of a wetward depth step is dropped; from that hour on soil C is divided by the step's
// gain (raw hourly soil C one hour after / one hour before) and anchored at the last value before it. With no
// such step both come back unchanged (x / 1 + 0 is x).
export function keepClockThroughDepth(run: BalanceRun, events: [number, string, number][]):
    { cs: (number | null)[]; waterings: Set<number> } {
  const { cs, hours, segments } = run;
  const n = cs.length;
  const depths = new Set<number>();
  for (const [k, kind, dy] of events) if (kind === "depth" && dy < 0) depths.add(k);
  const out = cs.slice();
  const kept = new Set<number>();
  for (let idx = 0; idx < segments.length; idx++) {
    const seg = segments[idx];
    const end = idx + 1 < segments.length ? segments[idx + 1].start : n;
    const fixes = new Set<number>();
    for (const w of seg.waterings) {
      let match: number | null = null;
      for (const k of [w.i, w.i - 1, w.i + 1]) {
        if (depths.has(k) && k > seg.start && k + 1 < n && cs[k - 1] !== null && cs[k] !== null && cs[k + 1] !== null) {
          match = k;
          break;
        }
      }
      if (match === null) kept.add(w.i);
      else fixes.add(match);
    }
    if (!fixes.size) continue;
    let gain = 1.0;
    let offset = 0.0;
    for (let i = seg.start; i < end; i++) {
      const c = cs[i];
      if (fixes.has(i)) {
        gain *= (hours[i + 1].cs as number) / (hours[i - 1].cs as number);
        offset = (out[i - 1] as number) - (cs[i + 1] as number) / gain;
        out[i] = out[i - 1];
      } else if (c !== null) {
        out[i] = c / gain + offset;
      }
    }
  }
  return { cs: out, waterings: kept };
}

// Encoded display percents for the two alert states. Clients round to whole percent: WATER NOW is
// -20..-1, OVERDUE is -21 and below.
const WATER_NOW_PERCENT = -10;
const OVERDUE_PERCENT = -30;

export type SlopeHourly = {
  state: string[];                 // "learning" | "ok" | "water now" | "overdue"
  percent: (number | null)[];      // display percent while "ok"
  ratio: (number | null)[];
  cycle: (number | null)[];        // index of the cycle's watering
  left: (number | null)[];         // water left (latest in the segment), null without R, C and tip
};

// level: the plant's LEVEL (levelOf(waterLine)); null = S.LEVEL. useLeft false: the rule before 2026-12-15.
// depthClock false: water-left-v1 (a depth step restarts the clock).
export function slopeHourly(run: BalanceRun, S = SLOPE, trackAfterAlert = false, level: number | null = null,
                            useLeft = true, depthClock = true): SlopeHourly {
  const L = level ?? S.LEVEL;
  const wlh = useLeft ? waterLeftHourly(run) : null;
  const wl = wlh ? wlh.shown : new Array(run.cs.length).fill(null);
  const { ctx } = run;
  let cs = run.cs;
  const n = cs.length;
  let waterings = new Set<number>();
  for (const seg of run.segments) for (const w of seg.waterings) waterings.add(w.i);
  if (wlh && depthClock) ({ cs, waterings } = keepClockThroughDepth(run, wlh.events));
  const bounds = [...new Set<number>([...waterings, ...run.segments.map((s) => s.start)])].sort((a, b) => a - b);

  const win = (end: number): number | null => {
    const v: number[] = [];
    for (let j = Math.max(0, end - 24); j < end; j++) {
      const c = cs[j];
      if (ctx[j] === "soil" && c !== null) v.push(c);
    }
    return med(v, S.MIN_PER_WINDOW);
  };
  const rate = (i: number): number | null => {
    const a = win(i);
    const b = win(i - 48);
    return a === null || b === null ? null : (b - a) / 2;
  };

  const state: string[] = new Array(n).fill("learning");
  const percent: (number | null)[] = new Array(n).fill(null);
  const ratio: (number | null)[] = new Array(n).fill(null);
  const cycle: (number | null)[] = new Array(n).fill(null);
  for (let k = 0; k < bounds.length; k++) {
    const i0 = bounds[k];
    const i1 = k + 1 < bounds.length ? bounds[k + 1] : n;
    // A new segment with no watering yet reads LEARNING, but it is never silent for good: the rule runs
    // from the insertion and may end in WATER NOW, at the latest after BACKSTOP_H (maintainer 2026-12-14).
    const unwatered = !waterings.has(i0);
    let r0: number | null = null;
    let held = 0;
    let fired: number | null = null;
    let shown = 100.0;
    for (let i = i0; i < i1; i++) {
      if (!unwatered) cycle[i] = i0;
      if ((fired === null || trackAfterAlert) && i - i0 >= S.REF_AT_H) {
        const r = rate(i);
        if (r0 === null && r !== null && r > 0) r0 = r;
        if (r0 !== null && r !== null) ratio[i] = r / r0;
        const q = ratio[i];
        held = q !== null && q <= L ? held + 1 : 0;
        const w = wl[i];
        if (fired === null && held >= S.HOLD_H && (w === null || w <= S.HOLD_LEFT)) fired = i;
      }
      if (fired === null && i - i0 >= S.BACKSTOP_H) fired = i;
      if (fired !== null) {
        state[i] = i - fired >= S.OVERDUE_AFTER_H ? "overdue" : "water now";
        continue;
      }
      if (unwatered) continue;
      state[i] = "ok";
      const recent: number[] = [];
      for (let j = Math.max(i0, i - S.DISPLAY_MEDIAN_H + 1); j <= i; j++) {
        const q = ratio[j];
        if (q !== null) recent.push(q);
      }
      if (recent.length) {
        const p = ((med(recent) as number) - L) / (1 - L) * 100;
        shown = Math.min(shown, Math.max(0.0, Math.min(100.0, p)));
      }
      const w = wl[i];
      percent[i] = w === null ? shown : Math.max(1.0, Math.min(100.0, w));
    }
  }
  return { state, percent, ratio, cycle, left: wl };
}

export type SlopeStatus = {
  ready: boolean;
  reason: string;
  learning: boolean;
  uncertain: boolean;
  outOfSoil: boolean;              // the latest usable hour reads as air: the card says NOT IN SOIL
  verdict: string | null;          // "ok" | "water now" | "overdue"
  percent: number | null;          // display percent (encoded for the alert states)
  ratio: number | null;
  waterLeft: number | null;        // water left (percent, unclamped) at the latest hour; null without R/C
  level: number;                   // the LEVEL the rule ran with
  lastWateredHour: number | null;
  hoursSinceWatering: number | null;
  cdAir: number | null;
  cdAirSource: "stored" | "auto" | "default" | "none";
  waterDays?: number | null;       // 2026-12-17: the watering timer's days when the card has one (applyWaterDays)
};

// 2026-12-09 (maintainer): the air Cd every MSV4 probe falls back to when it has none of its own (no
// stored value, no air hours in its record or before a reset). Sensor 14's (pothos), taken as global
// for now, to be refined. The receiver's copy is SlopeRule.h DEFAULT_AIR_CD_PF; keep them equal.
export const DEFAULT_AIR_CD_PF = 23.7825;

// earlierAirCd: the probe's air Cd from air hours older than the served record (a calibration reset
// cuts the record; the probe's air reference is the board's, not the pot's). Used only when neither a
// stored value nor air hours in the record give one.
// level: the plant's LEVEL, levelOf(card moisture.waterLine); null = SLOPE.LEVEL.
export function slopeStatus(rows: BalanceRow[], storedCdAir: number | null, nowHour: number,
                            earlierAirCd: number | null = null, level: number | null = null): SlopeStatus {
  const L = level ?? SLOPE.LEVEL;
  const none = (reason: string, extra: Partial<SlopeStatus> = {}): SlopeStatus => ({
    ready: false, reason, learning: false, uncertain: false, outOfSoil: false, verdict: null, percent: null, ratio: null,
    waterLeft: null, level: L, lastWateredHour: null, hoursSinceWatering: null, cdAir: null, cdAirSource: "none", ...extra,
  });
  if (!rows.length) return none("no hours");
  const auto = storedCdAir === null ? (autoAirCd(rows) ?? earlierAirCd) : null;
  const cdAir = storedCdAir ?? auto ?? DEFAULT_AIR_CD_PF;
  const cdAirSource = storedCdAir !== null ? "stored" : auto !== null ? "auto" : "default";
  const base = { cdAir, cdAirSource } as const;
  // The rule reads soil capacitance, which needs the board's Cd in air (stored, or taken from the air
  // hours before its first insertion, or the global default). Unreachable since the default; kept as
  // a guard.
  if (cdAir === null) return none("no air reference", { ...base, uncertain: true });
  const run = runBalance(rows, cdAir);
  const lastIdx = run.ctx.length - 1;
  let latest = lastIdx;
  while (latest > 0 && (run.ctx[latest] === "gap" || run.ctx[latest] === "hot")) latest--;
  const outOfSoil = run.ctx[latest] === "air";
  if (!run.segments.length) return none("never in soil", { ...base, learning: true, outOfSoil });
  const sl = slopeHourly(run, SLOPE, false, L);
  const c = sl.cycle[lastIdx];
  const lastWateredHour = c === null ? null : run.first + c;
  const timing = { lastWateredHour, hoursSinceWatering: lastWateredHour === null ? null : nowHour - lastWateredHour };
  // uncertain stays set beside outOfSoil: a receiver built before outOfSoil existed says UNCERTAIN.
  if (outOfSoil) return none("out of the soil", { ...base, ...timing, uncertain: true, outOfSoil });
  if (run.state[latest] === "paused (return)") {
    // Back in soil, the first hours not judged yet. After hours in air a new segment is certain, so the
    // card already says LEARNING; after hours nobody measured the old cycle may still be joined.
    let seenAir = false;
    for (let j = latest; j >= 0 && (run.ctx[j] !== "soil" || run.state[j] === "paused (return)"); j--) {
      if (run.ctx[j] === "air") seenAir = true;
    }
    return none("paused (return)", { ...base, ...timing, learning: seenAir, uncertain: !seenAir });
  }
  const verdict = sl.state[lastIdx];
  if (verdict === "learning") return none("waiting for a watering", { ...base, ...timing, learning: true });
  const percent = verdict === "ok" ? sl.percent[lastIdx] : verdict === "water now" ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  return {
    ready: true, reason: "ok", learning: false, uncertain: false, outOfSoil: false, verdict, percent,
    ratio: sl.ratio[lastIdx], waterLeft: sl.left[lastIdx], level: L, ...timing, ...base,
  };
}

// The receiver and the dashboard compute percent = (reading - dryBound) * 100 / (wetBound - dryBound)
// from their own latest reading. Bounds placed around the latest reading make that the slope rule's
// percent with no firmware change. The span is as wide as the 16-bit range allows, so a reading that
// moves between two pulls barely moves the bar: the rule ignores the signal's size.
export function slopeBounds(status: SlopeStatus, latestReading: number | null): { dry: number; wet: number } | null {
  if (!status.ready || status.percent === null || status.verdict === null || latestReading === null) return null;
  const R = latestReading;
  const p = status.percent / 100;
  // dry = R - p * span must stay >= 0 and wet = R + (1 - p) * span <= 65535 (no limit when p is 0 or 1)
  const span = Math.floor(Math.min(p > 0 ? R / p : Infinity, p < 1 ? (65535 - R) / (1 - p) : Infinity, 65535));
  if (!(span >= 50)) return null;
  const dry = Math.round(R - p * span);
  const wet = dry + span;
  if (dry < 0 || wet > 65535 || wet <= dry) return null;
  const encoded = (R - dry) * 100 / (wet - dry);
  // Both clients must show the verdict at the reading the range was built for (they round negative
  // half-integers differently).
  const displays = (pct: number) => (pct <= -21 ? "overdue" : pct < 0 ? "water now" : "ok") === status.verdict;
  return displays(Math.round(encoded)) && displays(-Math.round(-encoded)) ? { dry, wet } : null;
}

// The row the receivers and the dashboard read: the same names region.ts and water-balance.ts rows
// use, so every receiver build already shows it (ready + bounds; LEARNING / UNCERTAIN when not ready).
// waterLinePercent: the card's moisture.waterLine from the receiver's config (undefined: default 20 %).
// waterDays: the card's moisture.waterDays (undefined: no timer, the slope rule decides).
export function slopeAutoCalRow(raw: BalanceRawSensor, nowMs: number, verbose = false, waterLinePercent?: unknown,
                                waterDays?: unknown) {
  const rows = balanceRowsFrom(raw);
  const nowHour = Math.floor(nowMs / 3600000);
  // 2026-12-08 review: the air hours before the first insertion, served separately so a calibration
  // reset made in soil does not take the probe's air reference with it (migration 047).
  const earlierAirCd = Array.isArray(raw.airRows) && raw.airRows.length
    ? autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows }))
    : null;
  const slopeOnly = slopeStatus(rows, raw.airCdPf === null || raw.airCdPf === undefined ? null : Number(raw.airCdPf), nowHour,
                             earlierAirCd, levelOf(waterLinePercent));
  const status = applyWaterDays(slopeOnly, waterDaysOf(waterDays), nowHour);
  const latest = latestShownMoisture(raw);
  const bounds = slopeBounds(status, latest);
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
    outOfSoil: status.outOfSoil,
    soonerThanUsual: false,
    usualIntervalDays: null,
    // 2026-12-08: the probe's air Cd (pF) the rule used, stored or taken from its air hours. A
    // receiver keeps it for its own copy of this rule (DisplayCenter SlopeLocal.h), which runs when
    // the cloud does not answer and has not itself seen the probe's air hours.
    // The global default is not this probe's: never sent, so a receiver does not keep it as the
    // probe's own and can still learn the real one from air hours it sees.
    airCdPf: status.cdAirSource === "default" ? null : status.cdAir,
  };
  if (!verbose) return row;
  return {
    ...row,
    model: "slope",
    slopeReason: status.ready && !bounds ? "no usable display range" : status.reason,
    slopeVerdict: ready ? status.verdict : null,
    slopePercent: status.percent,
    slopeRatio: status.ratio,
    slopeWaterLeft: status.waterLeft,
    slopeLevel: status.level,
    slopeCdAir: status.cdAir,
    slopeCdAirSource: status.cdAirSource,
    slopeLatestMoisture: latest,
    slopeWaterDays: status.waterDays ?? null,
  };
}
