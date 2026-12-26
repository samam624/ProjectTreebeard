// Probes running MSV3 bring-up firmware on a bench: heard and listed on the Bench page, never a plant's record.
#pragma once

// ---- Bench probes: MSV3 bring-up firmware, deliberately a DIFFERENT magic ----
//
// MSV3_Probe_Bringup_Test.ino advertises "MSV3" instead of "MSV2" so that a production receiver
// drops its packets before it ever looks at sensorId. That is a SAFETY PROPERTY, not an
// oversight: a bench probe sitting in air next to a running receiver must never be able to
// contribute a fabricated reading to a real plant's history or to the cloud.
//
// The Bench page opts back in to seeing those packets, and it does so through a SEPARATE parse
// path (parseBenchAdvertisement) writing a SEPARATE array (benchProbes). That path must never
// touch sensors[], the history staging buffer, the durable outbox, or the cloud snapshot. If a
// future change makes a bench packet reach any of those, the safety property above is gone.
const uint8_t MSV3_BENCH_MAGIC[] = { 'M', 'S', 'V', '3' };
// Bench firmware before the 2026-09-21 widening sent 17 bytes and no format version. Both
// lengths are accepted so an older bring-up image still appears on the page, with the v1-only
// fields (mux code, FDC status) shown as unavailable rather than decoded from absent bytes.
const size_t MSV3_BENCH_PACKET_MIN_LEN = 17;
const size_t MSV3_BENCH_PACKET_V1_LEN = 23;
// Byte [19] in the bench layout. Production sends the low byte of an always-zero legacy field at
// this offset, so any nonzero value here is unambiguous evidence of versioned bench firmware.
// See the bench packet ABI comment above bleStartAdv() in MSV3_Probe_Bringup_Test.ino -- keyed
// on this version exactly so a reused byte can never be decoded against the wrong build, which
// is the mistake CLAUDE.md records being made four times during the DFU work.
const uint8_t MSV3_BENCH_FORMAT_VERSION_1 = 1;
#define BENCH_ADV_FLAG_CHARGING        (1U << 0)
#define BENCH_ADV_FLAG_BOARD_TEMP_OK   (1U << 2)
#define BENCH_ADV_FLAG_OTA_POWER_OK    (1U << 4)
#define BENCH_ADV_FLAG_READING_INVALID (1U << 5)
#define BENCH_ADV_FLAG_LIVE_MODE       (1U << 7)
// Five fits the page's list area at a readable row height. A bench rarely has more than two or
// three probes on it at once; the slot table evicts the stalest entry rather than growing.
const uint8_t BENCH_SLOT_COUNT = 5;
const uint32_t BENCH_STALE_MS = 15000;

// ---- Bench probe table -------------------------------------------------------------------
//
// Written by parseBenchAdvertisement() on the BLE scan task, read by the Bench page on
// loopTask. Same one-record-under-one-short-lock discipline as sensors[], and for the same
// reason: a half-updated row would render a count from one packet beside a wake counter from
// another and look exactly like a real measurement discontinuity.
//
// Kept entirely separate from sensors[] by design - see MSV3_BENCH_MAGIC's comment.
struct BenchProbe
{
  bool seen;
  uint8_t sensorId;          // 99 on an untargeted bring-up build, the fleet id on a targeted one
  uint32_t wake;
  uint32_t fdcCounts;
  bool readingValid;         // false = the probe advertised a placeholder, not a measurement
  uint16_t batteryMv;
  bool charging;
  bool otaPowerOk;
  bool liveMode;             // probe is in `bench on`, refreshing ~4x/s
  bool boardTempValid;
  int16_t boardTempQuarterC;
  uint8_t formatVersion;     // 0 = pre-versioning bench firmware; mux/status below are absent
  uint8_t muxCode;
  uint16_t fdcStatus;
  int rssi;
  uint32_t lastSeenMs;
  uint32_t received;
};
BenchProbe benchProbes[BENCH_SLOT_COUNT];
portMUX_TYPE benchMux = portMUX_INITIALIZER_UNLOCKED;
// Set by the BLE task when any bench row changes. The /bench web page polls rather than
// subscribing, so nothing in firmware consumes this today; it is kept because it is the natural
// hook for a future push/SSE endpoint and costs one byte.
volatile bool benchDataDirty = false;
// True on the BLE scan task while ble_scan_flush::deliverStoredResults() re-reports the scan's stored
// devices. 2026-12-11 review: every bench probe heard in a scan was delivered again at its end, which
// counted one packet twice and stamped lastSeenMs up to a scan length after the probe went quiet.
// Only that pass is filtered: a probe repeating an unchanged payload live is still a live probe.
volatile bool bleRedeliveringStoredResults = false;

