// Every reading heard, kept until the cloud has it: a ring in memory that survives a restart, spilling to flash when the
// upload stays away.
#pragma once

// BLE callbacks only touch this RAM ingress ring. A checksum-protected RTC mirror preserves
// it across receiver crashes/resets; cloudSyncTask coalesces many observations into one
// LittleFS transaction instead of synchronously programming flash for every probe wake.
// Sixty-four slots cover well over two minutes at the measured five-sensor ingress rate.
const size_t HISTORY_STAGING_CAPACITY = 64;
const size_t HISTORY_JOURNAL_WRITE_BATCH_SIZE = 32;
// Healthy uploads read directly from the RTC-backed ring, so normal operation performs no
// journal writes at all. These are outage-only spillover limits: commit before the ring fills
// or after two minutes without successful acknowledgement. This removes the measured 29-240ms
// periodic flash pause while still retaining a large, power-safe LittleFS backlog in an outage.
const size_t HISTORY_JOURNAL_FLUSH_RECORDS = 56;
const size_t HISTORY_JOURNAL_EMERGENCY_RECORDS = 60;
const uint32_t HISTORY_JOURNAL_MAX_STAGING_MS = 120000;
const uint32_t HISTORY_FLASH_DISPLAY_QUIET_MS = 100;
const uint32_t HISTORY_FLASH_QUIET_WAIT_MAX_MS = 15000;
const size_t HISTORY_QUEUE_CAPACITY = 8192;
// The backend accepts at most 128 rows. Ninety-six drains the measured ~24-row/minute bench
// load with 4x headroom while retaining stack margin in the 16KB cloud task. Compact uploads
// are streamed a row at a time after TLS connects, so this no longer creates a 30-40KB String.
const size_t HISTORY_UPLOAD_BATCH_SIZE = 96;
// Worst-case MSV3 row now includes the separate temperature-compensated shadow channel.
// The streaming encoder reuses one 480-byte allocation for every row.
const size_t HISTORY_JSON_BYTES_PER_ROW = 480;
const char HISTORY_JOURNAL_PATH[] = "/history-outbox-v1.bin";
const char HISTORY_JOURNAL_COMPACT_PATH[] = "/history-outbox-v1.compact";
const char HISTORY_STATE_A_PATH[] = "/history-outbox-v1-state-a.bin";
const char HISTORY_STATE_B_PATH[] = "/history-outbox-v1-state-b.bin";
const uint32_t HISTORY_JOURNAL_COMPACT_HEAD_BYTES = 65536;
// Deliberately not 30s: config/display pulls also run every 30s, and matching retry
// periods phase-locked a failed history connection directly behind another TLS call.
const uint32_t HISTORY_UPLOAD_RETRY_MS = 17000;

// Immutable copy of one unique probe wake as received by BLE. The live sensors[] array
// remains the latest-value cache used by the display; this separate queue prevents each
// new wake from overwriting history before the next cloud snapshot. capturedMs is turned
// into queuedAgeMs at upload time, allowing the Edge Function to reconstruct the actual
// observation timestamp instead of assigning every row in a batch the same server time.
struct PendingHistoryReading
{
  // Stored with the row (rather than read from the current boot) so an observation keeps
  // the same idempotency key after a reset and can safely be uploaded again.
  uint32_t bootId = 0;
  uint32_t sequence = 0;
  uint32_t capturedMs = 0;
  uint64_t observedAtMs = 0;
  uint32_t wake = 0;
  uint32_t rawFdcCounts = 0;
  uint16_t moisture = 0;
  uint16_t measuredMoisture = 0;
  uint16_t rawMoistureKHz = 0;
  // Raw battery voltage/charging-state as sent by the probe, alongside the receiver's own
  // presentation percent above - lets the History chart re-derive/re-tune battery smoothing
  // from the original signal instead of only ever seeing what the receiver's filter baked in
  // at ingest time. Only meaningful when hasRaw is true, same as rawMoistureKHz/rawFdcCounts.
  uint16_t rawBatteryMv = 0;
  bool rawCharging = false;
  int16_t rssi = 0;
  uint8_t sensorId = 0;
  uint8_t moistureScale = MSV2_MOISTURE_SCALE_VERSION;
  uint8_t batteryPercent = BATTERY_UNKNOWN;
  bool hasRaw = false;
  bool wideRaw = false;
  // Same meaning/validity convention as SensorReading's fields of the same name - see there.
  bool hasMsv3Diagnostics = false;
  bool boardTempValid = false;
  int16_t rawBoardTempQuarterC = 0;
  bool bareTankValid = false;
  uint32_t rawBareTankFdcCounts = 0;
  uint8_t tankPhase = 0;
};

// Fixed-version envelope around each append. A checksum lets startup discard only a torn
// power-loss tail instead of treating the whole journal as corrupt. The state is separate
// and double-buffered; losing the newest head update can only replay already-accepted rows,
// which the cloud observation-id uniqueness constraint handles idempotently.
struct HistoryJournalRecord
{
  uint32_t magic = 0;
  uint16_t version = 0;
  uint16_t payloadSize = 0;
  PendingHistoryReading reading;
  uint32_t checksum = 0;
};

