// The cloud connection's timing, its settings from /cloud.json and what the last attempts did. The cloud task writes most
// of this; the web server and the display only read it.
#pragma once

#ifndef TREEBEARD_CLOUD_BOOTSTRAP_URL
#define TREEBEARD_CLOUD_BOOTSTRAP_URL "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/receiver-bootstrap"
#endif

const uint32_t CLOUD_BOOTSTRAP_FIRST_TRY_MS = 15000;
const uint32_t CLOUD_BOOTSTRAP_RETRY_MS = 300000;
const uint32_t CLOUD_SYNC_DEFAULT_SECONDS = 60;
// The production default before the 2026-08-23 latency fix. loadCloudConfig() always
// prefers a stored value over the compiled default, so lowering CLOUD_SYNC_DEFAULT_SECONDS
// alone would never reach a receiver that already persisted 300 to /cloud.json - see the
// one-time migration in loadCloudConfig().
const uint32_t CLOUD_SYNC_LEGACY_DEFAULT_SECONDS = 300;
const uint32_t CLOUD_SYNC_SOON_MS = 5000;
// Absolute floor between the start of one snapshot-upload TLS connection and the next,
// regardless of any backlog nudge below. This intentionally matches the minimum allowed
// by the syncIntervalSeconds clamp so a freshly-queued reading can be nudged forward but
// can never recreate the packet-triggered ~15-35s cadence measured to cause BLE/cloud
// task contention on shared core 0 (see docs/BLE_CLOUD_CONTENTION_FIX_2026-08-11.md).
const uint32_t CLOUD_MIN_UPLOAD_SPACING_MS = 60000;
const uint32_t CLOUD_FULL_SNAPSHOT_INTERVAL_MS = 600000;
// Every cloud operation uses the same TLS client and radio. Space auxiliary pulls away from
// one another so a timer collision cannot launch five handshakes in one cloud-task tick.
const uint32_t CLOUD_NETWORK_MIN_GAP_MS = 15000;
// 2026-08-23 hardening: live /device telemetry caught each failed snapshot-upload attempt
// costing real, unrecovered heap (observed 11-44KB per attempt, before/after readings taken
// around the actual POST call) rather than failing cleanly - a known ESP32 WiFiClientSecure/
// mbedTLS behavior when a TLS connection is attempted but never completes its handshake.
// Below this floor, skip the attempt entirely rather than risk losing more ground - the
// queue is untouched either way, only delayed.
//
// First deployed at 40960 (40KB); a live soak then showed "connection refused" failures at
// freeHeapNow values from 26KB up through 91KB, while successes were ALSO observed across
// that same 26-90KB range (e.g. one success at 90384 with largestFreeBlockBytes=31732,
// immediately followed by a failure at 91436 with an essentially identical largestBlock of
// 31732) - total free heap and largest-free-block do NOT cleanly separate success from
// failure here, so this is very likely not primarily a heap problem, despite the real
// per-attempt heap cost measured separately. Raising this blindly to "be safer" (tried:
// 122880) instead blocked 100% of attempts, because normal steady-state free heap on this
// receiver apparently never climbs that high - worse than the failures it was meant to
// prevent. Left at the original conservative floor pending real evidence of what actually
// distinguishes success from failure (see the sibling-function cleanup fix below for the
// current best lead: TCP/TLS session leakage from OTHER cloud calls, not this one's heap).
//
// 2026-08-26: this guard was only ever checked in runCloudSnapshotUploader(). Live /device
// telemetry caught a real crash (resetReason "panic/exception") with minFreeHeapEverBytes
// down to 7448 bytes on a build that already had the cloud-cleanup-v3 fix - cloudSyncTask()
// calls up to five blocking HTTPClient/WiFiClientSecure functions back-to-back in the same
// 1-second tick whenever their periodic timers land together (config pull and display pull
// share the same 30s interval, so this is routine, not rare). Once the guarded snapshot
// upload passes, the four unguarded calls after it (bootstrap, display settings, config
// pull's 12KB DynamicJsonDocument, auto-cal pull) could still each open a fresh TLS session
// and push heap the rest of the way to empty with nothing left to stop them. Now checked at
// the top of all five, so a low reading during the cascade halts the REST of that tick too,
// not just the first call.
const uint32_t CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES = 40960;
const uint32_t CLOUD_LOW_HEAP_RETRY_MS = 15000;
// Exponential backoff on CONSECUTIVE upload failures (any cause, not just low-heap skips) -
// the fixed 17s retry alone let five-plus failures in a row hammer a connection that was
// already failing, each one compounding the same heap pressure that caused it. Resets to 0
// on the next success. Capped well below cloudSyncIntervalSeconds's own ceiling so a bad
// patch backs off but still eventually retries on its own.
const uint32_t CLOUD_UPLOAD_BACKOFF_MAX_MS = 180000;
// 2026-10-14: every TLS connect failed for 6.7 h (03:05-10:00 PDT) while WiFi, DNS and the server
// were all healthy, with the largest internal free block pinned at 31,732 bytes, and only a reset
// cleared it (DisplayCenter/docs/RECEIVER_TLS_STALL_2026-10-14.md). After this long with no
// successful upload while WiFi has stayed connected, the receiver restarts itself; queued history
// survives (RTC staging + LittleFS journal). A boot caused by such a restart may not do it again
// until it has been up CLOUD_STALL_RESTART_SPACING_MS, so an internet outage costs at most one
// restart per spacing window, and that boot skips the startup chime.
const uint32_t CLOUD_STALL_RESTART_AFTER_MS = 30UL * 60UL * 1000UL;
const uint32_t CLOUD_STALL_RESTART_SPACING_MS = 6UL * 60UL * 60UL * 1000UL;
const uint32_t CLOUD_STALL_RESTART_MAGIC = 0x544C5352; // "TLSR"
// 2026-08-29: relaxed from 30000 (both) to cut Supabase Edge Function invocations - at 30s
// these two polls alone were ~5,760/day (~173,000/month) from a single receiver, ~38% of the
// free-tier 500,000/month invocation quota. A cloud-pushed config/display change now takes up
// to ~2 minutes to reach the receiver instead of ~30s - confirmed acceptable for how this
// feature is actually used (see chat log). If a future receiver relies on near-real-time
// cloud-pushed display updates, lower this back down rather than removing the tradeoff note.
const uint32_t CLOUD_CONFIG_PULL_INTERVAL_MS = 120000;
const uint32_t CLOUD_DISPLAY_PULL_INTERVAL_MS = 120000;
const uint32_t CLOUD_DISPLAY_FAILURE_BACKOFF_MAX_MS = 300000;
const uint32_t CLOUD_AUTOCAL_PULL_INTERVAL_MS = 600000; // 10 min - learned range/schedule changes slowly
const uint32_t CLOUD_AUTOCAL_RETRY_MS = 30000;

