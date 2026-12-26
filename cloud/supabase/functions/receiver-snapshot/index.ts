import { createClient } from "https://esm.sh/@supabase/supabase-js@2";
import { deriveRegion, regionAutoCalRow, type RegionRawSensor } from "./region.ts";
import { type BalanceRawSensor } from "./water-balance.ts";
import { parseWaterDays, parseWaterLines, slopeAutoCalRow } from "./slope.ts";
import {
  attachAutoCal,
  type AutoCalRow,
  isValidInt32,
  isValidRawFdcCount,
  lateHistoryRefreshSince,
  mergeLatestPlants,
  msSince,
  observedAtIso,
  selectHistoryRows,
  validateHistoryRowIdentity,
} from "./history-batch.ts";
import { MSV4_MOISTURE_SCALE, parseMsv3Diagnostics, parseMsv4DieTempQuarterC } from "./msv3-diagnostics.ts";
import { selectRawSweepRows } from "./raw-sweeps.ts";
import { parseTemperatureCompensation } from "./temperature-compensation.ts";

// Permissive on purpose - not a full RFC 791/4291 validator, just enough to keep obviously
// non-address content (a hostname, an empty segment, stray proxy annotations) from ever
// reaching a Postgres `inet` cast.
function looksLikeIpAddress(value: string): boolean {
  const ipv4Match = value.match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
  if (ipv4Match) {
    return ipv4Match.slice(1).every((octet) => Number(octet) <= 255);
  }
  return value.includes(":") && /^[0-9a-fA-F:]+(%[\w.-]+)?$/.test(value);
}

const corsHeaders = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Headers": "authorization, x-client-info, apikey, content-type",
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
};

type PlantReading = {
  sensor?: number;
  wake?: number;
  // Receiver-smoothed presentation value. Older receivers only send this field, so
  // ingestion falls back to it for both history series during a rolling deployment.
  moisture?: number;
  // Latest unsmoothed receiver-derived measurement. This remains the source for the
  // original history column and therefore for auto-calibration.
  measuredMoisture?: number;
  moistureScale?: number;
  raw?: {
    moistureKHz?: number;
    fdcCounts?: number;
    batteryMv?: number;
    charging?: boolean;
    // MSV3 software-only board-temperature/bare-tank-reference diagnostics (2026-08-25) - two
    // independent raw observables, not a computed/compensated moisture value. See
    // msv3-diagnostics.ts's parseMsv3Diagnostics() for validation and MSV3_Moisture_BLE_Sleep.ino
    // for where these originate.
    boardTempQuarterC?: number;
    bareTankFdcCounts?: number;
    caplessTank?: boolean;
    tankPhase?: number;
    // MSV4 only (moistureScale 4): fit diagnostics, packed into the bare-tank column by
    // parseMsv3Diagnostics(). On those rows fdcCounts is soil resistance in 0.1 ohm and
    // boardTempQuarterC is the blade-tip temperature.
    // dieTempQuarterC (nRF52840 die) is stored in raw_moisture_khz for those rows.
    // cdCentiPf (direct plate capacitance, 0.01 pF) joins the packed word above bit 32. A probe
    // sends cpDeciPf or cdCentiPf depending on its firmware, never both.
    msv4?: {
      cmDeciPf?: number;
      cpDeciPf?: number;
      fitRmsE4?: number;
      dieTempQuarterC?: number;
      cdCentiPf?: number;
      // The latest raw scan-response sweep (probe 262172 onward), stored by raw-sweeps.ts.
      sweep?: { wake?: number; ageMs?: number; hex?: string };
    };
  };
  batteryPercent?: number;
  rssi?: number;
  ageMs?: number;
  observationId?: string;
  queuedAgeMs?: number;
  // Server-time-anchored timestamp from durable receiver outboxes. Unlike queuedAgeMs,
  // this remains meaningful after the ESP32 reboots while rows are waiting on flash.
  observedAtMs?: number;
  temperatureCompensatedLogRatioPpm?: number;
  temperatureCompensationModelVersion?: number;
  temperatureCompensation?: {
    logRatioPpm?: number;
    modelVersion?: number;
  };
};

