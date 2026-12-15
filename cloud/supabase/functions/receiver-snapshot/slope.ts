// The slope water-now rule for MSV4 probes (moisture scale 4), chosen by the maintainer for the
// DisplayCenter on 2026-12-08. Port of MSV4/scripts/msv4_slope_rule.py (the reference); slope.test.ts
// replays its exported fixtures hour by hour against this file.
//
// It uses only the SHAPE of the drydown, never its size: no absolute level, no step size, no learned
// habit. The watering model's run (water-balance.ts runBalance: air / hot / gap context, watering
// detection, splices, spliced soil capacitance) supplies the record; on it, per cycle:
//  - a cycle starts at every rise the model takes as a watering (confirmed or not), and at every new
//    segment (a long absence), which stays LEARNING until a watering there;
//  - rate = (median soil C of the 24 h ending 48 h ago - median of the last 24 h) / 2, per day, from
//    in-soil hours only; the reference is the first positive rate from 84 h after the watering;
//  - WATER NOW once rate / reference <= 0.2 has held 12 h, or 14 days after the watering (backstop);
//    OVERDUE 48 h after that;
//  - the display percent maps the last 24 h's median ratio from 1 (100 %) to 0.2 (0 %), never rising
//    within a cycle, and is 100 % until the reference exists.
// Record: MSV4/docs/MSV4_WATERING_MODEL_TEST_2026-12-07.md, "Slope rule replay" and "Slope rule live".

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
};

// Encoded display percents for the two alert states. Clients round to whole percent: WATER NOW is
// -20..-1, OVERDUE is -21 and below.
const WATER_NOW_PERCENT = -10;
const OVERDUE_PERCENT = -30;

export type SlopeHourly = {
  state: string[];                 // "learning" | "ok" | "water now" | "overdue"
  percent: (number | null)[];      // display percent while "ok"
  ratio: (number | null)[];
  cycle: (number | null)[];        // index of the cycle's watering
};

export function slopeHourly(run: BalanceRun, S = SLOPE, trackAfterAlert = false): SlopeHourly {
  const { cs, ctx } = run;
  const n = cs.length;
  const waterings = new Set<number>();
  for (const seg of run.segments) for (const w of seg.waterings) waterings.add(w.i);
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
    if (!waterings.has(i0)) continue; // a new segment with no watering yet: learning
    let r0: number | null = null;
    let held = 0;
    let fired: number | null = null;
    let shown = 100.0;
    for (let i = i0; i < i1; i++) {
      cycle[i] = i0;
      if ((fired === null || trackAfterAlert) && i - i0 >= S.REF_AT_H) {
        const r = rate(i);
        if (r0 === null && r !== null && r > 0) r0 = r;
        if (r0 !== null && r !== null) ratio[i] = r / r0;
        const q = ratio[i];
        held = q !== null && q <= S.LEVEL ? held + 1 : 0;
        if (fired === null && held >= S.HOLD_H) fired = i;
      }
      if (fired === null && i - i0 >= S.BACKSTOP_H) fired = i;
      if (fired !== null) {
        state[i] = i - fired >= S.OVERDUE_AFTER_H ? "overdue" : "water now";
        continue;
      }
      state[i] = "ok";
      const recent: number[] = [];
      for (let j = Math.max(i0, i - S.DISPLAY_MEDIAN_H + 1); j <= i; j++) {
        const q = ratio[j];
        if (q !== null) recent.push(q);
      }
      if (recent.length) {
        const p = ((med(recent) as number) - S.LEVEL) / (1 - S.LEVEL) * 100;
        shown = Math.min(shown, Math.max(0.0, Math.min(100.0, p)));
      }
      percent[i] = shown;
    }
  }
  return { state, percent, ratio, cycle };
}

export type SlopeStatus = {
  ready: boolean;
  reason: string;
  learning: boolean;
  uncertain: boolean;
  verdict: string | null;          // "ok" | "water now" | "overdue"
  percent: number | null;          // display percent (encoded for the alert states)
  ratio: number | null;
  lastWateredHour: number | null;
  hoursSinceWatering: number | null;
  cdAir: number | null;
  cdAirSource: "stored" | "auto" | "default" | "none";
};

// 2026-12-09 (maintainer): the air Cd every MSV4 probe falls back to when it has none of its own (no
// stored value, no air hours in its record or before a reset). Sensor 14's (pothos), taken as global
// for now, to be refined. The receiver's copy is SlopeRule.h DEFAULT_AIR_CD_PF; keep them equal.
export const DEFAULT_AIR_CD_PF = 23.7825;

// earlierAirCd: the probe's air Cd from air hours older than the served record (a calibration reset
// cuts the record; the probe's air reference is the board's, not the pot's). Used only when neither a
// stored value nor air hours in the record give one.
export function slopeStatus(rows: BalanceRow[], storedCdAir: number | null, nowHour: number,
                            earlierAirCd: number | null = null): SlopeStatus {
  const none = (reason: string, extra: Partial<SlopeStatus> = {}): SlopeStatus => ({
    ready: false, reason, learning: false, uncertain: false, verdict: null, percent: null, ratio: null,
    lastWateredHour: null, hoursSinceWatering: null, cdAir: null, cdAirSource: "none", ...extra,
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
  if (!run.segments.length) return none("never in soil", { ...base, learning: true });
  const sl = slopeHourly(run);
  const lastIdx = run.ctx.length - 1;
  let latest = lastIdx;
  while (latest > 0 && (run.ctx[latest] === "gap" || run.ctx[latest] === "hot")) latest--;
  const c = sl.cycle[lastIdx];
  const lastWateredHour = c === null ? null : run.first + c;
  const timing = { lastWateredHour, hoursSinceWatering: lastWateredHour === null ? null : nowHour - lastWateredHour };
  if (run.ctx[latest] === "air") return none("out of the soil", { ...base, ...timing, uncertain: true });
  if (run.state[latest] === "paused (return)") return none("paused (return)", { ...base, ...timing, uncertain: true });
  const verdict = sl.state[lastIdx];
  if (verdict === "learning") return none("waiting for a watering", { ...base, ...timing, learning: true });
  const percent = verdict === "ok" ? sl.percent[lastIdx] : verdict === "water now" ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  return {
    ready: true, reason: "ok", learning: false, uncertain: false, verdict, percent,
    ratio: sl.ratio[lastIdx], ...timing, ...base,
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
export function slopeAutoCalRow(raw: BalanceRawSensor, nowMs: number, verbose = false) {
  const rows = balanceRowsFrom(raw);
  const nowHour = Math.floor(nowMs / 3600000);
  // 2026-12-08 review: the air hours before the first insertion, served separately so a calibration
  // reset made in soil does not take the probe's air reference with it (migration 047).
  const earlierAirCd = Array.isArray(raw.airRows) && raw.airRows.length
    ? autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows }))
    : null;
  const status = slopeStatus(rows, raw.airCdPf === null || raw.airCdPf === undefined ? null : Number(raw.airCdPf), nowHour,
                             earlierAirCd);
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
    slopeCdAir: status.cdAir,
    slopeCdAirSource: status.cdAirSource,
    slopeLatestMoisture: latest,
  };
}