struct HistoryJournalState
{
  uint32_t magic = 0;
  uint16_t version = 0;
  uint16_t size = 0;
  uint32_t generation = 0;
  uint32_t headOffset = 0;
  uint32_t dropped = 0;
  uint32_t highWaterMark = 0;
  uint32_t checksum = 0;
};

// RTC slow memory survives watchdog/panic/software resets without touching flash. It closes
// the durability gap introduced by batching LittleFS writes: a crash between commits restores
// the exact ingress ring on the next boot. A cold power loss still relies on the last journal
// commit, as expected for memory that has no independent power source.
struct RtcHistoryStaging
{
  uint32_t magic = 0;
  uint16_t version = 0;
  uint16_t size = 0;
  uint8_t head = 0;
  uint8_t count = 0;
  uint16_t reserved = 0;
  PendingHistoryReading readings[HISTORY_STAGING_CAPACITY];
  uint32_t checksum = 0;
};

uint32_t historyChecksum(const void* data, size_t length);
bool validHistoryJournalRecord(const HistoryJournalRecord& record);
bool validHistoryJournalState(const HistoryJournalState& state);
bool readHistoryJournalState(const char* path, HistoryJournalState& state);
bool persistHistoryJournalState();
bool rewriteHistoryJournalValidRecords(uint32_t oldHeadOffset, uint32_t expectedValidRecords,
                                       uint32_t& newHeadOffset);
bool enqueueHistoryReading(uint8_t sensorId, const SensorReading& reading);
size_t copyHistoryUploadBatch(PendingHistoryReading* destination, size_t capacity);
size_t acknowledgeHistoryUploadBatch(const PendingHistoryReading* uploaded, size_t count);
bool initializeHistoryJournal();
bool restoreHistoryStagingFromRtc();
void checkpointHistoryStagingToRtcLocked();
void serviceHistoryJournal();
bool compactHistoryJournal();

PendingHistoryReading pendingHistory[HISTORY_STAGING_CAPACITY];
uint8_t pendingHistoryHead = 0;
uint8_t pendingHistoryCount = 0;
uint32_t pendingHistoryOldestStagedAtMs = 0;
RTC_NOINIT_ATTR RtcHistoryStaging rtcHistoryStaging;
size_t durableHistoryCount = 0;
uint32_t historyJournalHeadOffset = 0;
uint32_t historyJournalValidBytes = 0;
uint32_t historyJournalStateGeneration = 0;
bool historyJournalReady = false;
uint32_t historyJournalStorageErrors = 0;
// Latest outage-spill journal cost. Healthy uploads bypass LittleFS and acknowledge the
// RTC-backed ring directly, so these values should remain unchanged during ordinary online
// operation; they expose the rarer flash cost when WiFi/backend downtime forces spillover.
uint32_t lastJournalWriteAtMs = 0;
uint32_t lastJournalWriteDurationMs = 0;
uint32_t lastJournalWriteRecords = 0;
uint32_t lastJournalCompactDurationMs = 0;
bool lastJournalCompactedThisWrite = false;
uint32_t pendingHistorySequence = 0;
uint32_t pendingHistoryDropped = 0;
uint32_t pendingHistoryHighWaterMark = 0;
uint32_t historyQueueBootId = 0;
uint64_t cloudTimeAnchorEpochMs = 0;
uint32_t cloudTimeAnchorMillis = 0;

portMUX_TYPE historyQueueMux = portMUX_INITIALIZER_UNLOCKED;

#if TREEBEARD_ENABLE_DISPLAY
// Defined with the rest of the touch/display state below. Journal commits avoid an active
// touch acquisition and the short post-render SPI settling window whenever capacity permits.
extern volatile bool touchAcquisitionPending;
extern volatile uint32_t lastDisplaySpiActivityMs;
#endif

static_assert(HISTORY_UPLOAD_BATCH_SIZE <= HISTORY_QUEUE_CAPACITY,
              "history upload batch must fit inside the receiver queue");
static_assert(sizeof(PendingHistoryReading) * HISTORY_UPLOAD_BATCH_SIZE <= 8192,
              "history upload batch must leave margin on the cloud task stack");
static_assert(HISTORY_JOURNAL_WRITE_BATCH_SIZE <= HISTORY_STAGING_CAPACITY,
              "journal write batch must fit inside the staging ring");
static_assert(sizeof(RtcHistoryStaging) <= 6144,
              "RTC history staging must leave room for reset checkpoints");

const uint32_t HISTORY_RECORD_MAGIC = 0x31545348UL; // "HST1" little-endian
const uint32_t HISTORY_STATE_MAGIC = 0x31535348UL;  // "HSS1" little-endian
const uint32_t HISTORY_RTC_MAGIC = 0x31525448UL;    // "HTR1" little-endian
const uint16_t HISTORY_JOURNAL_VERSION = 1;

uint32_t historyChecksum(const void* data, size_t length)
{
  // FNV-1a is compact and sufficient here: this is torn-write/corruption detection, not
  // authentication. Authentication remains the receiver bearer token over TLS.
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < length; i++)
  {
    hash ^= bytes[i];
    hash *= 16777619UL;
  }
  return hash;
}