type Snapshot = {
  receiverId?: string;
  claimCode?: string;
  build?: string;
  sentAtMs?: number;
  historyOnly?: boolean;
  config?: {
    version?: number;
  };
  plants?: PlantReading[];
  latestPlants?: PlantReading[];
  historyBatch?: PlantReading[];
};

type DisplaySettingsRow = {
  receiver_id: string;
  brightness_percent: number;
  screen_on: boolean;
  settings_version: number;
  updated_at: string;
  updated_by: string;
};

function displaySettingsJson(row: DisplaySettingsRow | null | undefined) {
  if (!row) return null;
  return {
    receiverId: row.receiver_id,
    brightnessPercent: row.brightness_percent,
    screenOn: row.screen_on,
    settingsVersion: row.settings_version,
    updatedAt: row.updated_at,
    updatedBy: row.updated_by,
  };
}

async function verifyReceiverToken(
  supabase: any,
  receiverId: string,
  providedToken: string,
): Promise<boolean> {
  if (!providedToken || !receiverId) return false;
  const { data: verified, error: verifyError } = await supabase.rpc("msv2_verify_receiver_api_token", {
    p_receiver_id: receiverId,
    p_api_token: providedToken,
  });
  return !verifyError && verified === true;
}

function jsonResponse(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: {
      ...corsHeaders,
      "Content-Type": "application/json",
    },
  });
}

function bearerToken(request: Request): string {
  const header = request.headers.get("authorization") ?? "";
  const prefix = "Bearer ";
  return header.startsWith(prefix) ? header.slice(prefix.length).trim() : "";
}

function requireEnv(name: string, fallbackName = ""): string {
  const value = Deno.env.get(name) || (fallbackName ? Deno.env.get(fallbackName) : "");
  if (!value) {
    throw new Error(fallbackName ? `${name} or ${fallbackName} is not configured` : `${name} is not configured`);
  }
  return value;
}

