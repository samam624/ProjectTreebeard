import { MSV4_MOISTURE_SCALE } from "./msv3-diagnostics.ts";
import { slopeBounds, slopeVerdict } from "./slope.ts";

export const MAX_HISTORY_ROWS_PER_UPLOAD = 128;
export const MAX_QUEUED_AGE_MS = 7 * 24 * 60 * 60 * 1000;
export const MAX_ABSOLUTE_HISTORY_AGE_MS = 90 * 24 * 60 * 60 * 1000;
export const MAX_OBSERVED_FUTURE_SKEW_MS = 5 * 60 * 1000;

// msv2_store_sensor_reading_batch (migration 035) casts every one of these fields with
// `::integer` in a loop with no per-row exception handler - a non-integer-formatted value
// (e.g. a stray "3.5") or one outside Postgres's int4 range throws and rolls back the WHOLE
// batch transaction, not just the offending row, and the caller (index.ts) treats that as a
// transient error and has the receiver retry the same poisoned batch forever. Number.isFinite
// alone (the previous check) accepts both those cases. Use this for every field whose column
// is `integer`.
const INT4_MIN = -2147483648;
const INT4_MAX = 2147483647;
export function isValidInt32(value: number): boolean {
  return Number.isInteger(value) && value >= INT4_MIN && value <= INT4_MAX;
}

// rawFdcCounts maps to a `bigint` column, but is physically the FDC2214's 28-bit raw count
// register (see MobileAppPage.h's own maxFdcCount = 0x0FFFFFFF for the same bound) - far
// below where Number's float precision would lose integer accuracy, and never negative.
const RAW_FDC_COUNT_MAX = 0x0fffffff;
export function isValidRawFdcCount(value: number): boolean {
  return Number.isSafeInteger(value) && value >= 0 && value <= RAW_FDC_COUNT_MAX;
}

export type HistoryBatchEnvelope<T> = {
  plants?: T[];
  historyBatch?: T[];
};

type LatestPlant = {
  sensor?: unknown; moistureScale?: unknown; moisture?: unknown; autoCal?: unknown; ageMs?: unknown; moistureAgeMs?: unknown;
};

// A stored reading's ages count to the moment its snapshot arrived. Kept under a newer snapshot, they have to grow by the
// time between the two.
function agedPlant<T extends LatestPlant>(plant: T, elapsedMs: number): T {
  const aged: T = { ...plant };
  for (const key of ["ageMs", "moistureAgeMs"] as const) {
    const age = plant[key];
    if (typeof age === "number") aged[key] = (age + elapsedMs) as T[typeof key];
  }
  return aged;
}

// The time since the stored snapshot arrived, for mergeLatestPlants().
export function msSince(receivedAt: unknown, nowMs: number): number {
  const at = Date.parse(String(receivedAt ?? ""));
  return Number.isFinite(at) ? Math.max(0, nowMs - at) : 0;
}

// MSV4 region bounds encode a decision at one reading. As on the receiver,
// move them with the reading until the next full decision. Keep the actual
// new sample for raw displays and cards using manual calibration.
function mergeCompactPlant<T extends LatestPlant>(previous: T, update: T): T {
  const merged = { ...previous, ...update };
  if ("autoCal" in update) return merged;
  if (previous.moistureScale !== merged.moistureScale) {
    delete merged.autoCal;
    return merged;
  }
  const cal = previous.autoCal;
  if (merged.moistureScale !== MSV4_MOISTURE_SCALE || previous.moisture === merged.moisture ||
      !cal || typeof cal !== "object" || !("region" in cal && cal.region === true) ||
      !("ready" in cal && cal.ready === true)) return merged;

  const { dryBound, wetBound } = cal as Record<string, unknown>;
  const valid = (n: unknown): n is number => typeof n === "number" && Number.isInteger(n) && n >= 0 && n <= 65535;
  if (valid(previous.moisture) && valid(merged.moisture) && valid(dryBound) && valid(wetBound) && wetBound > dryBound) {
    const percent = Math.round((previous.moisture - dryBound) * 100 / (wetBound - dryBound));
    const bounds = slopeBounds({ ready: true, percent, verdict: slopeVerdict(percent) }, merged.moisture);
    if (bounds) {
      merged.autoCal = { ...cal, dryBound: bounds.dry, wetBound: bounds.wet };
      return merged;
    }
  }
  // An unrepresentable reading must not turn the old range into new advice.
  merged.autoCal = { ...cal, ready: false, region: false, uncertain: true, dryBound: 0, wetBound: 0 };
  return merged;
}