// ---- Bench probe data helpers -------------------------------------------------------------
//
// The Bench view itself is a WEB page served from this receiver (/bench), not a screen on the
// display. Only the data path and the command beacon live in firmware; the rendering, the
// selection and the demo baseline are all the browser's job. See
// DisplayCenter/docs/BENCH_PAGE_AND_COMMAND_BEACON_2026-09-21.md.

// One short lock, one whole-array copy. Rendering and JSON both happen outside it, for the same
// reason copySensorReading() exists: never hold a spinlock across slow work.
void benchSnapshotAll(BenchProbe* out)
{
  portENTER_CRITICAL(&benchMux);
  memcpy(out, benchProbes, sizeof(BenchProbe) * BENCH_SLOT_COUNT);
  portEXIT_CRITICAL(&benchMux);
}

bool benchSlotIsFresh(const BenchProbe& probe, uint32_t nowMs)
{
  return probe.seen && (nowMs - probe.lastSeenMs) < BENCH_STALE_MS;
}

#if TREEBEARD_ENABLE_BLE
// Decodes a bring-up ("MSV3" magic) advertisement into benchProbes[] and NOTHING ELSE.
//
// Read MSV3_BENCH_MAGIC's comment before changing this. The one hard rule: this function must
// never write sensors[], enqueue history, touch the durable outbox, or mark sensorDataDirty. A
// bench probe is a board on a desk, frequently in air, often mid-experiment; its numbers are
// real measurements of nothing in particular and must never become a plant's record.
//
// Runs on the BLE scan task. `buffer`/`len` have already been checked for company ID and a
// length of at least 12 by the caller.
void parseBenchAdvertisement(const uint8_t* buffer, size_t len, int packetRssi)
{
  if (len < MSV3_BENCH_PACKET_MIN_LEN)
  {
    return;
  }

  const uint8_t sensorId = buffer[6];
  const uint32_t wake = ((uint32_t)buffer[7]) |
                        ((uint32_t)buffer[8] << 8) |
                        ((uint32_t)buffer[9] << 16);
  const uint32_t fdcCounts = ((uint32_t)buffer[10]) | ((uint32_t)buffer[11] << 8) |
                             ((uint32_t)buffer[12] << 16) | ((uint32_t)buffer[13] << 24);
  const uint16_t batteryMv = buffer[14] | (buffer[15] << 8);
  const uint8_t flags = buffer[16];

  // Everything below byte 17 exists only in versioned bench firmware. Gate on the version byte
  // rather than on length alone: length says the bytes are present, version says what they mean.
  uint8_t formatVersion = 0;
  uint8_t muxCode = 0;
  uint16_t fdcStatus = 0;
  bool boardTempValid = false;
  int16_t boardTempQuarterC = 0;
  if (len >= MSV3_BENCH_PACKET_V1_LEN)
  {
    const int16_t tempField = (int16_t)(buffer[17] | (buffer[18] << 8));
    // Independent range check, not just trust of the probe's own validity bit - the same
    // defence the production path applies to this identical field.
    boardTempValid = (flags & BENCH_ADV_FLAG_BOARD_TEMP_OK) != 0 &&
                     tempField >= -160 && tempField <= 340;
    if (boardTempValid)
    {
      boardTempQuarterC = tempField;
    }
    if (buffer[19] >= MSV3_BENCH_FORMAT_VERSION_1)
    {
      formatVersion = buffer[19];
      muxCode = buffer[20] & 0x03;
      fdcStatus = buffer[21] | (buffer[22] << 8);
    }
  }

  const uint32_t receivedAtMs = millis();

  portENTER_CRITICAL(&benchMux);
  // Slot lookup: existing id, then any free slot, then evict the stalest. Five slots scanned
  // three times is cheaper than keeping a sorted structure, and this runs once per packet.
  int8_t slot = -1;
  for (uint8_t i = 0; i < BENCH_SLOT_COUNT; i++)
  {
    if (benchProbes[i].seen && benchProbes[i].sensorId == sensorId)
    {
      slot = (int8_t)i;
      break;
    }
  }
  if (slot < 0)
  {
    for (uint8_t i = 0; i < BENCH_SLOT_COUNT; i++)
    {
      if (!benchProbes[i].seen)
      {
        slot = (int8_t)i;
        break;
      }
    }
  }
  if (slot < 0)
  {
    uint32_t oldestSeenMs = benchProbes[0].lastSeenMs;
    slot = 0;
    for (uint8_t i = 1; i < BENCH_SLOT_COUNT; i++)
    {
      if ((int32_t)(benchProbes[i].lastSeenMs - oldestSeenMs) < 0)
      {
        oldestSeenMs = benchProbes[i].lastSeenMs;
        slot = (int8_t)i;
      }
    }
  }

  BenchProbe& probe = benchProbes[slot];
  if (bleRedeliveringStoredResults && probe.seen && probe.sensorId == sensorId && probe.wake == wake &&
      probe.fdcCounts == fdcCounts && probe.batteryMv == batteryMv && probe.fdcStatus == fdcStatus)
  {
    // The end-of-scan re-report of a packet already counted (see bleRedeliveringStoredResults).
    portEXIT_CRITICAL(&benchMux);
    return;
  }
  if (probe.seen && probe.sensorId != sensorId)
  {
    // A recycled slot must not inherit the evicted probe's packet count.
    probe.received = 0;
  }
  probe.seen = true;
  probe.sensorId = sensorId;
  probe.wake = wake;
  probe.fdcCounts = fdcCounts;
  probe.readingValid = (flags & BENCH_ADV_FLAG_READING_INVALID) == 0;
  probe.batteryMv = batteryMv;
  probe.charging = (flags & BENCH_ADV_FLAG_CHARGING) != 0;
  probe.otaPowerOk = (flags & BENCH_ADV_FLAG_OTA_POWER_OK) != 0;
  probe.liveMode = (flags & BENCH_ADV_FLAG_LIVE_MODE) != 0;
  probe.boardTempValid = boardTempValid;
  probe.boardTempQuarterC = boardTempQuarterC;
  probe.formatVersion = formatVersion;
  probe.muxCode = muxCode;
  probe.fdcStatus = fdcStatus;
  probe.rssi = packetRssi;
  probe.lastSeenMs = receivedAtMs;
  probe.received++;
  portEXIT_CRITICAL(&benchMux);

  // Deliberately NOT sensorDataDirty. That flag drives the dashboard's render gate and the
  // cloud snapshot; bench traffic must move neither.
  benchDataDirty = true;
}
#endif