void checkpointHistoryStagingToRtcLocked()
{
  // checksum is written last. If a reset interrupts this copy, restore rejects the partial
  // mirror instead of replaying a mixture of old and new ring state.
  rtcHistoryStaging.magic = HISTORY_RTC_MAGIC;
  rtcHistoryStaging.version = HISTORY_JOURNAL_VERSION;
  rtcHistoryStaging.size = sizeof(RtcHistoryStaging);
  rtcHistoryStaging.head = pendingHistoryHead;
  rtcHistoryStaging.count = pendingHistoryCount;
  rtcHistoryStaging.reserved = 0;
  for (size_t i = 0; i < HISTORY_STAGING_CAPACITY; i++)
  {
    rtcHistoryStaging.readings[i] = pendingHistory[i];
  }
  rtcHistoryStaging.checksum = historyChecksum(
      &rtcHistoryStaging, offsetof(RtcHistoryStaging, checksum));
}

bool restoreHistoryStagingFromRtc()
{
  const bool valid = rtcHistoryStaging.magic == HISTORY_RTC_MAGIC &&
                     rtcHistoryStaging.version == HISTORY_JOURNAL_VERSION &&
                     rtcHistoryStaging.size == sizeof(RtcHistoryStaging) &&
                     rtcHistoryStaging.head < HISTORY_STAGING_CAPACITY &&
                     rtcHistoryStaging.count <= HISTORY_STAGING_CAPACITY &&
                     rtcHistoryStaging.checksum == historyChecksum(
                         &rtcHistoryStaging, offsetof(RtcHistoryStaging, checksum));

  portENTER_CRITICAL(&historyQueueMux);
  pendingHistoryHead = 0;
  pendingHistoryCount = 0;
  memset(pendingHistory, 0, sizeof(pendingHistory));
  if (valid)
  {
    pendingHistoryHead = rtcHistoryStaging.head;
    pendingHistoryCount = rtcHistoryStaging.count;
    for (size_t i = 0; i < HISTORY_STAGING_CAPACITY; i++)
    {
      pendingHistory[i] = rtcHistoryStaging.readings[i];
    }
    // capturedMs belongs to the previous boot's millis() epoch. Start a fresh spill timer
    // instead of interpreting that timestamp against this boot and forcing an immediate
    // flash commit during startup.
    pendingHistoryOldestStagedAtMs = pendingHistoryCount > 0 ? millis() : 0;
  }
  else
  {
    memset(&rtcHistoryStaging, 0, sizeof(rtcHistoryStaging));
    pendingHistoryOldestStagedAtMs = 0;
  }
  checkpointHistoryStagingToRtcLocked();
  portEXIT_CRITICAL(&historyQueueMux);

  if (valid && pendingHistoryCount > 0)
  {
    Serial.print("[Treebeard history] restored RTC-staged rows=");
    Serial.println(pendingHistoryCount);
  }
  return valid;
}

bool validHistoryJournalRecord(const HistoryJournalRecord& record)
{
  return record.magic == HISTORY_RECORD_MAGIC &&
         record.version == HISTORY_JOURNAL_VERSION &&
         record.payloadSize == sizeof(PendingHistoryReading) &&
         record.checksum == historyChecksum(&record, offsetof(HistoryJournalRecord, checksum));
}

bool validHistoryJournalState(const HistoryJournalState& state)
{
  return state.magic == HISTORY_STATE_MAGIC &&
         state.version == HISTORY_JOURNAL_VERSION &&
         state.size == sizeof(HistoryJournalState) &&
         state.checksum == historyChecksum(&state, offsetof(HistoryJournalState, checksum));
}

bool readHistoryJournalState(const char* path, HistoryJournalState& state)
{
  File file = LittleFS.open(path, FILE_READ);
  if (!file)
  {
    return false;
  }
  const bool complete = file.read(reinterpret_cast<uint8_t*>(&state), sizeof(state)) == sizeof(state);
  file.close();
  return complete && validHistoryJournalState(state);
}

bool persistHistoryJournalState()
{
  HistoryJournalState state = {};
  state.magic = HISTORY_STATE_MAGIC;
  state.version = HISTORY_JOURNAL_VERSION;
  state.size = sizeof(state);
  state.generation = historyJournalStateGeneration + 1;
  portENTER_CRITICAL(&historyQueueMux);
  state.headOffset = historyJournalHeadOffset;
  state.dropped = pendingHistoryDropped;
  state.highWaterMark = pendingHistoryHighWaterMark;
  portEXIT_CRITICAL(&historyQueueMux);
  state.checksum = historyChecksum(&state, offsetof(HistoryJournalState, checksum));

  const char* path = (state.generation & 1U) != 0 ? HISTORY_STATE_A_PATH : HISTORY_STATE_B_PATH;
  File file = LittleFS.open(path, FILE_WRITE);
  if (!file)
  {
    historyJournalStorageErrors++;
    return false;
  }
  const bool complete = file.write(reinterpret_cast<const uint8_t*>(&state), sizeof(state)) == sizeof(state);
  file.flush();
  file.close();
  if (!complete)
  {
    historyJournalStorageErrors++;
    return false;
  }

  HistoryJournalState verified = {};
  if (!readHistoryJournalState(path, verified) || verified.generation != state.generation)
  {
    historyJournalStorageErrors++;
    return false;
  }
  historyJournalStateGeneration = state.generation;
  return true;
}

