import { autoAirCd, balanceRowsFrom, runBalance, type BalanceRawSensor, type BalanceRun } from "../receiver-snapshot/water-balance.ts";
import { DEFAULT_AIR_CD_PF, levelOf, SLOPE, slopeHourly } from "../receiver-snapshot/slope.ts";
import { waterLeftCharts } from "./water-left-history.ts";

const hourMs = 3600000;

// One model run per History request. Clip before running the model so the
// selected end time also limits which waterings can set the wet reference.
export function historyCharts(raw: BalanceRawSensor | undefined, sinceMs: number, untilMs: number, waterLine: unknown = null) {
  const rows = raw && balanceRowsFrom(raw).filter(r => (r.hour + 1) * hourMs <= untilMs);
  if (!raw || !rows?.length) return { dryingRate: [], waterLeft: [], cycleMarks: [] };
  const air = raw.airCdPf ?? autoAirCd(rows) ??
    autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows })) ?? DEFAULT_AIR_CD_PF;
  const run = runBalance(rows, air);
  return { dryingRate: dryingPoints(run, sinceMs, waterLine), ...waterLeftCharts(run, sinceMs) };
}

// Soil capacitance rises with temperature. Use its own log coefficient (Alocasia scale fit, cycles 1–2,
// MSV4_RC_TEMPCO_VS_SCALE_2026-12-16.md) and express the chart's capacitance at 20 °C.
const soilCapTempK = 0.0143;

// One point per completed UTC hour. Use the model's spliced, in-soil capacitance
// before clipping to the viewport so even the 6 h History view has yesterday's data.
// Keep the legacy slope state and ratio for the drying chart. The separate
// water-left series uses the current receiver rule.
function dryingPoints(run: BalanceRun, sinceMs: number, waterLine: unknown) {
  const line = levelOf(waterLine);
  const rule = slopeHourly(run, SLOPE, true, line);
  const starts = new Set(run.segments.flatMap(s => [s.start, ...s.waterings.map(w => w.i)]));
  let soilOffset: number | null = null;
  const correctedCs = run.hours.map((h, i) => {
    if (run.ctx[i] === "soil") {
      const spliced = run.cs[i];
      const offset = h.cs !== null && spliced !== null ? h.cs - spliced : null;
      soilOffset = run.state[i] === "paused (return)" ? null : offset;
      // The settling hours after an insertion or a pot return are not soil yet; keep them out of the averages.
      if (run.state[i] === "paused (return)") return null;
      if (h.cs === null || spliced === null || h.tip === null) return spliced;
      return spliced + h.cs * Math.expm1(-soilCapTempK * (h.tip - 20));
    }
    if (run.ctx[i] === "hot" && soilOffset !== null && h.cs !== null && h.tip !== null) {
      // Carry the additive splice across a contiguous heat excursion in the same soil.
      return h.cs * Math.exp(-soilCapTempK * (h.tip - 20)) - soilOffset;
    }
    soilOffset = null;
    return null;
  });
  // 2026-12-16 (maintainer approved): a whole day, not a 6 h median. A full day cancels whatever daily cycle
  // the temperature correction leaves, and averages the ~0.24 pF hourly jitter that the overlapping 6 h medians
  // rolled into a daily-looking wave (sensor 11: sd 0.17 -> 0.04 pF/day). Each of the last 24 hours is paired
  // with the same hour a day earlier and the drops are averaged, so a missing hour (settling, a gap) drops from
  // both days and cannot shift either window's centre. The alert (slopeHourly) has its own 24 h medians.
  const dayDrop = (end: number) => {
    const v: number[] = [];
    for (let j = end - 23; j <= end; j++) {
      const a = j >= 24 ? correctedCs[j - 24] : null;
      const b = correctedCs[j];
      if (a !== null && b !== null) v.push(a - b);
    }
    return v.length >= 18 ? v.reduce((x, y) => x + y, 0) / v.length : null;
  };
  const points = [];
  let start = 0;
  for (let i = 0; i < run.cs.length; i++) {
    if (starts.has(i) || run.ctx[i] === "air") start = i;
    const t = (run.first + i + 1) * hourMs;
    if (t < sinceMs || i - start < 47 || correctedCs[i] === null || run.state[i] === "paused (return)") continue;
    const v = dayDrop(i);
    const state = rule.state[i];
    const alerting = state === "water now" || state === "overdue";
    if (v !== null) points.push({ t, v, ratio: rule.ratio[i], state, left: rule.left[i], line, waterNowStart: alerting && !(rule.state[i - 1] === "water now" ||
        rule.state[i - 1] === "overdue") });
  }
  return points;
}