// Each network function owns a short-lived client. A retained client did avoid repeated
// allocator churn, but also retained tens of kilobytes of TLS state and caused live resets.
// Error-level ESP32-core logging later established the actual snapshot failure: the compact
// JSON String was allocated before mbedtls_ssl_setup(), which then returned
// MBEDTLS_ERR_SSL_ALLOC_FAILED. The uploader below now connects TLS before allocating that
// String; local ownership then releases the session at the end of the single paced request.
// See docs/RECEIVER_CLOUD_UPLOAD_CONNECTION_REFUSED_2026-08-31.md.
bool cloudEnabled = false;
char cloudUploadUrl[160] = "";
char cloudApiToken[80] = "";
uint32_t cloudSyncIntervalSeconds = CLOUD_SYNC_DEFAULT_SECONDS;
uint32_t nextCloudSyncMs = 0;
uint32_t nextCloudFullSnapshotMs = 0;
uint32_t nextCloudNetworkSlotMs = 0;
uint32_t cloudLastAttemptMs = 0;
uint32_t cloudLastSuccessMs = 0;
int cloudLastHttpStatus = 0;
char cloudLastError[96] = "";
uint32_t nextCloudConfigPullMs = 0;
uint32_t cloudConfigLastAttemptMs = 0;
uint32_t cloudConfigLastSuccessMs = 0;
int cloudConfigLastHttpStatus = 0;
char cloudConfigLastError[96] = "";
uint32_t nextCloudAutoCalPullMs = 0; // auto-calibration changes slowly - polled far less often than config
uint32_t nextCloudBootstrapMs = 0;
uint32_t cloudBootstrapLastAttemptMs = 0;
uint32_t cloudBootstrapLastSuccessMs = 0;
int cloudBootstrapLastHttpStatus = 0;
char cloudBootstrapLastError[96] = "";

