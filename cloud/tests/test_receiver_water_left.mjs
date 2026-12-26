// Run with Node 24. Exercise the production request handler with a stubbed
// Supabase client. The legacy route still serves pre-upgrade receivers.
import { registerHooks } from "node:module";
import assert from "node:assert/strict";

let handler;
const calls = [];
const backend = {
  async rpc(name, args) {
    calls.push(name);
    assert.equal(args.p_receiver_id, "test-receiver");
    switch (name) {
      case "msv2_verify_receiver_api_token":
        return { data: args.p_api_token === "test-token" };
      case "msv2_read_receiver_calibration":
        return { data: [
          { sensorId: 13, scale: 4, airCdPf: 15.11, resetAt: 99 },
          { sensorId: 2, scale: 1, hours: [] },
        ] };
      case "msv2_read_sensor_hourly_moisture":
      case "msv2_read_latest_snapshots":
        return { data: [] };
      default:
        throw Error(name);
    }
  },
};
globalThis.Deno = {
  env: { get: () => "stub" },
  serve: callback => { handler = callback; },
};
globalThis.testBackend = backend;
const hooks = registerHooks({
  resolve(specifier, context, next) {
    if (specifier === "https://esm.sh/@supabase/supabase-js@2") {
      return { shortCircuit: true, url: "data:text/javascript,export const createClient=()=>globalThis.testBackend" };
    }
    return next(specifier, context);
  },
});
await import("../supabase/functions/receiver-snapshot/index.ts");
hooks.deregister();

async function request(extra, token = "test-token") {
  calls.length = 0;
  return handler(new Request("https://example.invalid/?receiverId=test-receiver&autocal=1" + extra,
    { headers: { authorization: "Bearer " + token } }));
}
const verify = "msv2_verify_receiver_api_token";
assert.equal((await request("&localWater=1", "invalid")).status, 401);
assert.deepEqual(calls, [verify]);
const local = await (await request("&localWater=1")).json();
assert.deepEqual(calls, [verify, "msv2_read_receiver_calibration"]);
assert.equal(local.localWater, true);
assert.equal(local.sensors.length, 2);
assert.deepEqual(local.sensors[0], { sensorId: 13, airCdPf: 15.11, resetAt: 99 });
assert.equal(local.sensors[1].sensorId, 2);
assert.equal(local.sensors[1].ready, false);
const legacy = await (await request("")).json();
assert.equal(legacy.ok, true);
assert.deepEqual(calls, [verify, "msv2_read_sensor_hourly_moisture", "msv2_read_latest_snapshots"]);
console.log("PASS local MSV4 calibration, legacy autocal, authentication and snapshot ownership");