// 2026-12-11 review: recovery used to keep only the records BEFORE the first bad one and truncate
// the file there, so one corrupt record in the middle threw away every good row after it. Records
// are fixed-size and self-checking (magic, version, payload size, checksum), so each one stands on
// its own: this copies every valid record, in order, into a temp file and renames it over the
// journal. oldHeadOffset is the recovered head in the ORIGINAL file; newHeadOffset is where the same
// position lands once the bad records are gone (valid records before the old head stay sent).
// This only writes HISTORY_JOURNAL_COMPACT_PATH; the caller renames it into place. A read error
// leaves the journal exactly as it is: nothing is discarded on an I/O failure.
bool rewriteHistoryJournalValidRecords(uint32_t oldHeadOffset, uint32_t expectedValidRecords,
                                       uint32_t& newHeadOffset)
{
  newHeadOffset = 0;
  File source = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_READ);
  if (!source)
  {
    return false;
  }
  File compact = LittleFS.open(HISTORY_JOURNAL_COMPACT_PATH, FILE_WRITE);
  if (!compact)
  {
    source.close();
    return false;
  }

  const uint32_t slotCount = (uint32_t)source.size() / sizeof(HistoryJournalRecord);
  HistoryJournalRecord record = {};
  uint32_t kept = 0;
  uint32_t keptBeforeHead = 0;
  bool ok = true;
  for (uint32_t i = 0; i < slotCount; i++)
  {
    if (source.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) != sizeof(record))
    {
      ok = false;
      break;
    }
    if (!validHistoryJournalRecord(record))
    {
      continue;
    }
    if (compact.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) != sizeof(record))
    {
      ok = false;
      break;
    }
    if (i * sizeof(HistoryJournalRecord) < oldHeadOffset)
    {
      keptBeforeHead++;
    }
    kept++;
  }
  source.close();
  compact.flush();
  compact.close();
  if (!ok || kept != expectedValidRecords)
  {
    LittleFS.remove(HISTORY_JOURNAL_COMPACT_PATH);
    return false;
  }
  newHeadOffset = keptBeforeHead * sizeof(HistoryJournalRecord);
  return true;  // the caller persists the new head, then renames (see initializeHistoryJournal)
}

bool initializeHistoryJournal()
{
  historyJournalReady = false;

  HistoryJournalState stateA = {};
  HistoryJournalState stateB = {};
  const bool hasA = readHistoryJournalState(HISTORY_STATE_A_PATH, stateA);
  const bool hasB = readHistoryJournalState(HISTORY_STATE_B_PATH, stateB);
  HistoryJournalState recoveredState = {};
  if (hasA && (!hasB || (int32_t)(stateA.generation - stateB.generation) > 0))
  {
    recoveredState = stateA;
  }
  else if (hasB)
  {
    recoveredState = stateB;
  }

  if (!LittleFS.exists(HISTORY_JOURNAL_PATH))
  {
    File created = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_WRITE);
    if (!created)
    {
      historyJournalStorageErrors++;
      return false;
    }
    created.close();
  }

  File file = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_READ);
  if (!file)
  {
    historyJournalStorageErrors++;
    return false;
  }
  const uint32_t fileBytes = (uint32_t)file.size();
  const uint32_t slotCount = fileBytes / sizeof(HistoryJournalRecord);
  const uint32_t tailBytes = fileBytes - slotCount * sizeof(HistoryJournalRecord);
  uint32_t validRecords = 0;
  uint32_t invalidRecords = 0;
  bool readError = false;
  HistoryJournalRecord record = {};
  for (uint32_t i = 0; i < slotCount; i++)
  {
    if (file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) != sizeof(record))
    {
      readError = true;
      break;
    }
    if (validHistoryJournalRecord(record))
    {
      validRecords++;
    }
    else
    {
      invalidRecords++;
    }
  }
  file.close();
  if (readError)
  {
    // Not evidence of corruption: leave every byte in place and try again later
    // (serviceHistoryJournal re-runs this while historyJournalReady is false).
    Serial.println("[Treebeard history] journal read failed; left untouched");
    historyJournalStorageErrors++;
    return false;
  }

  historyJournalStateGeneration = (hasA || hasB) ? recoveredState.generation : 0;
  portENTER_CRITICAL(&historyQueueMux);
  pendingHistoryDropped = (hasA || hasB) ? recoveredState.dropped : pendingHistoryDropped;
  portEXIT_CRITICAL(&historyQueueMux);
  uint32_t recoveredHead = (hasA || hasB) ? recoveredState.headOffset : 0;
  if (recoveredHead > slotCount * sizeof(HistoryJournalRecord) || recoveredHead % sizeof(HistoryJournalRecord) != 0)
  {
    // Replaying from zero is lossless and safe because observation ids are idempotent.
    recoveredHead = 0;
  }
  if (invalidRecords > 0 || tailBytes > 0)
  {
    Serial.print("[Treebeard history] dropping bad journal records=");
    Serial.print(invalidRecords);
    Serial.print(" tailBytes=");
    Serial.print(tailBytes);
    Serial.print(" keeping=");
    Serial.println(validRecords);
    uint32_t newHead = 0;
    if (!rewriteHistoryJournalValidRecords(recoveredHead, validRecords, newHead))
    {
      historyJournalStorageErrors++;
      return false;
    }
    // As compactHistoryJournal: persist the new head BEFORE the rename. newHead is never past the
    // old head, so a power cut between the two at worst replays rows (observation ids are
    // idempotent); the reverse order could leave a head pointing past unsent rows.
    portENTER_CRITICAL(&historyQueueMux);
    historyJournalHeadOffset = newHead;
    portEXIT_CRITICAL(&historyQueueMux);
    if (!persistHistoryJournalState() ||
        !LittleFS.rename(HISTORY_JOURNAL_COMPACT_PATH, HISTORY_JOURNAL_PATH))
    {
      LittleFS.remove(HISTORY_JOURNAL_COMPACT_PATH);
      historyJournalStorageErrors++;
      return false;
    }
    recoveredHead = newHead;
  }
  const uint32_t validBytes = validRecords * sizeof(HistoryJournalRecord);
  portENTER_CRITICAL(&historyQueueMux);
  historyJournalHeadOffset = recoveredHead;
  historyJournalValidBytes = validBytes;
  durableHistoryCount = (validBytes - recoveredHead) / sizeof(HistoryJournalRecord);
  pendingHistoryHighWaterMark = max((uint32_t)(durableHistoryCount + pendingHistoryCount),
                                    (hasA || hasB) ? recoveredState.highWaterMark : 0U);
  portEXIT_CRITICAL(&historyQueueMux);
  historyJournalReady = true;
  if (!(hasA || hasB))
  {
    persistHistoryJournalState();
  }
  Serial.print("[Treebeard history] durable outbox ready queued=");
  Serial.print(durableHistoryCount);
  Serial.print(" bytes=");
  Serial.println(validBytes);
  return true;
}

