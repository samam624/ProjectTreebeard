import assert from "node:assert/strict";
import test from "node:test";

import {
  isValidInt32,
  isValidRawFdcCount,
  LATE_HISTORY_REFRESH_AFTER_MS,
  lateHistoryRefreshSince,
  MAX_ABSOLUTE_HISTORY_AGE_MS,
  MAX_HISTORY_ROWS_PER_UPLOAD,
  MAX_OBSERVED_FUTURE_SKEW_MS,
  MAX_QUEUED_AGE_MS,
  attachAutoCal,
  mergeLatestPlants,
  normalizeObservationId,
  observedAtIso,
  selectHistoryRows,
  validateHistoryRowIdentity,
} from "./history-batch.ts";

test("an explicit empty batch suppresses lossy latest-plant history fallback", () => {
  const selection = selectHistoryRows({ plants: [{ sensor: 1 }], historyBatch: [] });
  assert.equal(selection.usesBatch, true);
  assert.deepEqual(selection.rows, []);
});

test("legacy receivers still store latest plants when no batch field exists", () => {
  const plants = [{ sensor: 1 }, { sensor: 2 }];
  const selection = selectHistoryRows({ plants });
  assert.equal(selection.usesBatch, false);
  assert.deepEqual(selection.rows, plants);
});

test("history uploads are bounded server-side", () => {
  const historyBatch = Array.from({ length: MAX_HISTORY_ROWS_PER_UPLOAD + 5 }, (_, index) => index);
  assert.equal(selectHistoryRows({ historyBatch }).rows.length, MAX_HISTORY_ROWS_PER_UPLOAD);
});

test("queued age reconstructs observation time and clamps untrusted values", () => {
  const now = Date.parse("2026-08-23T05:00:00.000Z");
  assert.equal(observedAtIso(now, 60_000), "2026-08-23T04:59:00.000Z");
  assert.equal(observedAtIso(now, -50), "2026-08-23T05:00:00.000Z");
  assert.equal(observedAtIso(now, MAX_QUEUED_AGE_MS + 1), new Date(now - MAX_QUEUED_AGE_MS).toISOString());
});

test("a valid absolute observation time survives receiver reboot and invalid clocks fall back", () => {
  const now = Date.parse("2026-08-31T23:00:00.000Z");
  const observed = now - 36 * 60 * 60 * 1000;
  assert.equal(observedAtIso(now, 0, observed), new Date(observed).toISOString());
  assert.equal(
    observedAtIso(now, 60_000, now - MAX_ABSOLUTE_HISTORY_AGE_MS - 1),
    new Date(now - 60_000).toISOString(),
  );
  assert.equal(
    observedAtIso(now, 60_000, now + MAX_OBSERVED_FUTURE_SKEW_MS + 1),
    new Date(now - 60_000).toISOString(),
  );
});

test("compact outbox uploads replace only current sensors and preserve the rest of the latest snapshot", () => {
  assert.deepEqual(
    mergeLatestPlants(
      [{ sensor: 1, moisture: 10 }, { sensor: 2, moisture: 20 }],
      [{ sensor: 2, moisture: 21 }, { sensor: 3, moisture: 30 }, { sensor: 0, moisture: 999 }],
    ),
    [{ sensor: 1, moisture: 10 }, { sensor: 2, moisture: 21 }, { sensor: 3, moisture: 30 }],
  );
});

test("a compact latest-plant entry keeps the fields only a full snapshot sends", () => {
  // 2026-11-10: compact uploads replaced the whole entry, dropping autoCal, so the dashboard
  // used the card's preset range instead of the one the display uses.
  const autoCal = { ready: true, region: true, dryBound: 13657, wetBound: 18988 };
  const merged = mergeLatestPlants<Record<string, unknown>>(
    [{ sensor: 10, moisture: 13900, received: 500, autoCal, raw: { batteryMv: 3800 } }],
    [{ sensor: 10, moisture: 13807, raw: { batteryMv: 3820 } }],
  );
  assert.deepEqual(merged, [{ sensor: 10, moisture: 13807, received: 500, autoCal, raw: { batteryMv: 3820 } }]);
});

test("the range served to the display is written onto the stored snapshot's plants", () => {
  const row = { sensorId: 10, ready: true, dryBound: 15127, wetBound: 20457, daysSinceLastWatering: 10.4, lastWateredAtMs: 1793401200000, region: true };
  const plants = [{ sensor: 10, moisture: 13807 }, { sensor: 1, moisture: 289 }];
  const out = attachAutoCal<Record<string, unknown>>(plants, [row]);
  assert.deepEqual(out, [
    { sensor: 10, moisture: 13807, autoCal: { ready: true, dryBound: 15127, wetBound: 20457, daysSinceLastWatering: 10.4, lastWateredAtMs: 1793401200000, dryBoundTrendingLower: false, region: true } },
    { sensor: 1, moisture: 289 },
  ]);
  // Nothing to write when the stored range already matches, or there is no snapshot.
  assert.equal(attachAutoCal(out, [row]), null);
  assert.equal(attachAutoCal([], [row]), null);
});