Deno.serve(async (request) => {
  if (request.method === "OPTIONS") {
    return new Response(null, {
      status: 204,
      headers: corsHeaders,
    });
  }

  try {
    const supabaseUrl = requireEnv("SUPABASE_URL", "URL");
    const serviceRoleKey = requireEnv("SUPABASE_SERVICE_ROLE_KEY", "SERVICE_ROLE_KEY");
    const supabase = createClient(supabaseUrl, serviceRoleKey, {
      auth: {
        persistSession: false,
      },
    });

    const providedToken = bearerToken(request);
    const requestUrl = new URL(request.url);

    if (request.method === "GET") {
      const url = requestUrl;
      const receiverId = url.searchParams.get("receiverId");
      const wantsConfig = url.searchParams.get("config") === "1";
      const wantsDisplay = url.searchParams.get("display") === "1";
      const wantsHistory = url.searchParams.get("history") === "1";
      const wantsAutoCal = url.searchParams.get("autocal") === "1";

      const cleanReceiverId = String(receiverId ?? "").trim();
      if (!cleanReceiverId) {
        return jsonResponse({ ok: false, error: "receiverId required" }, 400);
      }
      if (!(await verifyReceiverToken(supabase, cleanReceiverId, providedToken))) {
        return jsonResponse({ ok: false, error: "unauthorized" }, 401);
      }

      if (wantsDisplay) {
        const currentVersion = Number(url.searchParams.get("currentVersion") ?? "0");
        const { data, error } = await supabase.rpc("msv2_read_receiver_pending_display_settings", {
          p_receiver_id: cleanReceiverId,
          p_current_version: Number.isFinite(currentVersion) ? currentVersion : 0,
        });
        if (error) {
          return jsonResponse({ ok: false, error: error.message }, 500);
        }
        const row = (Array.isArray(data) ? data[0] : data) as DisplaySettingsRow | null;
        return jsonResponse({ ok: true, displaySettingsApi: 1, settings: displaySettingsJson(row) });
      }

      if (wantsHistory) {
        const sensorId = Number(url.searchParams.get("sensorId") ?? "0");
        if (!Number.isFinite(sensorId) || sensorId <= 0) {
          return jsonResponse({ ok: false, error: "sensorId required" }, 400);
        }
        // Clamped before the Date math below - an unbounded sinceHours can push
        // Date.now() - sinceHours*3600_000 outside the valid Date range, throwing an
        // uncaught RangeError. 2160h (90 days) comfortably covers this endpoint's
        // widest real caller (MobileAppPage.h's History tab, 7-day range).
        const rawSinceHours = Number(url.searchParams.get("sinceHours") ?? "24");
        const sinceHours = Number.isFinite(rawSinceHours) ? Math.min(Math.max(rawSinceHours, 1), 2160) : 24;
        const since = new Date(Date.now() - sinceHours * 3600_000).toISOString();
        const rawLimit = Number(url.searchParams.get("limit") ?? "150");
        const limit = Number.isFinite(rawLimit) ? Math.min(Math.max(rawLimit, 1), 2000) : 150;
        const rawAfterId = Number(url.searchParams.get("afterId") ?? "0");
        const afterId = Number.isFinite(rawAfterId) ? Math.max(rawAfterId, 0) : 0;

        const { data, error } = await supabase.rpc("msv2_read_sensor_history", {
          p_receiver_id: cleanReceiverId,
          p_sensor_id: sensorId,
          p_since: since,
          p_after_id: afterId,
          p_limit: limit,
        });
        if (error) {
          return jsonResponse({ ok: false, error: error.message }, 500);
        }

        return jsonResponse({ ok: true, readings: data ?? [] });
      }

      if (wantsAutoCal) {
        // The "water now" region (region.ts, migrations 041 and 043): a watering line learned
        // once and then fixed, which no later watering can raise. Since 2026-10-22 every
        // autocal=1 request gets it, with or without region=1: the older range
        // (autocal.ts, msv2_read_sensor_auto_calibration) learned 0 % from where the last
        // waterings happened and moved up with every early one, and no receiver build still
        // asks for it. The row keeps the names the older range used, so an older build reads
        // it. A failure here is an error and not a fall-back to that older range: the
        // receiver keeps what it last cached.
        const localWater = url.searchParams.get("localWater") === "1";
        const rpc = localWater ? "msv2_read_receiver_calibration" : "msv2_read_sensor_hourly_moisture";
        const { data, error } = await supabase.rpc(rpc, {
          p_receiver_id: cleanReceiverId,
        });
        if (error) {
          return jsonResponse({ ok: false, error: error.message }, 500);
        }

        const nowMs = Date.now();
        const verbose = url.searchParams.get("regionDebug") === "1";
        // 2026-12-15: each MSV4 plant's water-now line from the receiver's cards ("11:30,14:25", percent;
        // absent: the default). The receiver's own copy of the rule (SlopeLocal.h) uses the same lines.
        const waterLines = parseWaterLines(url.searchParams.get("lines"));
        // 2026-12-17: the plants on the watering timer ("11:7", days; slope.ts applyWaterDays).
        const waterDays = parseWaterDays(url.searchParams.get("days"));
        const sensors = [];
        for (const raw of (data ?? []) as (RegionRawSensor & BalanceRawSensor)[]) {
          if (localWater && raw.scale === 4) {
            // Board calibration only. No history or cloud verdict on this path.
            sensors.push({ sensorId: raw.sensorId, airCdPf: raw.airCdPf,
              resetAt: (raw as { resetAt?: number }).resetAt });
            continue;
          }
          // MSV4 (moisture scale 4): the slope rule (slope.ts, 2026-12-08) on the water-balance model's
          // record (water-balance.ts runBalance, migration 046 inputs). It replays the record from
          // insertion and stores nothing. Every other probe keeps region.ts.
          if (raw.scale === 4 && Array.isArray(raw.balanceRows)) {
            sensors.push(slopeAutoCalRow(raw, nowMs, verbose, waterLines.get(Number(raw.sensorId)),
                                         waterDays.get(Number(raw.sensorId))));
            continue;
          }
          const region = deriveRegion(raw, nowMs);
          if (region.anchorToStore !== null) {
            const { error: anchorError } = await supabase.rpc("msv2_set_sensor_region_anchor_if_unset", {
              p_receiver_id: cleanReceiverId,
              p_sensor_id: region.sensorId,
              p_region_drop: region.anchorToStore,
              p_region_mode: region.mode,
            });
            if (anchorError) {
              console.error(`region anchor not stored for sensor ${region.sensorId}: ${anchorError.message}`);
            }
          }
          // The fixed region (region.ts rule 7, migration 043), when first fixed and when lowered.
          if (region.lineToStore !== null) {
            const { error: lineError } = await supabase.rpc("msv2_set_sensor_region_line_if_lower", {
              p_receiver_id: cleanReceiverId,
              p_sensor_id: region.sensorId,
              p_region_top: region.lineToStore.top,
              p_region_bottom: region.lineToStore.bottom,
              p_region_full: region.lineToStore.full,
              p_region_line_hour: region.lineToStore.hour,
            });
            if (lineError) {
              console.error(`region line not stored for sensor ${region.sensorId}: ${lineError.message}`);
            }
          }
          sensors.push(regionAutoCalRow(region, verbose));
        }
        // Local firmware publishes its own autoCal. A cloud patch here could
        // overwrite a newer receiver decision with an empty calibration.
        if (localWater) return jsonResponse({ ok: true, regionApi: 1, localWater: true, sensors });
        // The dashboard reads the stored latest snapshot; give it the range just served to the
        // display (attachAutoCal). Best effort: the display's answer never waits on it failing.
        try {
          const { data: latestRows, error: latestError } = await supabase.rpc("msv2_read_latest_snapshots", {
            p_receiver_id: cleanReceiverId,
            p_limit: 1,
          });
          const latest = !latestError && Array.isArray(latestRows) ? latestRows[0] : null;
          const stored = latest?.snapshot && typeof latest.snapshot === "object" ? latest.snapshot as Record<string, unknown> : null;
          const plants = stored
            ? attachAutoCal(stored.plants as PlantReading[] | undefined, sensors as AutoCalRow[])
            : null;
          if (stored && plants) {
            const { error: patchError } = await supabase.from("msv2_latest_snapshots")
              .update({ snapshot: { ...stored, plants } })
              .eq("receiver_id", cleanReceiverId);
            if (patchError) console.error(`autoCal not written to the latest snapshot: ${patchError.message}`);
          } else if (latestError) {
            console.error(`latest snapshot not read for autoCal: ${latestError.message}`);
          }
        } catch (patchFailure) {
          console.error(`autoCal not written to the latest snapshot: ${String(patchFailure)}`);
        }
        return jsonResponse({ ok: true, regionApi: 1, sensors });
      }

      if (wantsConfig) {
        const currentVersion = Number(url.searchParams.get("currentVersion") ?? "0");
        const { data, error } = await supabase.rpc("msv2_read_receiver_pending_config", {
          p_receiver_id: cleanReceiverId,
          p_current_version: Number.isFinite(currentVersion) ? currentVersion : 0,
        });
        if (error) {
          return jsonResponse({ ok: false, error: error.message }, 500);
        }
        const config = Array.isArray(data) ? data[0] : data;
        return jsonResponse({ ok: true, config: config ?? null });
      }

      const { data, error } = await supabase.rpc("msv2_read_latest_snapshots", {
        p_receiver_id: cleanReceiverId,
        p_limit: 1,
      });
      if (error) {
        return jsonResponse({ ok: false, error: error.message }, 500);
      }

      return jsonResponse({
        ok: true,
        snapshots: data ?? [],
      });
    }

    if (request.method !== "POST") {
      return jsonResponse({ ok: false, error: "method not allowed" }, 405);
    }

    const snapshot = await request.json() as Snapshot & {
      brightnessPercent?: number;
      screenOn?: boolean;
      baseVersion?: number;
    };
    const receiverId = String(snapshot.receiverId ?? "").trim();
    if (!receiverId) {
      return jsonResponse({ ok: false, error: "receiverId required" }, 400);
    }

    if (!(await verifyReceiverToken(supabase, receiverId, providedToken))) {
      return jsonResponse({ ok: false, error: "unauthorized" }, 401);
    }

    if (requestUrl.searchParams.get("display") === "1") {
      const brightnessPercent = Number(snapshot.brightnessPercent);
      if (!Number.isInteger(brightnessPercent) || brightnessPercent < 1 || brightnessPercent > 100 ||
          typeof snapshot.screenOn !== "boolean") {
        return jsonResponse({ ok: false, error: "brightnessPercent 1-100 and screenOn are required" }, 400);
      }
      const { data, error } = await supabase.rpc("msv2_upsert_receiver_display_settings", {
        p_receiver_id: receiverId,
        p_brightness_percent: brightnessPercent,
        p_screen_on: snapshot.screenOn,
        p_updated_by: "receiver-touch",
      });
      if (error) {
        return jsonResponse({ ok: false, error: error.message }, 400);
      }
      const row = (Array.isArray(data) ? data[0] : data) as DisplaySettingsRow | null;
      return jsonResponse({ ok: true, displaySettingsApi: 1, settings: displaySettingsJson(row) });
    }

    const forwardedFor = request.headers.get("x-forwarded-for") ?? "";
    const forwardedForCandidate = forwardedFor.split(",")[0]?.trim() || null;
    // x-forwarded-for is attacker/proxy-controlled and goes straight into msv2_touch_receiver's
    // `p_last_ip inet` parameter - a value that doesn't parse as an address throws there and
    // 500s the WHOLE snapshot POST (moisture/history included), not just the IP-logging update.
    // Drop anything that doesn't look like an address instead of passing it through unchecked.
    const lastIp = forwardedForCandidate && looksLikeIpAddress(forwardedForCandidate) ? forwardedForCandidate : null;
    let plantCount = Array.isArray(snapshot.plants) ? snapshot.plants.length : 0;
    let configVersion = typeof snapshot.config?.version === "number" ? snapshot.config.version : null;

    const { error: receiverError } = await supabase.rpc("msv2_touch_receiver", {
      p_receiver_id: receiverId,
      p_claim_code: snapshot.claimCode ?? null,
      p_build: snapshot.build ?? null,
      p_last_ip: lastIp,
    });
    if (receiverError) {
      return jsonResponse({ ok: false, error: receiverError.message }, 500);
    }

    // A compact history-only upload avoids the ESP32's 18KB full-snapshot JSON document
    // while a backlog is draining. Merge its tiny latestPlants cache into the previous
    // latest snapshot so the dashboard remains current without overwriting config/display
    // metadata. The read-before-write is safe here: one authenticated receiver is the only
    // writer for its own receiver id, and history idempotency is handled separately below.
    let snapshotForLatest: Record<string, unknown>;
    if (snapshot.historyOnly === true) {
      const { data: latestRows, error: latestError } = await supabase.rpc("msv2_read_latest_snapshots", {
        p_receiver_id: receiverId,
        p_limit: 1,
      });
      if (latestError) {
        return jsonResponse({ ok: false, error: latestError.message }, 500);
      }
      const latestRow = Array.isArray(latestRows) ? latestRows[0] : null;
      const existingSnapshot = latestRow?.snapshot && typeof latestRow.snapshot === "object"
        ? latestRow.snapshot as Record<string, unknown>
        : {};
      const mergedPlants = mergeLatestPlants(
        existingSnapshot.plants as PlantReading[] | undefined,
        snapshot.latestPlants,
        msSince(latestRow?.received_at, Date.now()),
      );
      snapshotForLatest = {
        ...existingSnapshot,
        receiverId,
        build: snapshot.build ?? existingSnapshot.build ?? null,
        sentAtMs: snapshot.sentAtMs ?? existingSnapshot.sentAtMs ?? null,
        plants: mergedPlants,
      };
      configVersion = Number.isInteger(Number(latestRow?.config_version))
        ? Number(latestRow.config_version)
        : typeof (existingSnapshot.config as { version?: unknown } | undefined)?.version === "number"
        ? Number((existingSnapshot.config as { version: number }).version)
        : null;
      plantCount = mergedPlants.length;
    } else {
      snapshotForLatest = { ...snapshot };
    }
    // Queue/transport fields are not current receiver state and must never bloat the
    // upsert-only latest snapshot.
    delete snapshotForLatest.historyBatch;
    delete snapshotForLatest.historyOnly;
    delete snapshotForLatest.latestPlants;
    const { error: snapshotError } = await supabase.rpc("msv2_store_latest_snapshot", {
      p_receiver_id: receiverId,
      p_snapshot: snapshotForLatest,
      p_config_version: configVersion,
      p_plant_count: plantCount,
    });
    if (snapshotError) {
      return jsonResponse({ ok: false, error: snapshotError.message }, 500);
    }

    // Batch-capable receivers send every unique BLE wake accumulated since the last
    // HTTPS sync. An explicit empty historyBatch is meaningful: do not fall back to the
    // latest plants and create duplicate/stale history rows. Receivers without the field
    // retain the old one-row-per-latest-plant behavior during rolling deployment.
    const historySelection = selectHistoryRows(snapshot);
    const historyServerNowMs = Date.now();
    let historyAccepted = 0;
    if (historySelection.usesBatch && historySelection.rows.length > 0) {
      // A malformed row must not block every OTHER row in the same batch. The receiver's
      // ack model (acknowledgeHistoryUploadBatch()) removes a contiguous PREFIX of its
      // queue sized by the historyAccepted count we return - so as long as we account for
      // every row in the original batch (either stored, or deliberately dropped here as
      // unrecoverably malformed), it's safe to report the full original row count and let
      // the receiver advance past all of them. Retrying a malformed row would never
      // succeed anyway (it's a wire-format problem, not a transient one), so dropping it
      // is strictly better than the previous behavior of rejecting the whole batch with a
      // 400 and retrying the same poisoned prefix forever.
      let malformedDropped = 0;
      const readings = [];
      for (const plant of historySelection.rows) {
        const identity = validateHistoryRowIdentity(plant);
        if (!identity) {
          malformedDropped++;
          console.error(
            `dropping malformed history row for receiver ${receiverId}: ` +
              `sensor=${plant?.sensor} observationId=${plant?.observationId}`,
          );
          continue;
        }
        const { sensorId, observationId } = identity;

        const displayMoisture = Number(plant?.moisture);
        const measuredMoisture = Number(plant?.measuredMoisture);
        const moistureScale = Number(plant?.moistureScale);
        // Every field below except rawCharging/observationId/receivedAt maps to an `integer`
        // or `bigint` Postgres column that msv2_store_sensor_reading_batch casts with no
        // per-row exception handler - a value that fails isValidInt32/isValidRawFdcCount would
        // throw there and roll back the ENTIRE batch, not just this row (see history-batch.ts's
        // comment on isValidInt32). Null out anything that doesn't validate instead of ever
        // handing it to the RPC - this row is still stored, just without that one field, same
        // as the existing degrade-to-null behavior these checks already had.
        readings.push({
          sensorId,
          wake: isValidInt32(Number(plant?.wake)) ? Number(plant.wake) : null,
          moisture: isValidInt32(measuredMoisture)
            ? measuredMoisture
            : isValidInt32(displayMoisture) ? displayMoisture : null,
          displayMoisture: isValidInt32(displayMoisture) ? displayMoisture : null,
          moistureScale: isValidInt32(moistureScale) && moistureScale > 0 ? moistureScale : 1,
          // MSV4 rows have no oscillator reading; the column holds their die temperature.
          rawMoistureKHz: moistureScale === MSV4_MOISTURE_SCALE
            ? parseMsv4DieTempQuarterC(plant?.raw?.msv4)
            : isValidInt32(Number(plant?.raw?.moistureKHz))
            ? Number(plant.raw?.moistureKHz)
            : null,
          rawFdcCounts: isValidRawFdcCount(Number(plant?.raw?.fdcCounts))
            ? Number(plant.raw?.fdcCounts)
            : null,
          batteryPercent: isValidInt32(Number(plant?.batteryPercent)) ? Number(plant.batteryPercent) : null,
          // Raw battery voltage/charging alongside the receiver's own smoothed percent, so
          // the History chart can re-derive/re-tune battery presentation from the original
          // signal instead of only ever seeing what the ingest-time filter already baked in.
          rawBatteryMv: isValidInt32(Number(plant?.raw?.batteryMv)) ? Number(plant.raw?.batteryMv) : null,
          rawCharging: typeof plant?.raw?.charging === "boolean" ? plant.raw.charging : null,
          rssi: isValidInt32(Number(plant?.rssi)) ? Number(plant.rssi) : null,
          ageMs: isValidInt32(Number(plant?.ageMs)) ? Number(plant.ageMs) : null,
          observationId,
          receivedAt: observedAtIso(historyServerNowMs, plant?.queuedAgeMs, plant?.observedAtMs),
          ...parseMsv3Diagnostics(plant?.raw, moistureScale),
          ...parseTemperatureCompensation(plant),
        });
      }

      let stored = 0;
      if (readings.length > 0) {
        const { data, error: historyError } = await supabase.rpc("msv2_store_sensor_reading_batch", {
          p_receiver_id: receiverId,
          p_readings: readings,
        });
        if (historyError) {
          console.error(`sensor history batch insert failed: ${historyError.message}`);
          // A DB/RPC-level failure is a different, likely-transient problem from a
          // malformed row - fail the whole request so the receiver retries the valid
          // rows too, rather than reporting a partial success we can't actually stand
          // behind. malformedDropped rows already logged above are not recoverable by a
          // retry either way.
          return jsonResponse({ ok: false, error: historyError.message, historyAccepted }, 500);
        }
        stored = Number(data);
        if (!Number.isInteger(stored) || stored !== readings.length) {
          return jsonResponse({ ok: false, error: "history batch acknowledgement mismatch", historyAccepted }, 500);
        }
        // 2026-12-08 review: a late backlog (older than the read path's 48 h refresh) must reach the
        // hourly cache the watering models read, or those hours stay missing for good. Best effort:
        // the rows are stored either way, and a failure here is logged, not retried by the receiver.
        const refreshSince = lateHistoryRefreshSince(readings.map((r) => r.receivedAt), historyServerNowMs);
        if (refreshSince !== null) {
          const { error: refreshError } = await supabase.rpc("msv2_refresh_sensor_hourly_moisture", {
            p_receiver_id: receiverId,
            p_since: refreshSince,
          });
          if (refreshError) {
            console.error(`hourly refresh from ${refreshSince} after a late batch failed: ${refreshError.message}`);
          }
        }
      }
      // Every row in the original batch is now accounted for: stored, or dropped as
      // unrecoverably malformed. Reporting the full prefix count lets the receiver
      // advance past the malformed rows too instead of retrying them forever.
      historyAccepted = stored + malformedDropped;
    } else if (!historySelection.usesBatch && historySelection.rows.length > 0) {
      // THIS BRANCH MUST RETURN A TRUE PREFIX COUNT, exactly like the batch branch above.
      //
      // acknowledgeHistoryUploadBatch() on the receiver removes a contiguous PREFIX of its queue
      // sized by historyAccepted -- it walks the journal from the head, matching bootId/sequence
      // as it goes. The batch branch reasons about that explicitly and counts malformedDropped so
      // its total still describes a prefix. This branch used to `continue` past a skipped row
      // while NOT incrementing, which makes the returned number describe a non-prefix success set:
      // skip row 3 of 10, return 9, and the receiver drops rows 1-9 -- discarding the row that
      // actually failed and re-sending a tail row that had already succeeded.
      //
      // So: an unrecoverable row is COUNTED (retrying a wire-format problem never succeeds, and
      // the batch branch drops those too), while a transient RPC failure STOPS the count where it
      // is, leaving that row and everything after it queued for the next attempt.
      let fellBackToRetry = false;
      for (const plant of historySelection.rows) {
        const sensorId = Number(plant?.sensor);
        if (!Number.isFinite(sensorId) || sensorId <= 0) {
          console.error(
            `dropping malformed history row for receiver ${receiverId}: sensor=${plant?.sensor}`,
          );
          historyAccepted++;
          continue;
        }

        const displayMoisture = Number(plant?.moisture);
        const measuredMoisture = Number(plant?.measuredMoisture);
        const msv3Diagnostics = parseMsv3Diagnostics(plant?.raw, plant?.moistureScale);
        const temperatureCompensation = parseTemperatureCompensation(plant);

        const { error: historyError } = await supabase.rpc("msv2_store_sensor_reading", {
          p_receiver_id: receiverId,
          p_sensor_id: sensorId,
          p_wake: Number.isFinite(Number(plant?.wake)) ? Number(plant.wake) : null,
          // Keep `moisture` scientifically honest/backward compatible: it is the real
          // unsmoothed derived reading and remains the auto-calibration input. Old
          // receiver firmware has no measuredMoisture, so fall back without data loss.
          p_moisture: Number.isFinite(measuredMoisture)
            ? measuredMoisture
            : Number.isFinite(displayMoisture) ? displayMoisture : null,
          p_display_moisture: Number.isFinite(displayMoisture) ? displayMoisture : null,
          p_moisture_scale: Number.isInteger(Number(plant?.moistureScale)) && Number(plant?.moistureScale) > 0
            ? Number(plant.moistureScale)
            : 1,
          p_raw_moisture_khz: Number(plant?.moistureScale) === MSV4_MOISTURE_SCALE
            ? parseMsv4DieTempQuarterC(plant?.raw?.msv4)
            : Number.isFinite(Number(plant?.raw?.moistureKHz))
            ? Number(plant.raw?.moistureKHz)
            : null,
          p_raw_fdc_counts: Number.isFinite(Number(plant?.raw?.fdcCounts))
            ? Number(plant.raw?.fdcCounts)
            : null,
          p_battery_percent: Number.isFinite(Number(plant?.batteryPercent)) ? Number(plant.batteryPercent) : null,
          p_rssi: Number.isFinite(Number(plant?.rssi)) ? Number(plant.rssi) : null,
          p_age_ms: Number.isFinite(Number(plant?.ageMs)) ? Number(plant.ageMs) : null,
          p_observation_id: null,
          p_received_at: null,
          p_raw_battery_mv: Number.isFinite(Number(plant?.raw?.batteryMv)) ? Number(plant.raw?.batteryMv) : null,
          p_raw_charging: typeof plant?.raw?.charging === "boolean" ? plant.raw.charging : null,
          p_board_temp_quarter_c: msv3Diagnostics.boardTempQuarterC,
          p_bare_tank_fdc_counts: msv3Diagnostics.bareTankFdcCounts,
          p_tank_phase: msv3Diagnostics.tankPhase,
          p_temperature_compensated_log_ratio_ppm:
            temperatureCompensation.temperatureCompensatedLogRatioPpm,
          p_temperature_compensation_model_version:
            temperatureCompensation.temperatureCompensationModelVersion,
        });
        if (historyError) {
          console.error(`sensor history insert failed for sensor ${sensorId}: ${historyError.message}`);
          // Stop, do not skip. Everything from here on stays queued and is retried, which is the
          // only behaviour that keeps historyAccepted a prefix the receiver can safely act on.
          fellBackToRetry = true;
          break;
        }
        historyAccepted++;
      }
      if (fellBackToRetry) {
        console.error(
          `history fallback stopped early for receiver ${receiverId}: accepted ${historyAccepted} ` +
            `of ${historySelection.rows.length}; the remainder stays queued for retry`,
        );
      }
    }

    // MSV4 raw sweeps (migration 042). Best effort and last: the receiver resends its latest
    // sweep on every upload, so a failure here is retried by the next one, and it must never
    // change the history acknowledgement above.
    try {
      const sweepRows = selectRawSweepRows(snapshot, historyServerNowMs);
      if (sweepRows.length > 0) {
        const { error: sweepError } = await supabase.rpc("msv4_store_raw_sweeps", {
          p_receiver_id: receiverId,
          p_rows: sweepRows,
        });
        if (sweepError) console.error(`raw sweeps not stored for receiver ${receiverId}: ${sweepError.message}`);
      }
    } catch (sweepException) {
      console.error(`raw sweeps not stored for receiver ${receiverId}: ${String(sweepException)}`);
    }

    return jsonResponse({
      ok: true,
      acceptedConfigVersion: configVersion,
      plantCount,
      historyAccepted,
      serverTimeMs: Date.now(),
    });
  } catch (error) {
    const message = error instanceof Error ? error.message : String(error);
    return jsonResponse({ ok: false, error: message }, 500);
  }
});
