import { autoAirCd, BALANCE, balanceRowsFrom, med, runBalance, type BalanceRawSensor } from "../receiver-snapshot/water-balance.ts";
import { DEFAULT_AIR_CD_PF, SLOPE, slopeHourly } from "../receiver-snapshot/slope.ts";

// Soil capacitance rises with temperature. Use its own log coefficient (Alocasia scale fit, cycles 1–2,
// MSV4_RC_TEMPCO_VS_SCALE_2026-12-16.md) and express the chart's capacitance at 20 °C.
const soilCapTempK = 0.0143;

// One point per completed UTC hour. Use the model's spliced, in-soil capacitance
// before clipping to the viewport so even the 6 h History view has yesterday's data.
export function dryingHistory(raw: BalanceRawSensor, sinceMs: number, untilMs: number) {
  const hourMs = 3600000;
  const rows = balanceRowsFrom(raw).filter(r => (r.hour + 1) * hourMs <= untilMs);
  if (!rows.length) return [];
  const air = raw.airCdPf ?? autoAirCd(rows) ??
    autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows })) ?? DEFAULT_AIR_CD_PF;
  const run = runBalance(rows, air);
  // Keep measuring the slowdown after a rate-only alert so the preview can release
  // a held alert later. The production rule and 14-day timer run independently.
  const rule = slopeHourly(run, SLOPE, true);
  const waterings = new Map(run.segments.flatMap(s => s.waterings.map(w => [w.i, w] as const)));
  const starts = new Set([...run.segments.map(s => s.start), ...waterings.keys()]);
  let soilOffset: number | null = null;
  const correctedCs = run.hours.map((h, i) => {
    if (run.ctx[i] === "soil") {
      const spliced = run.cs[i];
      const offset = h.cs !== null && spliced !== null ? h.cs - spliced : null;
      soilOffset = run.state[i] === "paused (return)" ? null : offset;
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
  const block = (end: number) => med(correctedCs.slice(end - 5, end + 1), 4);
  const points = [];
  let start = 0;
  let held = 0;
  let firstAlert = -1;
  for (let i = 0; i < run.cs.length; i++) {
    if (starts.has(i) || run.ctx[i] === "air") {
      start = i;
      held = 0;
      firstAlert = -1;
    }
    const w = waterings.get(start);
    const valid = run.ctx[i] === "soil" && run.cs[i] !== null && run.state[i] !== "paused (return)";
    let remaining = null;
    if (valid && run.ys[i] !== null && w?.confirmed && w.settled !== null && w.pre !== null &&
        i >= (w.settleFrom ?? w.i) + BALANCE.STEP_AT[1] && w.settled - w.pre >= BALANCE.STEP_FLOOR) {
      const recent = med(run.ys.slice(i - 23, i + 1).map((y, k) => run.ctx[i - 23 + k] === "soil" ? y : null), 8);
      if (recent !== null) remaining = (recent - w.pre) / (w.settled - w.pre);
    }
    const ratio = rule.ratio[i];
    held = ratio !== null && ratio <= SLOPE.LEVEL && remaining !== null && remaining <= 0.25 ? held + 1 : 0;
    if (firstAlert < 0 && held >= SLOPE.HOLD_H) firstAlert = i;
    const t = (run.first + i + 1) * hourMs;
    if (t < sinceMs || i - start < 30 || correctedCs[i] === null || run.state[i] === "paused (return)") continue;
    const yesterday = block(i - 24);
    const today = block(i);
    if (yesterday !== null && today !== null) {
      points.push({ t, v: yesterday - today, ratio, remaining, fired: firstAlert >= 0, alertStart: i === firstAlert });
    }
  }
  return points;
}