// sinceStoredMs: how long ago the stored plants arrived. After a restart the receiver leaves out every probe it has not heard
// again yet; without this, such a probe's last reading looked new for as long as the receiver kept uploading.
export function mergeLatestPlants<T extends LatestPlant>(
  existingPlants: T[] | null | undefined,
  latestPlants: T[] | null | undefined,
  sinceStoredMs: number,
): T[] {
  const merged = new Map<number, T>();
  for (const plant of Array.isArray(existingPlants) ? existingPlants : []) {
    const sensorId = Number(plant?.sensor);
    if (isValidInt32(sensorId) && sensorId > 0) merged.set(sensorId, agedPlant(plant, sinceStoredMs));
  }
  // Bound the receiver-supplied latest cache independently of historyBatch. The current
  // firmware has at most 16 sensors; 128 leaves rollout room without accepting an
  // unbounded object merge from the network.
  // A compact entry carries only the fast-changing fields. Fields it leaves out (autoCal, the
  // missed/received counters) keep the value from the last full snapshot, at most 10 minutes
  // old. Replacing the entry whole dropped autoCal from the stored snapshot between full ones,
  // and the dashboard then fell back to each card's preset 120/175 range (found 2026-11-10).
  for (const plant of (Array.isArray(latestPlants) ? latestPlants : []).slice(0, 128)) {
    const sensorId = Number(plant?.sensor);
    if (!isValidInt32(sensorId) || sensorId <= 0) continue;
    const existing = merged.get(sensorId);
    merged.set(sensorId, existing && typeof existing === "object" && plant && typeof plant === "object"
      ? mergeCompactPlant(existing, plant)
      : plant);
  }
  return [...merged.entries()].sort(([left], [right]) => left - right).map(([, plant]) => plant);
}

// The range a receiver's autocal pull was just served, written onto the plants of its stored
// latest snapshot in the shape the receiver itself uploads (sensorDataJson's "autoCal"), so the
// dashboard shows the range the display uses without waiting for a full snapshot. Those are
// 18 KB and fail when the receiver's TLS heap is fragmented (2026-11-10: 104 mbedTLS
// allocation failures in 11.6 h). Returns null when nothing would change.
export type AutoCalRow = {
  sensorId: number;
  ready: boolean;
  dryBound: number | null;
  wetBound: number | null;
  daysSinceLastWatering: number | null;
  lastWateredAtMs: number | null;
  region: boolean;
  // Set by the MSV4 water-balance rows (water-balance.ts); passed through when present.
  uncertain?: boolean;
  outOfSoil?: boolean;   // MSV4 slope rows (slope.ts)
  soonerThanUsual?: boolean;
  usualIntervalDays?: number | null;
};
export function attachAutoCal<T extends { sensor?: unknown; autoCal?: unknown }>(
  plants: T[] | null | undefined,
  rows: AutoCalRow[],
): T[] | null {
  if (!Array.isArray(plants) || plants.length === 0) return null;
  const bySensor = new Map(rows.map((row) => [row.sensorId, row]));
  let changed = false;
  const out = plants.map((plant) => {
    const row = bySensor.get(Number(plant?.sensor));
    if (!row || !plant || typeof plant !== "object") return plant;
    const autoCal = {
      ready: row.ready,
      dryBound: row.dryBound ?? 0,
      wetBound: row.wetBound ?? 0,
      daysSinceLastWatering: row.daysSinceLastWatering,
      lastWateredAtMs: row.lastWateredAtMs,
      dryBoundTrendingLower: false,
      region: row.region,
      ...(row.uncertain !== undefined ? { uncertain: row.uncertain } : {}),
      ...(row.outOfSoil !== undefined ? { outOfSoil: row.outOfSoil } : {}),
      ...(row.soonerThanUsual !== undefined ? { soonerThanUsual: row.soonerThanUsual } : {}),
      ...(row.usualIntervalDays !== undefined ? { usualIntervalDays: row.usualIntervalDays } : {}),
    };
    if (JSON.stringify(plant.autoCal) === JSON.stringify(autoCal)) return plant;
    changed = true;
    return { ...plant, autoCal };
  });
  return changed ? out : null;
}

