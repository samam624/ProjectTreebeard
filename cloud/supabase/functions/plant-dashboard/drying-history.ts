import { autoAirCd, balanceRowsFrom, runBalance, type BalanceRawSensor, type BalanceRun } from "../receiver-snapshot/water-balance.ts";
import { DEFAULT_AIR_CD_PF, SLOPE, slopeHourly } from "../receiver-snapshot/slope.ts";
import { waterLeftCharts } from "./water-left-history.ts";

const hourMs = 3600000;

// One model run per History request. Clip before running the model so the
// selected end time also limits which waterings can set the wet reference.
export function historyCharts(raw: BalanceRawSensor | undefined, sinceMs: number, untilMs: number) {
  const rows = raw && balanceRowsFrom(raw).filter(r => (r.hour + 1) * hourMs <= untilMs);
  if (!raw || !rows?.length) return { dryingRate: [], waterLeft: [], cycleMarks: [] };
  const air = raw.airCdPf ?? autoAirCd(rows) ??
    autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows })) ?? DEFAULT_AIR_CD_PF;
  const run = runBalance(rows, air);
  return { dryingRate: dryingPoints(run, sinceMs), ...waterLeftCharts(run, sinceMs) };
}

// The drying-speed chart: each hour's 24 h fall in soil capacitance as a share of the fastest since the last watering
// (slope.ts slopeHourly). Informational; the card's reminder is water left. The page reads only t and ratio, so nothing
// else is sent. t is the end of the hour.
function dryingPoints(run: BalanceRun, sinceMs: number) {
  const { ratio } = slopeHourly(run, SLOPE, true);
  const starts = new Set(run.segments.flatMap(s => [s.start, ...s.waterings.map(w => w.i)]));
  const points: { t: number; ratio: number }[] = [];
  let start = 0;
  for (let i = 0; i < run.cs.length; i++) {
    if (starts.has(i) || run.ctx[i] === "air") start = i;
    const t = (run.first + i + 1) * hourMs;
    const q = ratio[i];
    // Two whole days to compare, and none of them the hours a probe settles after a gap.
    if (t < sinceMs || i - start < 47 || q === null || run.ctx[i] === "gap" || run.state[i] === "paused (return)") continue;
    points.push({ t, ratio: Math.round(q * 1e4) / 1e4 });
  }
  return points;
}