uint32_t nextCloudDisplaySyncMs = 0;
uint32_t cloudDisplayLastAttemptMs = 0;
uint32_t cloudDisplayLastSuccessMs = 0;
int cloudDisplayLastHttpStatus = 0;
char cloudDisplayLastError[96] = "";
bool cloudDisplayApiReady = false;
uint16_t cloudDisplayConsecutiveFailures = 0;

uint32_t lastCloudUploadFreeHeapBeforeBytes = 0;
uint32_t lastCloudUploadFreeHeapAfterBytes = 0;
uint16_t cloudConsecutiveUploadFailures = 0;
// 2026-10-14: what the last failed upload TLS connect actually was, instead of one fixed string.
// NetworkClientSecure::lastError() after a failed connect(): 0 = DNS lookup failed (hostByName
// returns before start_ssl_client), -1 = socket/TCP connect failed, anything else is the mbedTLS
// code (-32512 = -0x7F00 = MBEDTLS_ERR_SSL_ALLOC_FAILED, the 2026-08-31 failure).
int cloudLastTlsErrorCode = 0;
uint32_t cloudLastTlsFailAtMs = 0;
uint32_t cloudLastTlsFailLargestBlockBytes = 0;
uint32_t cloudLastTlsFailFreeHeapBytes = 0;
uint32_t cloudTlsConnectFailuresThisBoot = 0;
// Set just before a stall restart (CLOUD_STALL_RESTART_AFTER_MS), consumed at the top of setup().
// RTC_NOINIT survives ESP.restart(); after a power loss the magic cannot match.
RTC_NOINIT_ATTR uint32_t rtcCloudStallRestartMagic;
bool bootWasCloudStallRestart = false;
// What the uploader last reported before that restart, so /cloud can say why it happened.
RTC_NOINIT_ATTR char rtcCloudStallError[sizeof(cloudLastError)];
char bootCloudStallError[sizeof(cloudLastError)] = "";

#if TREEBEARD_ENABLE_BLE
volatile bool cloudRadioExclusive = false;
// 2026-08-31 diagnostic, live-hardware investigation into intermittent snapshot-upload
// "connection refused" failures: cloudSyncTask runs at a deliberately LOWER FreeRTOS priority
// than bleScanTask (see CLOUD_SYNC_TASK_PRIORITY's own comment - intentional, so cloud work
// can never delay a BLE scan window) on the same core, and the BLE host/controller tasks
// underneath both of them run higher still. beginCloudRadioSlot() calls bleScan->stop() and
// waits a fixed 75ms before letting the cloud task proceed, on the assumption that's enough
// time for any in-flight scan to actually quiesce - these fields capture whether that
// assumption held on each real attempt, correlated against that attempt's upload outcome via
// /cloud's own lastAttemptMs, without changing any actual scheduling/timing behavior.
uint32_t lastRadioSlotAtMs = 0;
bool lastRadioSlotWasScanning = false;
bool lastRadioSlotStillScanningAfterSettle = false;
uint32_t lastRadioSlotStopCallMs = 0;
#endif
#if TREEBEARD_ENABLE_WIFI
TaskHandle_t cloudSyncTaskHandle = nullptr;
#endif