size_t queuedHistoryCount()
{
  portENTER_CRITICAL(&historyQueueMux);
  size_t count = durableHistoryCount + pendingHistoryCount;
  portEXIT_CRITICAL(&historyQueueMux);
  return count;
}

uint32_t droppedHistoryCount()
{
  portENTER_CRITICAL(&historyQueueMux);
  uint32_t count = pendingHistoryDropped;
  portEXIT_CRITICAL(&historyQueueMux);
  return count;
}

uint32_t historyQueueHighWaterMark()
{
  portENTER_CRITICAL(&historyQueueMux);
  uint32_t mark = pendingHistoryHighWaterMark;
  portEXIT_CRITICAL(&historyQueueMux);
  return mark;
}

// Preserve the v1 journal record size: rawMoistureKHz is otherwise unused for wide/MSV3 rows,
// so it carries a compact shadow-channel value while queued. Zero remains the legacy/absent
// sentinel; one count represents 10 log-ratio ppm, covering the physically useful 0..655,340
// ppm range without invalidating already-journaled rows after a firmware update.
uint16_t encodeTemperatureCompensatedLogRatioPpm(int32_t ppm)
{
  int32_t quantized = (ppm + 5) / 10;
  quantized = constrain(quantized, 0L, 65534L);
  return (uint16_t)(quantized + 1);
}

bool decodeTemperatureCompensatedLogRatioPpm(uint16_t encoded, int32_t& ppm)
{
  if (encoded == 0)
  {
    return false;
  }
  ppm = (int32_t)(encoded - 1U) * 10;
  return true;
}

