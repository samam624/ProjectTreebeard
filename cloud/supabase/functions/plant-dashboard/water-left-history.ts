import { autoAirCd, balanceRowsFrom, runBalance, type BalanceRawSensor, type BalanceRun } from "../receiver-snapshot/water-balance.ts";
import { DEFAULT_AIR_CD_PF, keepClockThroughDepth, WATER_LEFT, waterLeftHourly } from "../receiver-snapshot/slope.ts";

// 2026-12-15 (maintainer: "i want to see this new moisture value at the top of the history tab"): the card's
// water left (temperature-corrected ln(Rsoil / soil C) against the segment's wet floor, receiver-snapshot
// slope.ts waterLeftHourly) as a history series, one point per completed UTC hour. The value is the rule's own,
// unclamped (the card clamps it to 1..100). The steps the rule classified (wetter / depth / contact) are attached
// to the first point after them, in order. Same input and air reference as dryingHistory.
const hourMs = 3600000;

// The model run on the completed hours up to untilMs, with the same air reference as dryingHistory.
function modelOf(raw: BalanceRawSensor, untilMs: number) {
  const rows = balanceRowsFrom(raw).filter(r => (r.hour + 1) * hourMs <= untilMs);
  if (!rows.length) return null;
  const air = raw.airCdPf ?? autoAirCd(rows) ??
    autoAirCd(balanceRowsFrom({ ...raw, balanceRows: raw.airRows })) ?? DEFAULT_AIR_CD_PF;
  return runBalance(rows, air);
}

// 2026-12-15 (maintainer: "is there a way for the new metrics to add a vertical 'watering detected' line"): the
// moments the slope rule starts a cycle. "watering": a rise the rule counts as a watering (the clock restarts; a
// depth step is not one, keepClockThroughDepth). "in soil": a new segment that is not a watering (the probe went
// into soil after hours in air, or the record starts). t is the start of the hour the rise or insertion fell in.
// The last mark before sinceMs comes first when there is one, so the page can count days since the watering on a
// range that starts after it (maintainer 2026-12-15: day ticks along the water-left chart); the page draws no
// line for it.
export function cycleMarks(raw: BalanceRawSensor, sinceMs: number, untilMs: number) {
  const run = modelOf(raw, untilMs);
  if (!run) return [];
  const all = cycleMarksOfRun(run).filter(m => m.t <= untilMs);
  const before = all.filter(m => m.t < sinceMs).pop();
  return [...(before ? [before] : []), ...all.filter(m => m.t >= sinceMs)];
}

export function cycleMarksOfRun(run: BalanceRun) {
  const kept = keepClockThroughDepth(run, waterLeftHourly(run).events).waterings;
  const marks: { t: number; kind: "watering" | "in soil" }[] = [];
  for (const seg of run.segments) {
    if (!kept.has(seg.start)) marks.push({ t: (run.first + seg.start) * hourMs, kind: "in soil" });
    for (const w of seg.waterings) if (kept.has(w.i)) marks.push({ t: (run.first + w.i) * hourMs, kind: "watering" });
  }
  return marks.sort((a, b) => a.t - b.t);
}

export function waterLeftHistory(raw: BalanceRawSensor, sinceMs: number, untilMs: number) {
  const run = modelOf(raw, untilMs);
  if (!run) return [];
  const wl = waterLeftHourly(run);
  // 2026-12-15 (maintainer: "this makes the plot super confusing when the bounds are discontinous across
  // waterings"): every hour of a segment is drawn against that segment's latest floor, so one segment is one scale
  // and the last point is the card's number. As the three-watering median changes, earlier readings
  // can move up or down on this common scale. Rule decisions stay causal (slope.ts); only this drawing is rebased.
  const finalFloor: (number | null)[] = new Array(wl.left.length).fill(null);
  const bounds = [...run.segments.map(s => s.start).sort((a, b) => a - b), wl.left.length];
  for (let s = 0; s + 1 < bounds.length; s++) {
    let f: number | null = null;
    for (let i = bounds[s]; i < bounds[s + 1]; i++) if (wl.floors[i] !== null) f = wl.floors[i];
    for (let i = bounds[s]; i < bounds[s + 1]; i++) finalFloor[i] = f;
  }
  const kinds = new Map(wl.events.map(([i, kind]) => [i, kind] as const));
  const points: { t: number; v: number; steps?: string[] }[] = [];
  let steps: string[] = [];
  for (let i = 0; i < wl.left.length; i++) {
    const kind = kinds.get(i);
    if (kind) steps.push(kind);
    const raw = wl.left[i];
    // 2026-12-15 (maintainer: "stranage single dots in the plots messing up scaling"): hours the model holds as
    // "paused (return)" (soil again, not yet known to be the same pot; e.g. a probe handled on the bench) are left
    // out, as dryingHistory already does. One such hour drew sensor 10 at -63 % on 12-12.
    if (raw === null || run.state[i] === "paused (return)") continue;
    const fi = wl.floors[i], ff = finalFloor[i];
    const v = fi !== null && ff !== null ? raw - 100 * (fi - ff) / WATER_LEFT.SPAN : raw;
    const t = (run.first + i + 1) * hourMs;
    if (t < sinceMs) {
      steps = [];
      continue;
    }
    points.push(steps.length ? { t, v: Math.round(v * 10) / 10, steps } : { t, v: Math.round(v * 10) / 10 });
    steps = [];
  }
  return points;
}
