import { autoAirCd, balanceRowsFrom, BALANCE, med, runBalance, type BalanceRawSensor, type BalanceRun } from "../receiver-snapshot/water-balance.ts";
import { DEFAULT_AIR_CD_PF } from "../receiver-snapshot/slope.ts";

// Water left and the watering lines on the History charts: the receiver's own rule (WaterLeft.h, which decides
// the card), run on the cloud's hourly rows. DisplayCenter/scripts/verify_water_left.mjs runs both on the same pots and
// fails if they differ: change the two together.
//
// 2026-12-24 (maintainer: "i just want this to work with simple logic for a majority of real watering conditions"):
//   - The level is ln(Rsoil / soil C), temperature corrected: the median of the last six hours, from the watering on.
//   - A watering or rain: resistance under 60 % of its highest in the last day, both as measured and corrected to 25 C.
//     A day, because slow rain takes hours to reach the blade; both, because a warm noon lowers only the measured one
//     and a cold night in dry soil only the corrected one. At most one a day, and none in a probe's first day in soil.
//   - 100 % is the wettest settled level in the day after one; the median of the last three. Rain that leaves less than
//     70 % is too light to set it.
//   - Knocks and pushes are not told apart from water. Doing that lost a real watering (sensor 14, 12-11) and took real
//     rain out of the reminder. Tests and numbers: cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md.
const hourMs = 3600000;
const DAY = 24;
const WATERED_BELOW = 0.6;
const SOAKED = 70;
const R_TEMP_K = 0.02;                         // per C, as MSV4_EC_TEMPCO_PER_C on the page
const TEMP_K = 0.033;
const SPAN = 4.25;

type Mark = { t: number; kind: "watering" | "in soil" };
export type WaterLeftRun = {
  left: (number | null)[];                     // the card's number that hour, unclamped; null while it has none
  level: (number | null)[];
  floor: (number | null)[];                    // the level that counted as 100 % that hour
  stretch: number[];                           // the hour index the probe went into this soil; -1 none
  marks: Mark[];                               // t = start of the hour
};

export function waterLeftOfRun({ first, hours, ctx }: Pick<BalanceRun, "first" | "hours" | "ctx">): WaterLeftRun {
  const n = hours.length;
  const out: WaterLeftRun = {
    left: Array(n).fill(null), level: Array(n).fill(null), floor: Array(n).fill(null), stretch: Array(n).fill(-1), marks: [],
  };
  const fresh = (needsWatering: boolean) => ({
    start: -1, wet: -1, lastGood: -1, needsWatering, floor: null as number | null, refs: [] as number[], vote: null as number | null,
    last: null as { r: number; r25: number } | null,
    y: new Map<number, number>(), r: new Map<number, { r: number; r25: number }>(), tips: new Map<number, number>(),
  });
  let m = fresh(false);
  for (let i = 0; i < n; i++) {
    const { n: count, rsoil: r, cs, tip } = hours[i];
    if (!count) continue;
    const air = ctx[i] === "air";
    if (air && m.start >= 0 && m.wet < 0 && i - m.start < 11) out.marks.pop();   // handled, not planted: it never settled
    // A long silence may mean another pot: wait for a watering rather than call dry soil 100 %.
    if (air || (m.lastGood >= 0 && i - m.lastGood > BALANCE.SPLICE_MAX_GAP_H + 1)) m = fresh(!air);
    if (air || tip === null || r === null || !(r > 0) || cs === null || !(cs > 0)) continue;
    const tips = [...m.tips].filter(([k]) => i - k < BALANCE.CONTEXT_HOURS).map(([, v]) => v);
    // Sun on the pot: the level stays on the curve but starts no pot and teaches nothing.
    const hot = tip > BALANCE.HOT_ABS_C || (tips.length >= 12 && tip - (med(tips) as number) > BALANCE.HOT_ABOVE_C);
    if (hot && m.start < 0) continue;
    if (!hot) m.tips.set(i, tip);
    m.lastGood = i;
    if (m.start < 0) {
      m.start = i;
      out.marks.push({ t: (first + i) * hourMs, kind: "in soil" });
    }
    out.stretch[i] = m.start;

    const now = { r, r25: r * Math.max(0.25, 1 + R_TEMP_K * (tip - 25)) };
    const from = m.wet >= 0 ? m.wet + DAY : m.needsWatering ? m.start : m.start + DAY;
    // The latest reading stays in, however old: the receiver may have been off through the watering.
    const before = m.last ? [m.last] : [];
    for (let k = Math.max(from, i - DAY + 1); k < i; k++) if (m.r.has(k)) before.push(m.r.get(k)!);
    if (before.length && now.r < WATERED_BELOW * Math.max(...before.map(b => b.r)) &&
        now.r25 < WATERED_BELOW * Math.max(...before.map(b => b.r25))) {
      out.marks.push({ t: (first + i) * hourMs, kind: "watering" });
      m.wet = i;
      m.needsWatering = false;
      m.vote = m.last = null;
    } else if (i >= from) m.last = now;
    m.y.set(i, Math.log(r / cs) + TEMP_K * (tip - 20));
    m.r.set(i, now);
    if (m.needsWatering) continue;

    const recent: number[] = [];               // from the watering on: the hours before it were another level
    for (let k = Math.max(i - 5, m.wet); k <= i; k++) if (m.y.has(k)) recent.push(m.y.get(k)!);
    const level = med(recent) as number;
    const age = i - (m.wet >= 0 ? m.wet : m.start);
    // The first six hours drain, so the first settled level is the median of hours 6 to 11.
    if (!hot && age >= 11 && age < DAY && recent.length >= 3) {
      if (m.wet < 0) m.floor = m.floor === null ? level : Math.min(m.floor, level);
      else if (m.vote !== null ? level < m.vote : m.floor === null || 100 * (1 - (level - m.floor) / SPAN) >= SOAKED) {
        if (m.vote !== null) m.refs.pop();
        m.vote = level;
        m.refs = [...m.refs, level].slice(-3);
        m.floor = med(m.refs);
      }
    }
    // Same fallback as the receiver's 24-hour ring. A late dry reading
    // must never become the wet reference after a gap or a hot afternoon.
    if (!hot && age >= DAY && age < 2 * DAY && (m.floor === null || (m.wet >= 0 && !m.refs.length))) {
      const start = i - age;
      const settled: number[] = [];
      for (let h = Math.max(start + 6, i - DAY + 1); h < start + DAY; h++)
        if (m.tips.has(h) && m.y.has(h)) settled.push(m.y.get(h)!);
      const fallback = med(settled, 3);
      if (fallback !== null && (m.floor === null || 100 * (1 - (fallback - m.floor) / SPAN) >= SOAKED)) {
        m.floor = fallback;
        if (m.wet >= 0) {
          m.vote = fallback;
          m.refs = [fallback];
        }
      }
    }
    out.level[i] = level;
    out.floor[i] = m.floor;
    out.left[i] = m.floor !== null ? 100 * (1 - (level - m.floor) / SPAN) : m.wet >= 0 && age < DAY ? 100 : null;
  }
  return out;
}