bool enqueueHistoryReading(uint8_t sensorId, const SensorReading& reading)
{
  PendingHistoryReading pending;
  pending.bootId = historyQueueBootId;
  pending.capturedMs = reading.lastSeenMs;
  // Once any authenticated cloud response supplies server time, later records carry an
  // absolute timestamp. That remains correct across a reset; pre-anchor rows retain the
  // legacy queued-age fallback and are never assigned an invented wall-clock value.
  portENTER_CRITICAL(&historyQueueMux);
  if (cloudTimeAnchorEpochMs != 0)
  {
    pending.observedAtMs = cloudTimeAnchorEpochMs +
                           (uint32_t)(reading.lastSeenMs - cloudTimeAnchorMillis);
  }
  portEXIT_CRITICAL(&historyQueueMux);
  pending.wake = reading.wake;
  pending.rawFdcCounts = reading.rawFdcCounts;
  if (reading.msv4)
  {
    pending.rawFdcCounts |= ((uint32_t)reading.msv4FitRmsE4 << 24);
  }
  pending.moisture = reading.moisture;
  pending.measuredMoisture = reading.measuredMoisture;
  pending.rawMoistureKHz = reading.wideRaw && reading.temperatureCompensationValid
      ? encodeTemperatureCompensatedLogRatioPpm(reading.temperatureCompensatedLogRatioPpm)
      : reading.rawMoistureKHz;
  if (reading.msv4)
  {
    pending.rawMoistureKHz = msv4EncodeDieTemp(reading.msv4DieTempValid, reading.msv4DieTempQuarterC);
  }
  pending.rawBatteryMv = reading.rawBatteryMv;
  pending.rawCharging = reading.rawCharging;
  pending.rssi = (int16_t)constrain(reading.rssi, -32768, 32767);
  pending.sensorId = sensorId;
  pending.moistureScale = moistureScaleVersion(reading.wideRaw, reading.caplessTank, reading.msv4);
  pending.batteryPercent = reading.batteryPercent;
  pending.hasRaw = reading.hasRaw;
  pending.wideRaw = reading.wideRaw;
  pending.hasMsv3Diagnostics = reading.hasMsv3Diagnostics;
  pending.boardTempValid = reading.boardTempValid;
  pending.rawBoardTempQuarterC = reading.rawBoardTempQuarterC;
  pending.bareTankValid = reading.bareTankValid;
  pending.rawBareTankFdcCounts = reading.rawBareTankFdcCounts;
  pending.tankPhase = reading.tankPhase;

  portENTER_CRITICAL(&historyQueueMux);
  if (durableHistoryCount + pendingHistoryCount >= HISTORY_QUEUE_CAPACITY ||
      pendingHistoryCount >= HISTORY_STAGING_CAPACITY)
  {
    pendingHistoryDropped++;
    portEXIT_CRITICAL(&historyQueueMux);
    return false;
  }

  pending.sequence = ++pendingHistorySequence;
  if (pendingHistoryCount == 0)
  {
    pendingHistoryOldestStagedAtMs = reading.lastSeenMs;
  }
  uint8_t tail = (pendingHistoryHead + pendingHistoryCount) % HISTORY_STAGING_CAPACITY;
  pendingHistory[tail] = pending;
  pendingHistoryCount++;
  const size_t totalQueued = durableHistoryCount + pendingHistoryCount;
  if (totalQueued > pendingHistoryHighWaterMark)
  {
    pendingHistoryHighWaterMark = totalQueued;
  }
  checkpointHistoryStagingToRtcLocked();
  portEXIT_CRITICAL(&historyQueueMux);
  return true;
}

void serviceHistoryJournal()
{
  if (!historyJournalReady && !initializeHistoryJournal())
  {
    return;
  }

  const uint32_t now = millis();
  size_t pendingCountSnapshot = 0;
  uint32_t oldestCapturedMs = 0;
  portENTER_CRITICAL(&historyQueueMux);
  pendingCountSnapshot = pendingHistoryCount;
  if (pendingCountSnapshot > 0)
  {
    oldestCapturedMs = pendingHistoryOldestStagedAtMs;
  }
  portEXIT_CRITICAL(&historyQueueMux);
  if (pendingCountSnapshot == 0)
  {
    return;
  }

  const bool capacityEmergency =
      pendingCountSnapshot >= HISTORY_JOURNAL_EMERGENCY_RECORDS;
  const bool ageDue = (uint32_t)(now - oldestCapturedMs) >= HISTORY_JOURNAL_MAX_STAGING_MS;
  if (!capacityEmergency &&
      pendingCountSnapshot < HISTORY_JOURNAL_FLUSH_RECORDS && !ageDue)
  {
    return;
  }

#if TREEBEARD_ENABLE_DISPLAY
  // A normal commit can wait for a quiet display/touch window. Capacity emergencies cannot:
  // dropping a row is worse than one bounded pause, and the larger RTC staging ring makes
  // this branch exceptional rather than the steady-state path.
  // An age-due commit waits for quiet at most HISTORY_FLASH_QUIET_WAIT_MAX_MS past its due time,
  // then goes ahead like an emergency (2026-12-11 review: a busy dashboard could otherwise hold
  // readings in RTC staging, exposed to power loss, until the ring was nearly full).
  const bool quietWaitExpired = ageDue &&
      (uint32_t)(now - oldestCapturedMs) >= HISTORY_JOURNAL_MAX_STAGING_MS + HISTORY_FLASH_QUIET_WAIT_MAX_MS;
  if (!capacityEmergency && !quietWaitExpired &&
      (touchAcquisitionPending ||
       (uint32_t)(now - lastDisplaySpiActivityMs) < HISTORY_FLASH_DISPLAY_QUIET_MS))
  {
    return;
  }
#endif

  PendingHistoryReading staged[HISTORY_JOURNAL_WRITE_BATCH_SIZE];
  size_t stagedCount = 0;
  portENTER_CRITICAL(&historyQueueMux);
  stagedCount = min((size_t)pendingHistoryCount, HISTORY_JOURNAL_WRITE_BATCH_SIZE);
  for (size_t i = 0; i < stagedCount; i++)
  {
    staged[i] = pendingHistory[(pendingHistoryHead + i) % HISTORY_STAGING_CAPACITY];
  }
  portEXIT_CRITICAL(&historyQueueMux);
  if (stagedCount == 0)
  {
    return;
  }

  uint32_t writeStartMs = millis();
  File file = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_APPEND);
  if (!file)
  {
    historyJournalStorageErrors++;
    historyJournalReady = false;
    return;
  }
  size_t written = 0;
  for (; written < stagedCount; written++)
  {
    HistoryJournalRecord record = {};
    record.magic = HISTORY_RECORD_MAGIC;
    record.version = HISTORY_JOURNAL_VERSION;
    record.payloadSize = sizeof(PendingHistoryReading);
    record.reading = staged[written];
    record.checksum = historyChecksum(&record, offsetof(HistoryJournalRecord, checksum));
    if (file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) != sizeof(record))
    {
      break;
    }
  }
  file.flush();
  file.close();
  lastJournalWriteAtMs = millis();
  lastJournalWriteDurationMs = lastJournalWriteAtMs - writeStartMs;
  lastJournalWriteRecords = written;
  lastJournalCompactedThisWrite = false;

  portENTER_CRITICAL(&historyQueueMux);
  size_t removed = 0;
  while (removed < written && pendingHistoryCount > 0 &&
         pendingHistory[pendingHistoryHead].bootId == staged[removed].bootId &&
         pendingHistory[pendingHistoryHead].sequence == staged[removed].sequence)
  {
    pendingHistoryHead = (pendingHistoryHead + 1) % HISTORY_STAGING_CAPACITY;
    pendingHistoryCount--;
    durableHistoryCount++;
    historyJournalValidBytes += sizeof(HistoryJournalRecord);
    removed++;
  }
  if (removed > 0)
  {
    pendingHistoryOldestStagedAtMs = pendingHistoryCount > 0 ? millis() : 0;
  }
  const size_t totalQueued = durableHistoryCount + pendingHistoryCount;
  if (totalQueued > pendingHistoryHighWaterMark)
  {
    pendingHistoryHighWaterMark = totalQueued;
  }
  checkpointHistoryStagingToRtcLocked();
  portEXIT_CRITICAL(&historyQueueMux);

  if (written != stagedCount || removed != written)
  {
    historyJournalStorageErrors++;
    // A short write can leave a partial tail. Startup recovery is reused on the next tick
    // before another append, preventing corruption from ever being buried mid-file.
    historyJournalReady = false;
  }
}

