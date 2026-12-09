#!/usr/bin/env node
// What receiver-snapshot?autocal=1 answers for a receiver right now, for every sensor: the live
// msv2_read_sensor_hourly_moisture() result (migration 046) through the edge function's own
// slope.ts (MSV4, served since 2026-12-08; water-balance.ts printed alongside) or region.ts (everything else). Through the linked Supabase CLI, as
// region_live_check.mjs does; calling the RPC refreshes the trailing hours like a receiver's pull.
//
//   node cloud/scripts/water_balance_live_check.mjs MSV2088A3104A7AC [--rows-json DIR]
//
// --rows-json DIR writes each MSV4 sensor's served hourly rows to DIR/sensor<N>.json, for comparing
// with msv4_watering_model.py's cloud_hour_rows() from the raw cache (the SQL aggregation check).
import { execSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { deriveRegion, regionAutoCalRow } from "../supabase/functions/receiver-snapshot/region.ts";
import { balanceAutoCalRow } from "../supabase/functions/receiver-snapshot/water-balance.ts";
import { slopeAutoCalRow } from "../supabase/functions/receiver-snapshot/slope.ts";

const receiverId = process.argv[2] ?? "";
if (!/^[A-Za-z0-9_-]+$/.test(receiverId)) {
  console.error("usage: node cloud/scripts/water_balance_live_check.mjs <receiverId> [--rows-json DIR]");
  process.exit(2);
}
const rowsDirArg = process.argv.indexOf("--rows-json");
const rowsDir = rowsDirArg > 0 ? process.argv[rowsDirArg + 1] : null;
const workdir = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const started = Date.now();
const stdout = execSync(
  `supabase db query --linked --workdir "${workdir}" "select public.msv2_read_sensor_hourly_moisture('${receiverId}') as sensors;"`,
  { encoding: "utf8", maxBuffer: 256 * 1024 * 1024 },
);
const rows = JSON.parse(stdout.slice(stdout.indexOf("{"))).rows ?? [];
let sensors = rows[0]?.sensors ?? [];
if (typeof sensors === "string") sensors = JSON.parse(sensors);
console.log(`${sensors.length} sensors, ${Date.now() - started} ms for the query and the CLI`);
const nowMs = Date.now();
for (const raw of sensors) {
  if (raw.scale === 4 && Array.isArray(raw.balanceRows)) {
    const t0 = Date.now();
    const row = balanceAutoCalRow(raw, nowMs, true);
    const { waterings, ...rest } = row;
    console.log(`sensor ${raw.sensorId} (MSV4, water balance, previous model, ${raw.balanceRows.length} hours, ${Date.now() - t0} ms):`,
      JSON.stringify({ ...rest, waterings: waterings.length }));
    // What receiver-snapshot serves for MSV4 since 2026-12-08: the slope rule (slope.ts).
    console.log(`sensor ${raw.sensorId} (MSV4, SLOPE RULE, served):`, JSON.stringify(slopeAutoCalRow(raw, nowMs, true)));
    if (rowsDir) {
      mkdirSync(rowsDir, { recursive: true });
      writeFileSync(join(rowsDir, `sensor${raw.sensorId}.json`), JSON.stringify(raw.balanceRows));
    }
  } else {
    const region = deriveRegion(raw, nowMs);
    const row = regionAutoCalRow(region, false);
    console.log(`sensor ${raw.sensorId} (scale ${raw.scale}, region.ts):`, JSON.stringify(row));
  }
}