export function selectHistoryRows<T>(snapshot: HistoryBatchEnvelope<T>): {
  usesBatch: boolean;
  rows: T[];
} {
  const usesBatch = Array.isArray(snapshot.historyBatch);
  const source = usesBatch ? snapshot.historyBatch! : Array.isArray(snapshot.plants) ? snapshot.plants : [];
  return {
    usesBatch,
    rows: source.slice(0, MAX_HISTORY_ROWS_PER_UPLOAD),
  };
}

export function normalizeObservationId(value: unknown): string | null {
  const normalized = String(value ?? "").trim();
  if (!normalized || normalized.length > 96) return null;
  return normalized;
}

// A batch row that fails this check is unrecoverably malformed - retrying it will never
// succeed, so the caller should drop it (not the whole batch) and still count it toward
// the accepted-row total returned to the receiver, which only knows how to acknowledge a
// contiguous prefix of what it sent.
export function validateHistoryRowIdentity(
  plant: { sensor?: unknown; observationId?: unknown } | null | undefined,
): { sensorId: number; observationId: string } | null {
  const sensorId = Number(plant?.sensor);
  if (!isValidInt32(sensorId) || sensorId <= 0) return null;

  const observationId = normalizeObservationId(plant?.observationId);
  if (!observationId) return null;

  return { sensorId, observationId };
}

export function observedAtIso(serverNowMs: number, queuedAgeMs: unknown, observedAtMs?: unknown): string {
  // Durable receiver journals can outlive a reboot, while millis()/queuedAgeMs cannot.
  // Prefer the receiver's server-anchored absolute time when it falls in a conservative
  // window. Values outside the window are untrusted input and use the bounded legacy age.
  const absoluteMs = Number(observedAtMs);
  if (
    Number.isSafeInteger(absoluteMs) &&
    absoluteMs >= serverNowMs - MAX_ABSOLUTE_HISTORY_AGE_MS &&
    absoluteMs <= serverNowMs + MAX_OBSERVED_FUTURE_SKEW_MS
  ) {
    return new Date(absoluteMs).toISOString();
  }
  const numericAge = Number(queuedAgeMs);
  const ageMs = Number.isFinite(numericAge)
    ? Math.min(Math.max(Math.trunc(numericAge), 0), MAX_QUEUED_AGE_MS)
    : 0;
  return new Date(serverNowMs - ageMs).toISOString();
}

// msv2_read_sensor_hourly_moisture (migrations 046/047) refreshes the hourly cache the watering
// models read from at most 48 h back once the cache is current. Rows are accepted up to
// MAX_ABSOLUTE_HISTORY_AGE_MS old, so a backlog arriving late (a receiver that was offline for days)
// landed in history but never in the model's hours (2026-12-08 review). The batch path refreshes from
// the oldest accepted row's hour when that is older than this.
export const LATE_HISTORY_REFRESH_AFTER_MS = 46 * 60 * 60 * 1000;

// The time to refresh the hourly cache from after storing these rows, or null when every row is
// within the read path's own refresh window.
export function lateHistoryRefreshSince(receivedAtIso: readonly (string | null | undefined)[], serverNowMs: number): string | null {
  let oldest = Infinity;
  for (const iso of receivedAtIso) {
    const ms = Date.parse(iso ?? "");
    if (Number.isFinite(ms) && ms < oldest) oldest = ms;
  }
  if (!Number.isFinite(oldest) || serverNowMs - oldest <= LATE_HISTORY_REFRESH_AFTER_MS) return null;
  return new Date(Math.floor(oldest / 3600000) * 3600000).toISOString();
}