size_t copyHistoryUploadBatch(PendingHistoryReading* destination, size_t capacity)
{
  if (destination == nullptr || capacity == 0)
  {
    return 0;
  }

  size_t durableAvailable = 0;
  uint32_t headOffset = 0;
  portENTER_CRITICAL(&historyQueueMux);
  durableAvailable = durableHistoryCount;
  headOffset = historyJournalHeadOffset;
  portEXIT_CRITICAL(&historyQueueMux);
  const size_t durableWanted = min(durableAvailable, capacity);

  size_t copied = 0;
  if (durableWanted > 0)
  {
    if (!historyJournalReady)
    {
      return 0;
    }
    File file = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_READ);
    if (!file || !file.seek(headOffset))
    {
      if (file) file.close();
      historyJournalStorageErrors++;
      return 0;
    }
    for (; copied < durableWanted; copied++)
    {
      HistoryJournalRecord record = {};
      if (file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) != sizeof(record) ||
          !validHistoryJournalRecord(record))
      {
        historyJournalStorageErrors++;
        break;
      }
      destination[copied] = record.reading;
    }
    file.close();
  }

  // Append an immutable snapshot of the RTC-backed ingress prefix. New BLE readings can join
  // the tail during HTTPS without changing any row copied here; acknowledgement below removes
  // only exact bootId/sequence matches from the head.
  portENTER_CRITICAL(&historyQueueMux);
  const size_t stagedWanted = min((size_t)pendingHistoryCount, capacity - copied);
  for (size_t i = 0; i < stagedWanted; i++)
  {
    destination[copied + i] =
        pendingHistory[(pendingHistoryHead + i) % HISTORY_STAGING_CAPACITY];
  }
  portEXIT_CRITICAL(&historyQueueMux);
  return copied + stagedWanted;
}