// The rule run on the completed hours up to untilMs, with the same air reference as dryingHistory.
function runOf(raw: BalanceRawSensor, untilMs: number) {
  const rows = balanceRowsFrom(raw).filter(r => (r.hour + 1) * hourMs <= untilMs);
  if (!rows.length) return null;
  const air = raw.airCdPf ?? autoAirCd(rows) ??
    autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows })) ?? DEFAULT_AIR_CD_PF;
  const run = runBalance(rows, air);
  return { first: run.first, rule: waterLeftOfRun(run) };
}

// 2026-12-15 (maintainer: "is there a way for the new metrics to add a vertical 'watering detected' line"): the
// vertical lines on the charts. The last mark before sinceMs comes first when there is one, so the page can count days
// since the watering on a range that starts after it (maintainer 2026-12-15: day ticks along the water-left chart);
// the page draws no line for it.
export function cycleMarks(raw: BalanceRawSensor, sinceMs: number, untilMs: number) {
  const all = runOf(raw, untilMs)?.rule.marks ?? [];
  const before = all.filter(m => m.t < sinceMs).pop();
  return [...(before ? [before] : []), ...all.filter(m => m.t >= sinceMs)];
}

// 2026-12-15 (maintainer: "i want to see this new moisture value at the top of the history tab"): one point per
// completed UTC hour, unclamped (the card clamps it to 1..100).
// 2026-12-15 (maintainer: "this makes the plot super confusing when the bounds are discontinous across waterings"):
// every hour in one soil is drawn against that soil's latest 100 % level, so it is one scale and the last point is the
// card's number. As the median of three waterings changes, earlier points move up or down together. A probe pulled out
// before its level settled is never drawn: such an hour on the bench drew sensor 10 at -63 % on 12-12.
export function waterLeftHistory(raw: BalanceRawSensor, sinceMs: number, untilMs: number) {
  const run = runOf(raw, untilMs);
  if (!run) return [];
  const { level, floor, stretch } = run.rule;
  const latest = new Map<number, number>();
  floor.forEach((f, i) => { if (f !== null) latest.set(stretch[i], f); });
  const points: { t: number; v: number }[] = [];
  level.forEach((y, i) => {
    const t = (run.first + i + 1) * hourMs, f = latest.get(stretch[i]);
    if (y === null || f === undefined || t < sinceMs) return;
    points.push({ t, v: Math.round(1000 * (1 - (y - f) / SPAN)) / 10 });
  });
  return points;
}