// Serialises benchProbes[] for GET /bench-data.
//
// Raw observables only. No calibration, no moisture mapping, no smoothing - this is a bench
// instrument readout, and every transform this receiver applies to real plant data exists for
// plants in soil, not for a board held in someone's hand. The browser does the presentation
// (grouping digits, the demo baseline/delta, age formatting).
String benchDataJson()
{
  const uint32_t nowMs = millis();
  BenchProbe snapshot[BENCH_SLOT_COUNT];
  benchSnapshotAll(snapshot);

  StaticJsonDocument<1536> doc;
  doc["ok"] = true;
  doc["nowMs"] = nowMs;
  doc["staleMs"] = BENCH_STALE_MS;
  doc["identifyBroadcasting"] = benchCommandAdvertising;
  JsonArray probes = doc.createNestedArray("probes");
  for (uint8_t i = 0; i < BENCH_SLOT_COUNT; i++)
  {
    if (!snapshot[i].seen)
    {
      continue;
    }
    JsonObject probe = probes.createNestedObject();
    probe["sensorId"] = snapshot[i].sensorId;
    probe["wake"] = snapshot[i].wake;
    // readingValid false means the probe advertised a placeholder, not a measurement (an OTA
    // discovery window, or a failed FDC read). The count is omitted entirely rather than sent as
    // 0, so the page cannot render a fabricated reading even by accident.
    probe["readingValid"] = snapshot[i].readingValid;
    if (snapshot[i].readingValid)
    {
      probe["fdcCounts"] = snapshot[i].fdcCounts;
    }
    probe["batteryMv"] = snapshot[i].batteryMv;
    probe["charging"] = snapshot[i].charging;
    probe["otaPowerOk"] = snapshot[i].otaPowerOk;
    probe["liveMode"] = snapshot[i].liveMode;
    probe["fresh"] = benchSlotIsFresh(snapshot[i], nowMs);
    if (snapshot[i].boardTempValid)
    {
      probe["boardTempC"] = snapshot[i].boardTempQuarterC / 4.0f;
    }
    // Absent, not zero, on pre-versioning bring-up firmware: those builds never wrote these
    // bytes. Gated on the format version, not on packet length.
    probe["formatVersion"] = snapshot[i].formatVersion;
    if (snapshot[i].formatVersion >= MSV3_BENCH_FORMAT_VERSION_1)
    {
      probe["muxCode"] = snapshot[i].muxCode;
      probe["fdcStatus"] = snapshot[i].fdcStatus;
    }
    probe["rssi"] = snapshot[i].rssi;
    probe["ageMs"] = nowMs - snapshot[i].lastSeenMs;
    probe["received"] = snapshot[i].received;
  }

  String out;
  serializeJson(doc, out);
  return out;
}