bool compactHistoryJournal()
{
  if (!historyJournalReady)
  {
    return false;
  }
  size_t remaining = 0;
  uint32_t oldHead = 0;
  portENTER_CRITICAL(&historyQueueMux);
  remaining = durableHistoryCount;
  oldHead = historyJournalHeadOffset;
  portEXIT_CRITICAL(&historyQueueMux);

  File source = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_READ);
  File compact = LittleFS.open(HISTORY_JOURNAL_COMPACT_PATH, FILE_WRITE);
  if (!source || !compact || !source.seek(oldHead))
  {
    if (source) source.close();
    if (compact) compact.close();
    LittleFS.remove(HISTORY_JOURNAL_COMPACT_PATH);
    historyJournalStorageErrors++;
    return false;
  }

  uint8_t buffer[256];
  const uint32_t bytesToCopy = remaining * sizeof(HistoryJournalRecord);
  uint32_t copied = 0;
  bool ok = true;
  while (copied < bytesToCopy)
  {
    size_t wanted = min((size_t)(bytesToCopy - copied), sizeof(buffer));
    size_t got = source.read(buffer, wanted);
    if (got != wanted || compact.write(buffer, got) != got)
    {
      ok = false;
      break;
    }
    copied += got;
  }
  source.close();
  compact.flush();
  compact.close();
  if (!ok || copied != bytesToCopy)
  {
    LittleFS.remove(HISTORY_JOURNAL_COMPACT_PATH);
    historyJournalStorageErrors++;
    return false;
  }

  // Persisting head=0 first can at worst replay rows if power fails before rename. Reversing
  // the order could point past the compacted file and lose rows, so the ordering matters.
  portENTER_CRITICAL(&historyQueueMux);
  historyJournalHeadOffset = 0;
  portEXIT_CRITICAL(&historyQueueMux);
  if (!persistHistoryJournalState() ||
      !LittleFS.rename(HISTORY_JOURNAL_COMPACT_PATH, HISTORY_JOURNAL_PATH))
  {
    portENTER_CRITICAL(&historyQueueMux);
    historyJournalHeadOffset = oldHead;
    portEXIT_CRITICAL(&historyQueueMux);
    persistHistoryJournalState();
    LittleFS.remove(HISTORY_JOURNAL_COMPACT_PATH);
    historyJournalStorageErrors++;
    return false;
  }
  historyJournalValidBytes = bytesToCopy;
  return true;
}

// Only acknowledge the exact prefix copied for this request. New BLE readings may be
// appended while HTTPS is in flight, but they never move the head and therefore remain
// queued for the next batch.
size_t acknowledgeHistoryUploadBatch(const PendingHistoryReading* uploaded, size_t count)
{
  if (uploaded == nullptr || count == 0)
  {
    return 0;
  }

  size_t durableToAcknowledge = 0;
  uint32_t durableHeadOffset = 0;
  portENTER_CRITICAL(&historyQueueMux);
  durableToAcknowledge = min(durableHistoryCount, count);
  durableHeadOffset = historyJournalHeadOffset;
  portEXIT_CRITICAL(&historyQueueMux);

  size_t durableAcknowledged = 0;
  if (durableToAcknowledge > 0)
  {
    if (!historyJournalReady)
    {
      return 0;
    }
    File file = LittleFS.open(HISTORY_JOURNAL_PATH, FILE_READ);
    if (!file || !file.seek(durableHeadOffset))
    {
      if (file) file.close();
      historyJournalStorageErrors++;
      return 0;
    }
    while (durableAcknowledged < durableToAcknowledge)
    {
      HistoryJournalRecord record = {};
      if (file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) != sizeof(record) ||
          !validHistoryJournalRecord(record) ||
          record.reading.bootId != uploaded[durableAcknowledged].bootId ||
          record.reading.sequence != uploaded[durableAcknowledged].sequence)
      {
        break;
      }
      durableAcknowledged++;
    }
    file.close();
    if (durableAcknowledged != durableToAcknowledge)
    {
      historyJournalStorageErrors++;
      return 0;
    }
  }

  portENTER_CRITICAL(&historyQueueMux);
  historyJournalHeadOffset += durableAcknowledged * sizeof(HistoryJournalRecord);
  durableHistoryCount -= min(durableHistoryCount, durableAcknowledged);
  portEXIT_CRITICAL(&historyQueueMux);
  if (durableAcknowledged > 0)
  {
    persistHistoryJournalState();
    const bool queueEmpty = durableHistoryCount == 0;
    if (historyJournalHeadOffset >= HISTORY_JOURNAL_COMPACT_HEAD_BYTES &&
        (queueEmpty || historyJournalHeadOffset >= historyJournalValidBytes / 2U))
    {
      uint32_t compactStartMs = millis();
      compactHistoryJournal();
      lastJournalCompactDurationMs = millis() - compactStartMs;
      lastJournalCompactedThisWrite = true;
    }
  }

  size_t stagedAcknowledged = 0;
  const size_t stagedUploaded = count - durableAcknowledged;
  portENTER_CRITICAL(&historyQueueMux);
  while (stagedAcknowledged < stagedUploaded && pendingHistoryCount > 0)
  {
    const PendingHistoryReading& pending = pendingHistory[pendingHistoryHead];
    const PendingHistoryReading& accepted = uploaded[durableAcknowledged + stagedAcknowledged];
    if (pending.bootId != accepted.bootId || pending.sequence != accepted.sequence)
    {
      break;
    }
    pendingHistoryHead = (pendingHistoryHead + 1) % HISTORY_STAGING_CAPACITY;
    pendingHistoryCount--;
    stagedAcknowledged++;
  }
  if (pendingHistoryCount == 0)
  {
    pendingHistoryOldestStagedAtMs = 0;
  }
  checkpointHistoryStagingToRtcLocked();
  portEXIT_CRITICAL(&historyQueueMux);
  return durableAcknowledged + stagedAcknowledged;
}