test("observation ids are required and bounded for idempotent batches", () => {
  assert.equal(normalizeObservationId("  ABC-123  "), "ABC-123");
  assert.equal(normalizeObservationId(""), null);
  assert.equal(normalizeObservationId("x".repeat(97)), null);
});

test("a malformed row's identity is rejected without touching a well-formed sibling", () => {
  assert.deepEqual(validateHistoryRowIdentity({ sensor: 3, observationId: "boot1-42" }), {
    sensorId: 3,
    observationId: "boot1-42",
  });
  assert.equal(validateHistoryRowIdentity({ sensor: 0, observationId: "boot1-42" }), null);
  assert.equal(validateHistoryRowIdentity({ sensor: -1, observationId: "boot1-42" }), null);
  assert.equal(validateHistoryRowIdentity({ sensor: Number.NaN, observationId: "boot1-42" }), null);
  assert.equal(validateHistoryRowIdentity({ sensor: 3, observationId: "" }), null);
  assert.equal(validateHistoryRowIdentity({ sensor: 3 }), null);
  assert.equal(validateHistoryRowIdentity(null), null);
  // Regression: msv2_store_sensor_reading_batch casts sensorId with `::integer` and has no
  // per-row exception handler - a fractional or out-of-int4-range value used to pass the old
  // Number.isFinite-only check here, reach the RPC, throw, and roll back every sibling row in
  // the same batch (see isValidInt32's comment in history-batch.ts).
  assert.equal(validateHistoryRowIdentity({ sensor: 3.5, observationId: "boot1-42" }), null);
  assert.equal(validateHistoryRowIdentity({ sensor: 2147483648, observationId: "boot1-42" }), null);
});

test("isValidInt32 rejects fractional and out-of-int4-range values, matching the RPC's ::integer cast", () => {
  assert.equal(isValidInt32(42), true);
  assert.equal(isValidInt32(0), true);
  assert.equal(isValidInt32(-1), true);
  assert.equal(isValidInt32(3.5), false);
  assert.equal(isValidInt32(Number.NaN), false);
  assert.equal(isValidInt32(Infinity), false);
  assert.equal(isValidInt32(2147483647), true);
  assert.equal(isValidInt32(2147483648), false);
  assert.equal(isValidInt32(-2147483649), false);
});

test("isValidRawFdcCount rejects negative and above-28-bit values, matching the FDC2214 count register domain", () => {
  assert.equal(isValidRawFdcCount(0), true);
  assert.equal(isValidRawFdcCount(0x0fffffff), true);
  assert.equal(isValidRawFdcCount(0x0fffffff + 1), false);
  assert.equal(isValidRawFdcCount(-1), false);
  assert.equal(isValidRawFdcCount(1.5), false);
});

test("a batch with one malformed row still processes every other row (the receiver-snapshot fix this backs)", () => {
  // Mirrors the loop in index.ts: rows failing identity validation are dropped and
  // counted separately, everything else is queued for the RPC - one bad row must never
  // discard its well-formed siblings.
  const rows = [
    { sensor: 1, observationId: "boot1-1" },
    { sensor: 0, observationId: "boot1-2" }, // malformed: sensor <= 0
    { sensor: 2, observationId: "" }, // malformed: no observationId
    { sensor: 3, observationId: "boot1-4" },
  ];
  const valid = [];
  let malformedDropped = 0;
  for (const row of rows) {
    const identity = validateHistoryRowIdentity(row);
    if (!identity) {
      malformedDropped++;
      continue;
    }
    valid.push(identity);
  }
  assert.equal(malformedDropped, 2);
  assert.deepEqual(
    valid.map((v) => v.sensorId),
    [1, 3],
  );
  // historyAccepted (stored + malformedDropped) must equal the original row count so the
  // receiver's contiguous-prefix ack can safely advance past the whole batch.
  assert.equal(valid.length + malformedDropped, rows.length);
});

test("a late batch refreshes the hourly cache from its oldest row's hour; a current one does not", () => {
  const now = Date.parse("2026-12-08T12:00:00.000Z");
  const iso = (agoMs: number) => new Date(now - agoMs).toISOString();
  const H = 3600000;
  // a current batch: the read path's own 48 h refresh covers it
  assert.equal(lateHistoryRefreshSince([iso(10 * 60000), iso(5 * H)], now), null);
  assert.equal(lateHistoryRefreshSince([iso(LATE_HISTORY_REFRESH_AFTER_MS)], now), null);
  // a 3-day-old row: refresh from the start of its hour
  assert.equal(lateHistoryRefreshSince([iso(10 * 60000), iso(72 * H + 25 * 60000), iso(30 * H)], now),
               "2026-12-05T11:00:00.000Z");
  // the oldest the batch path accepts still refreshes
  assert.ok(lateHistoryRefreshSince([iso(MAX_ABSOLUTE_HISTORY_AGE_MS)], now) !== null);
  // nothing parseable: nothing to refresh
  assert.equal(lateHistoryRefreshSince([null, undefined, "not a time"], now), null);
  assert.equal(lateHistoryRefreshSince([], now), null);
});
