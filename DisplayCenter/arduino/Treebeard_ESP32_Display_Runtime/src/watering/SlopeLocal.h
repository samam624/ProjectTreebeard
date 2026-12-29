// MSV4 local water-left decisions and the separate watering timer.
// LittleFS stores a checksummed water-left checkpoint after the existing
// hourly record. Older files seed the checkpoint from their retained rows.
//
// The receiver has no wall clock. Hours here are on its own clock: milliseconds since this feature
// first ran, saved to /slope-clock.bin every 10 minutes. After a restart the time it was off comes from
// (slopeResolveClock()):
//   1. The real time, when the cloud or a phone has told this boot, and an earlier boot kept the difference
//      between UTC and the local clock in /utc-clock.bin.
//   2. Else the first MSV4 packet whose probe it knows: wakes since its last packet x that probe's learned
//      milliseconds per wake. Wrong when the probe went between 10 and 30 minute readings (battery saver)
//      while the receiver was off, so with a kept difference it waits SLOPE_LOCAL_UTC_WAIT_MS for the time,
//      unless it is set to run without WiFi, where no time will come.
//   3. Else, after SLOPE_LOCAL_RESOLVE_TIMEOUT_MS, zero, which can only make WATER NOW later, never sooner.
// Until then readings wait in RAM with their uptime.
//
// The same clock carries the real time across a restart (2026-12-13), for the quiet hours: once the time
// off is known, the kept difference gives the time back with no cloud and no phone. When the time off had
// to be counted as zero that difference is wrong, so it is deleted and the time is unknown.
//
// Included by Treebeard_ESP32_Display_Runtime.ino after copyAutoCalState()'s globals; not a separate
// translation unit.
#pragma once

#include "WaterTimer.h"

const uint8_t SLOPE_LOCAL_SLOTS = MAX_SENSOR_ID;                 // one for every probe number: 15 KB of PSRAM each
const uint16_t SLOPE_LOCAL_WINDOW_H = 720;                       // 30 days
const uint8_t SLOPE_LOCAL_SAMPLE_CAP = 96;                       // readings waiting for their hour
const uint32_t SLOPE_LOCAL_RUN_INTERVAL_MS = 600000UL;           // like the cloud pull
const uint32_t SLOPE_LOCAL_CLOCK_SAVE_MS = 600000UL;
const int64_t SLOPE_LOCAL_LAST_READING_MS = 65LL * 60LL * 1000LL; // older than this, the last reading says nothing about now
const uint32_t SLOPE_LOCAL_UTC_WAIT_MS = 10UL * 60UL * 1000UL;   // a router is back by then after a power cut
const uint32_t SLOPE_LOCAL_RESOLVE_TIMEOUT_MS = 65UL * 60UL * 1000UL; // two readings of a probe in battery saver
const int64_t SLOPE_LOCAL_MAX_OUTAGE_MS = 60LL * 24LL * 3600000LL;
const uint32_t SLOPE_LOCAL_FILE_MAGIC = 0x534C5031UL;            // "SLP1"
const uint32_t SLOPE_LOCAL_CLOCK_MAGIC = 0x534C4331UL;           // "SLC1"
const uint32_t SLOPE_LOCAL_UTC_MAGIC = 0x534C5531UL;             // "SLU1"
const int64_t SLOPE_LOCAL_UTC_RESAVE_MS = 60000LL;               // rewrite the file past this change
const uint16_t SLOPE_LOCAL_FILE_VERSION = 1;
const uint32_t SLOPE_LOCAL_RSOIL_OPEN_DECIOHM = 4000000UL;       // migration 046: >= 4,000,000 is open

// One reading, as the cloud's history row would have it.
struct SlopeSample
{
  int64_t uptimeMs;
  uint32_t rsoilDeci;
  uint16_t moisture;    // measuredMoisture: the cloud history's "moisture" column
  uint16_t cdCenti;
  uint16_t cmDeci;
  int16_t tipQuarterC;
  uint8_t parsed;       // scale 4, tank phase 1, raw fields present
  uint8_t tipValid;
};

// One hour. Medians of integers are kept doubled, so a median of two is exact.
struct SlopeHourRec
{
  uint8_t n;
  uint8_t nOpen;
  uint8_t flags;        // SLOPE_HAS_*
  uint8_t hi;           // bit 16 of y2, cd2, cm2
  int16_t tip2;         // quarter C x2
  uint16_t y2lo;
  uint16_t cd2lo;       // centi-pF x2
  uint16_t cm2lo;       // deci-pF x2
  uint32_t rsoil2;      // deci-ohm x2
};
static_assert(sizeof(SlopeHourRec) == 16, "SlopeHourRec is stored on flash");

const uint8_t SLOPE_HAS_Y = 0x01, SLOPE_HAS_CD = 0x02, SLOPE_HAS_CM = 0x04, SLOPE_HAS_RSOIL = 0x08, SLOPE_HAS_TIP = 0x10;

struct SlopeFileHeader
{
  uint32_t magic;
  uint16_t version;
  uint8_t sensorId;
  uint8_t truncated;          // older hours were dropped from the window
  int32_t firstHour;
  uint16_t count;
  uint16_t flags;             // SLOPE_FILE_* (was reserved, written 0, before 2026-12-08)
  uint32_t lastWake;
  int32_t timerPeak2;         // the days timer's peak x2, only with SLOPE_FILE_TIMER_PEAK. Without it: 0, or an alert hour
  int64_t lastWakeLocalMs;    // local clock when lastWake arrived
  float msPerWake;            // learned cadence, 0 unknown
  int32_t timerHour;          // the hour the days timer counts from (WaterTimer.h), -1 none
  float storedCdAir;          // pF: from the cloud, or learned here from the probe's first air hours; NaN none
  uint32_t checksum;
};
static_assert(sizeof(SlopeFileHeader) == 48, "SlopeFileHeader is stored on flash");
const uint16_t SLOPE_FILE_CDAIR_LEARNED = 0x0001; // storedCdAir was learned on this receiver, not sent by the cloud
const uint16_t SLOPE_FILE_TIMER_PEAK = 0x0010;    // timerPeak2 holds the days timer's peak (2026-12-25)

struct SlopeClockFile
{
  uint32_t magic;
  uint32_t reserved;
  int64_t savedLocalMs;   // in /utc-clock.bin: UTC minus the local clock
  uint32_t checksum;
  uint32_t reserved2;
};

constexpr uint16_t SLOPE_FILE_WATER_V1 = 0x0002;
constexpr uint16_t SLOPE_FILE_WATER_V2 = 0x0004;
constexpr uint16_t SLOPE_FILE_WATER_V3 = 0x0008; // 2026-12-24: the simpler rule of WaterLeft.h
struct SlopeSlot
{
  water_left::Memory water;
  uint32_t resetAt;
  uint32_t requestedReset;
  uint32_t savedResetAt;       // acknowledge only after the new checkpoint survives a restart
  bool used;
  uint8_t sensorId;
  bool dirty;
  bool truncated;
  int32_t firstHour;
  uint16_t count;
  uint32_t lastWake;
  int64_t lastWakeLocalMs;
  float msPerWake;
  int32_t timerHour;          // water_timer::Clock: the hour the count starts from, and its peak (NAN none)
  float timerPeak;
  float storedCdAir;
  bool cdAirLearned;          // storedCdAir came from this receiver's own air hours
  SlopeHourRec* rows;         // SLOPE_LOCAL_WINDOW_H, PSRAM
  // readings not yet folded into an hour
  uint8_t sampleCount;
  SlopeSample samples[SLOPE_LOCAL_SAMPLE_CAP];
  // 2026-12-28: a watering ends an alert at the reading that shows it (slopeWateredJustNow())
  uint8_t lastCount;
  SlopeSample last[3];        // the last soil readings, newest last, also after their hour is finished
  bool judgeNow;              // one came while the card asks for water, or has no number to show
  bool judging;               // and its answer is being worked out
  bool fromNewest;            // the answer rests on the newest readings alone, so the next one is judged too
  // cadence learned this boot
  bool bootSeen;
  uint32_t bootLastWake;
  int64_t bootLastUptimeMs;
  float cadence[8];
  uint8_t cadenceCount;
  uint8_t cadenceNext;
  uint16_t latestDisplayMoisture;
  bool latestDisplayValid;
  // the last answer
  bool hasAnswer;
  AutoCalState answer;
  uint8_t reason;
  uint8_t verdict;
  float percent;
  float waterLeft;            // the soil rule's water left at the latest hour, NaN none
  float level;                // the reminder line it ran with
  uint8_t ranLine, ranDays;   // the card's settings it ran with, as cardWaterLinePercent and cardWaterDays
  float cdAirUsed;
  bool cdAirDefault;          // the global default (Msv4Soil.h DEFAULT_AIR_CD_PF), not this probe's
  uint16_t hoursInRecord;
};

SlopeSlot* slopeSlots = nullptr;       // SLOPE_LOCAL_SLOTS, PSRAM
portMUX_TYPE slopeLocalMux = portMUX_INITIALIZER_UNLOCKED;
bool slopeClockResolved = false;
int64_t slopeClockBaseMs = 0;          // local ms at uptime 0, once resolved
int64_t slopeClockSavedMs = 0;         // what the clock file said at boot (and floors the base)
enum class SlopeClockFrom : uint8_t { Zero, Probe, Time };
SlopeClockFrom slopeClockFrom = SlopeClockFrom::Zero;
int64_t slopeClockOutageMs = 0;
int64_t slopeWakeBaseMs = -1;          // slopeClockBaseMs by a probe's wake count, -1 = no probe heard that can tell
uint32_t slopeLastRunMs = 0;
uint32_t slopeLastClockSaveMs = 0;
bool slopeLocalReady = false;
TaskHandle_t slopeTaskHandle = nullptr;
int64_t slopeUtcOffsetMs = 0;          // UTC minus local ms, 0 unknown; good only once the clock is resolved

// The cloud's or a phone's time, when either has told this boot (LiveClock.h).
bool liveClockUtcMs(uint64_t& utcMs);
extern bool wifiLocalOnly;

static inline int64_t slopeUptimeMs() { return esp_timer_get_time() / 1000LL; }
static inline int64_t slopeLocalMsAt(int64_t uptimeMs) { return slopeClockBaseMs + uptimeMs; }

static uint32_t slopeChecksum(const uint8_t* data, size_t len)
{
  uint32_t h = 2166136261UL; // FNV-1a
  for (size_t i = 0; i < len; i++) { h ^= data[i]; h *= 16777619UL; }
  return h;
}

static void slopeSlotPath(uint8_t sensorId, char* out, size_t cap)
{
  snprintf(out, cap, "/slope-%u.bin", (unsigned)sensorId);
}

static int slopeFindSlot(uint8_t sensorId)
{
  for (int s = 0; s < SLOPE_LOCAL_SLOTS; s++) if (slopeSlots[s].used && slopeSlots[s].sensorId == sensorId) return s;
  return -1;
}

static void slopeResetSlot(SlopeSlot& slot, uint8_t sensorId)
{
  SlopeHourRec* rows = slot.rows;
  memset((void*)&slot, 0, sizeof(SlopeSlot)); // answer is not read until hasAnswer, which this clears
  slot.water = water_left::Memory{};
  slot.rows = rows;
  slot.used = true;
  slot.sensorId = sensorId;
  slot.timerHour = -1;
  slot.timerPeak = NAN;
  slot.storedCdAir = NAN;
  slot.cdAirUsed = NAN;
  slot.percent = NAN;
  slot.waterLeft = NAN;
  slot.level = NAN;
}

static bool slopeLoadSlotFrom(const char* path, uint8_t sensorId, SlopeSlot& slot)
{
  if (!LittleFS.exists(path)) return false;
  File file = LittleFS.open(path, FILE_READ);
  if (!file) return false;
  SlopeFileHeader header;
  bool ok = file.read((uint8_t*)&header, sizeof(header)) == sizeof(header) &&
            header.magic == SLOPE_LOCAL_FILE_MAGIC && header.version == SLOPE_LOCAL_FILE_VERSION &&
            header.sensorId == sensorId && header.count <= SLOPE_LOCAL_WINDOW_H;
  if (ok)
  {
    const size_t bytes = (size_t)header.count * sizeof(SlopeHourRec);
    ok = file.read((uint8_t*)slot.rows, bytes) == bytes;
    if (ok)
    {
      const uint32_t want = header.checksum;
      header.checksum = 0;
      uint32_t sum = slopeChecksum((const uint8_t*)&header, sizeof(header));
      sum ^= slopeChecksum((const uint8_t*)slot.rows, bytes);
      ok = sum == want;
    }
  }
  water_left::Memory water;
  uint32_t resetAt = 0;
  if (ok && (header.flags & SLOPE_FILE_WATER_V3))
  {
    uint32_t sum;
    ok = file.read((uint8_t*)&water, sizeof(water)) == sizeof(water) &&
          file.read((uint8_t*)&resetAt, sizeof(resetAt)) == sizeof(resetAt) &&
          file.read((uint8_t*)&sum, sizeof(sum)) == sizeof(sum) &&
          sum == (slopeChecksum((const uint8_t*)&water, sizeof(water)) ^ resetAt);
  }
  else if (ok && (header.flags & (SLOPE_FILE_WATER_V1 | SLOPE_FILE_WATER_V2)))
  {
    // An older rule's memory: keep only the reset time. The hourly rows are run through the current rule once.
    const size_t used = sizeof(header) + (size_t)header.count * sizeof(SlopeHourRec) + sizeof(resetAt) + sizeof(uint32_t);
    ok = file.size() > used && file.size() - used <= 1024;
    if (ok)
    {
      msv4_soil::Vec<uint8_t> old(file.size() - used);
      uint32_t sum;
      ok = file.read(old.data(), old.size()) == old.size() &&
            file.read((uint8_t*)&resetAt, sizeof(resetAt)) == sizeof(resetAt) &&
            file.read((uint8_t*)&sum, sizeof(sum)) == sizeof(sum) &&
            sum == (slopeChecksum(old.data(), old.size()) ^ resetAt);
    }
  }
  file.close();
  if (!ok) return false;
  slopeResetSlot(slot, sensorId);
  slot.water = water;
  slot.resetAt = resetAt;
  slot.savedResetAt = resetAt;
  slot.truncated = header.truncated != 0;
  slot.firstHour = header.firstHour;
  slot.count = header.count;
  slot.lastWake = header.lastWake;
  slot.lastWakeLocalMs = header.lastWakeLocalMs;
  slot.msPerWake = header.msPerWake;
  slot.timerHour = header.timerHour;
  if (header.flags & SLOPE_FILE_TIMER_PEAK) slot.timerPeak = (float)header.timerPeak2 / 2.0f;
  slot.storedCdAir = header.storedCdAir;
  slot.cdAirLearned = (header.flags & SLOPE_FILE_CDAIR_LEARNED) != 0;
  return true;
}

// A complete (checksummed) .tmp file is the newest copy: it is only left behind by a save cut short
// after it was written (see slopeSaveSlot), so it is taken over the main file.
static bool slopeLoadSlot(uint8_t sensorId, SlopeSlot& slot)
{
  char path[24], temp[28];
  slopeSlotPath(sensorId, path, sizeof(path));
  snprintf(temp, sizeof(temp), "%s.tmp", path);
  return slopeLoadSlotFrom(temp, sensorId, slot) || slopeLoadSlotFrom(path, sensorId, slot);
}

// Returns whether a complete copy of the slot is on flash (the main file, or a complete .tmp the
// loader takes over it). 2026-12-11 review: this was void and the caller cleared dirty first, so a
// failed save was never retried until new data happened to arrive.
static bool slopeSaveSlot(const SlopeSlot& slot)
{
  SlopeFileHeader header;
  memset(&header, 0, sizeof(header));
  header.magic = SLOPE_LOCAL_FILE_MAGIC;
  header.version = SLOPE_LOCAL_FILE_VERSION;
  header.sensorId = slot.sensorId;
  header.truncated = slot.truncated ? 1 : 0;
  header.firstHour = slot.firstHour;
  header.count = slot.count;
  header.lastWake = slot.lastWake;
  header.lastWakeLocalMs = slot.lastWakeLocalMs;
  header.msPerWake = slot.msPerWake;
  header.timerHour = slot.timerHour;
  header.storedCdAir = slot.storedCdAir;
  header.flags = slot.cdAirLearned ? SLOPE_FILE_CDAIR_LEARNED : 0;
  header.flags |= SLOPE_FILE_WATER_V3;
  if (std::isfinite(slot.timerPeak))
  {
    header.timerPeak2 = (int32_t)std::lround(slot.timerPeak * 2.0f);  // whole: the hours are medians kept doubled
    header.flags |= SLOPE_FILE_TIMER_PEAK;
  }
  const uint32_t sum = slopeChecksum((const uint8_t*)&slot.water, sizeof(slot.water)) ^ slot.resetAt;
  const size_t bytes = (size_t)slot.count * sizeof(SlopeHourRec);
  header.checksum = slopeChecksum((const uint8_t*)&header, sizeof(header)) ^ slopeChecksum((const uint8_t*)slot.rows, bytes);
  char path[24], temp[28];
  slopeSlotPath(slot.sensorId, path, sizeof(path));
  snprintf(temp, sizeof(temp), "%s.tmp", path);
  // 2026-12-08 review: this used to remove the good file before renaming the new one into place, and
  // delete the new one if the rename failed, so a power cut or a failed rename lost 30 days. Now there
  // is always one complete copy: the loader takes a complete .tmp over the main file, and a .tmp left
  // by a cut-short save is put in place before it could be overwritten.
  if (!LittleFS.exists(path) && LittleFS.exists(temp) && !LittleFS.rename(temp, path)) return false; // try next time
  File file = LittleFS.open(temp, FILE_WRITE);
  if (!file) return false;
  bool ok = file.write((const uint8_t*)&header, sizeof(header)) == sizeof(header) &&
            file.write((const uint8_t*)slot.rows, bytes) == bytes &&
            file.write((const uint8_t*)&slot.water, sizeof(slot.water)) == sizeof(slot.water) &&
            file.write((const uint8_t*)&slot.resetAt, sizeof(slot.resetAt)) == sizeof(slot.resetAt) &&
            file.write((const uint8_t*)&sum, sizeof(sum)) == sizeof(sum);
  file.close();
  if (!ok) { LittleFS.remove(temp); return false; } // a partial .tmp; the main file is untouched
  LittleFS.remove(path);
  if (!LittleFS.rename(temp, path)) Serial.println("[Treebeard slope] rename failed; the .tmp copy is kept");
  return true;  // either the main file or the complete .tmp the loader prefers
}

static bool slopeSaveStamp(const char* path, const char* temp, uint32_t magic, int64_t value)
{
  SlopeClockFile clock;
  memset(&clock, 0, sizeof(clock));
  clock.magic = magic;
  clock.savedLocalMs = value;
  clock.checksum = slopeChecksum((const uint8_t*)&clock, sizeof(clock));
  // As slopeSaveSlot: always one complete copy, the main file or a complete .tmp.
  if (!LittleFS.exists(path) && LittleFS.exists(temp) && !LittleFS.rename(temp, path)) return false;
  File file = LittleFS.open(temp, FILE_WRITE);
  if (!file) return false;
  const bool ok = file.write((const uint8_t*)&clock, sizeof(clock)) == sizeof(clock);
  file.close();
  if (!ok) { LittleFS.remove(temp); return false; }
  LittleFS.remove(path);
  LittleFS.rename(temp, path);
  return true;
}

static void slopeSaveClock(int64_t localMs)
{
  slopeSaveStamp("/slope-clock.bin", "/slope-clock.tmp", SLOPE_LOCAL_CLOCK_MAGIC, localMs);
}

static bool slopeLoadStamp(const char* path, uint32_t magic, int64_t& value)
{
  if (!LittleFS.exists(path)) return false;
  File file = LittleFS.open(path, FILE_READ);
  if (!file) return false;
  SlopeClockFile clock;
  const bool read = file.read((uint8_t*)&clock, sizeof(clock)) == sizeof(clock);
  file.close();
  if (!read || clock.magic != magic) return false;
  const uint32_t want = clock.checksum;
  clock.checksum = 0;
  if (slopeChecksum((const uint8_t*)&clock, sizeof(clock)) != want) return false;
  value = clock.savedLocalMs;
  return true;
}

static bool slopeLoadClock(int64_t& savedLocalMs)
{
  int64_t a = 0, b = 0;
  const bool hasTemp = slopeLoadStamp("/slope-clock.tmp", SLOPE_LOCAL_CLOCK_MAGIC, a);
  const bool hasMain = slopeLoadStamp("/slope-clock.bin", SLOPE_LOCAL_CLOCK_MAGIC, b);
  if (!hasTemp && !hasMain) return false;
  savedLocalMs = hasTemp && hasMain ? std::max(a, b) : hasTemp ? a : b;
  return true;
}

// The kept difference only holds while the local clock runs true. Deleted before a clock that lost
// time is saved over the old one, so a power cut in between leaves the old pair, still unresolved.
static void slopeForgetUtcFile()
{
  LittleFS.remove("/utc-clock.tmp");
  LittleFS.remove("/utc-clock.bin");
}

// From the tick, once the clock is resolved: take the live time and keep it.
static void slopeKeepUtc(int64_t uptimeMs)
{
  uint64_t utcMs = 0;
  if (!liveClockUtcMs(utcMs)) return;
  const int64_t offset = (int64_t)utcMs - slopeLocalMsAt(uptimeMs);
  const int64_t change = offset - slopeUtcOffsetMs;
  if (slopeUtcOffsetMs != 0 && change < SLOPE_LOCAL_UTC_RESAVE_MS && change > -SLOPE_LOCAL_UTC_RESAVE_MS) return;
  if (!slopeSaveStamp("/utc-clock.bin", "/utc-clock.tmp", SLOPE_LOCAL_UTC_MAGIC, offset)) return; // next tick tries again
  portENTER_CRITICAL(&slopeLocalMux);
  slopeUtcOffsetMs = offset;
  portEXIT_CRITICAL(&slopeLocalMux);
}

// The time kept from before the restart. False until the time off is known; `pending`
// then says that one still may.
bool slopeRestoredUtcMs(uint64_t& utcMs, bool& pending)
{
  portENTER_CRITICAL(&slopeLocalMux);
  const bool resolved = slopeClockResolved;
  const int64_t base = slopeClockBaseMs;
  const int64_t offset = slopeUtcOffsetMs;
  portEXIT_CRITICAL(&slopeLocalMux);
  pending = slopeLocalReady && offset != 0 && !resolved;
  if (!slopeLocalReady || offset == 0 || !resolved) return false;
  utcMs = (uint64_t)(base + slopeUptimeMs() + offset);
  return true;
}

// Called once from setup() after LittleFS is mounted.
void slopeLocalBegin()
{
  slopeSlots = (SlopeSlot*)heap_caps_calloc(SLOPE_LOCAL_SLOTS, sizeof(SlopeSlot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (slopeSlots == nullptr) { Serial.println("[Treebeard slope] no PSRAM; on-receiver slope rule off"); return; }
  for (int s = 0; s < SLOPE_LOCAL_SLOTS; s++)
  {
    slopeSlots[s].rows = (SlopeHourRec*)heap_caps_calloc(SLOPE_LOCAL_WINDOW_H, sizeof(SlopeHourRec), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (slopeSlots[s].rows == nullptr) { Serial.println("[Treebeard slope] no PSRAM for rows; off"); slopeSlots = nullptr; return; }
  }
  int64_t latest = 0;
  bool haveClock = slopeLoadClock(latest);
  int loaded = 0;
  for (uint8_t id = 1; id <= MAX_SENSOR_ID && loaded < SLOPE_LOCAL_SLOTS; id++)
  {
    if (slopeLoadSlot(id, slopeSlots[loaded]))
    {
      const SlopeSlot& slot = slopeSlots[loaded];
      // The clock never runs backwards past anything already stored.
      latest = std::max<int64_t>(latest, (int64_t)(slot.firstHour + slot.count) * 3600000LL);
      latest = std::max(latest, slot.lastWakeLocalMs);
      haveClock = true;
      loaded++;
    }
  }
  slopeClockSavedMs = latest;
  // Until a probe measures the time off, the clock resumes where it was saved, from uptime 0.
  slopeClockBaseMs = latest;
  // Nothing stored: nothing to line up with, start the clock here. A saved clock with no stored
  // probe can never be resolved either (only a stored probe's wake rate measures the time off),
  // so it starts at once instead of holding every reading until the timeout.
  slopeClockResolved = !haveClock || loaded == 0;
  slopeWakeBaseMs = -1;
  slopeUtcOffsetMs = 0;
  if (slopeClockResolved) slopeForgetUtcFile();
  else if (!slopeLoadStamp("/utc-clock.tmp", SLOPE_LOCAL_UTC_MAGIC, slopeUtcOffsetMs))
    slopeLoadStamp("/utc-clock.bin", SLOPE_LOCAL_UTC_MAGIC, slopeUtcOffsetMs);
  slopeLocalReady = true;
  Serial.printf("[Treebeard slope] %d stored sensor(s); clock %s at local %lld ms\n", loaded,
                slopeClockResolved ? "started" : "waiting for the real time or a probe to say how long it was off", (long long)latest);
}

static inline int32_t slopeHourOf(int64_t localMs) { return (int32_t)(localMs / 3600000LL); }

// The clock's base by one probe's wake count, -1 if it cannot tell. With slopeLocalMux held.
static int64_t slopeBaseByWakes(const SlopeSlot& slot, uint32_t wake, int64_t uptimeMs)
{
  if (slot.msPerWake <= 0 || slot.lastWake == 0 || wake <= slot.lastWake) return -1;
  const int64_t elapsed = (int64_t)((double)(wake - slot.lastWake) * (double)slot.msPerWake);
  if (elapsed < 0 || elapsed > SLOPE_LOCAL_MAX_OUTAGE_MS) return -1;
  return std::max(slot.lastWakeLocalMs + elapsed - uptimeMs, slopeClockSavedMs);
}

// With slopeLocalMux held.
static void slopeStartClock(int64_t baseMs, SlopeClockFrom from)
{
  slopeClockBaseMs = std::max(baseMs, slopeClockSavedMs); // the time off is never negative
  slopeClockOutageMs = slopeClockBaseMs - slopeClockSavedMs;
  slopeClockFrom = from;
  slopeClockResolved = true;
  // The next restart counts wakes from the packets already heard in this one.
  for (int s = 0; s < SLOPE_LOCAL_SLOTS; s++)
  {
    SlopeSlot& slot = slopeSlots[s];
    if (!slot.used || !slot.bootSeen) continue;
    slot.lastWake = slot.bootLastWake;
    slot.lastWakeLocalMs = slopeLocalMsAt(slot.bootLastUptimeMs);
  }
}

// From the tick, until the time off is known: the order at the top of this file.
static void slopeResolveClock(int64_t uptimeMs)
{
  uint64_t utcMs = 0;
  const bool told = liveClockUtcMs(utcMs);
  bool zero = false;
  portENTER_CRITICAL(&slopeLocalMux);
  if (told && slopeUtcOffsetMs != 0)
    slopeStartClock((int64_t)utcMs - slopeUtcOffsetMs - uptimeMs, SlopeClockFrom::Time);
  else if (slopeWakeBaseMs >= 0 && (slopeUtcOffsetMs == 0 || wifiLocalOnly || uptimeMs >= (int64_t)SLOPE_LOCAL_UTC_WAIT_MS))
    slopeStartClock(slopeWakeBaseMs, SlopeClockFrom::Probe);
  else if (uptimeMs > (int64_t)SLOPE_LOCAL_RESOLVE_TIMEOUT_MS)
  {
    slopeStartClock(slopeClockSavedMs, SlopeClockFrom::Zero);
    slopeUtcOffsetMs = 0;
    zero = true;
  }
  portEXIT_CRITICAL(&slopeLocalMux);
  if (!zero) return;
  slopeForgetUtcFile();
  Serial.println("[Treebeard slope] nothing measured the time off; counted as zero");
}

// Every MSV4 reading, from the BLE path, after it is published (one call per unique wake).
void slopeLocalIngest(uint8_t sensorId, const SensorReading& r)
{
  if (!slopeLocalReady || slopeSlots == nullptr || !r.msv4) return;
  SlopeSample sample;
  memset(&sample, 0, sizeof(sample));
  sample.uptimeMs = slopeUptimeMs();
  sample.moisture = r.measuredMoisture;
  sample.parsed = (r.hasRaw && r.wideRaw && r.tankPhase == 1) ? 1 : 0;
  sample.rsoilDeci = r.rawFdcCounts & MSV4_RSOIL_MASK;
  sample.cdCenti = msv4CdCentiPf(r.rawBareTankFdcCounts);
  sample.cmDeci = msv4CmDeciPf(r.rawBareTankFdcCounts);
  sample.tipValid = r.boardTempValid ? 1 : 0;
  sample.tipQuarterC = r.rawBoardTempQuarterC;

  portENTER_CRITICAL(&slopeLocalMux);
  int s = slopeFindSlot(sensorId);
  if (s < 0)
  {
    for (int k = 0; k < SLOPE_LOCAL_SLOTS; k++) if (!slopeSlots[k].used) { s = k; break; }
    if (s >= 0) slopeResetSlot(slopeSlots[s], sensorId);
  }
  if (s < 0) { portEXIT_CRITICAL(&slopeLocalMux); return; }
  SlopeSlot& slot = slopeSlots[s];
  if (slot.sampleCount < SLOPE_LOCAL_SAMPLE_CAP) slot.samples[slot.sampleCount++] = sample;
  if (sample.parsed)
  {
    if (slot.lastCount == 3) memmove(slot.last, slot.last + 1, 2 * sizeof(SlopeSample));
    else slot.lastCount++;
    slot.last[slot.lastCount - 1] = sample;
    // Also for a card without a number, after a restart or in a new pot: it is not to wait for the next 10-minute run.
    if (!slot.hasAnswer || !slot.answer.ready || slot.fromNewest || slot.answer.verdict != WaterVerdict::Ok) slot.judgeNow = true;
  }
  const bool judgeNow = slot.judgeNow;
  // cadence: milliseconds per wake between this boot's consecutive packets
  if (slot.bootSeen && r.wake > slot.bootLastWake && r.wake - slot.bootLastWake <= 10)
  {
    slot.cadence[slot.cadenceNext] = (float)(sample.uptimeMs - slot.bootLastUptimeMs) / (float)(r.wake - slot.bootLastWake);
    slot.cadenceNext = (slot.cadenceNext + 1) % 8;
    if (slot.cadenceCount < 8) slot.cadenceCount++;
    float sorted[8];
    const uint8_t n = slot.cadenceCount;
    for (uint8_t i = 0; i < n; i++) // insertion sort of at most 8
    {
      const float v = slot.cadence[i];
      uint8_t j = i;
      while (j > 0 && sorted[j - 1] > v) { sorted[j] = sorted[j - 1]; j--; }
      sorted[j] = v;
    }
    slot.msPerWake = sorted[slot.cadenceCount / 2];
  }
  slot.bootSeen = true;
  slot.bootLastWake = r.wake;
  slot.bootLastUptimeMs = sample.uptimeMs;
  if (!slopeClockResolved)
  {
    if (slopeWakeBaseMs < 0) slopeWakeBaseMs = slopeBaseByWakes(slot, r.wake, sample.uptimeMs);
  }
  else
  {
    slot.lastWake = r.wake;
    slot.lastWakeLocalMs = slopeLocalMsAt(sample.uptimeMs);
  }
  slot.latestDisplayMoisture = r.moisture;
  slot.latestDisplayValid = true;
  portEXIT_CRITICAL(&slopeLocalMux);
  if (judgeNow && slopeTaskHandle != nullptr) xTaskNotifyGive(slopeTaskHandle);
}

// Whether a reading that may end an alert is still being worked out. The probes' LED answer waits for it (Beacons.h).
bool slopeLocalJudging()
{
  if (!slopeLocalReady || slopeSlots == nullptr) return false;
  bool judging = false;
  portENTER_CRITICAL(&slopeLocalMux);
  for (int s = 0; s < SLOPE_LOCAL_SLOTS; s++) judging |= slopeSlots[s].used && (slopeSlots[s].judgeNow || slopeSlots[s].judging);
  portEXIT_CRITICAL(&slopeLocalMux);
  return judging;
}

// The cloud's air reference for a sensor, kept for when the cloud is gone.
void slopeLocalSetStoredCdAir(uint8_t sensorId, float cdAirPf)
{
  if (!slopeLocalReady || slopeSlots == nullptr || !(cdAirPf > 0)) return;
  portENTER_CRITICAL(&slopeLocalMux);
  const int s = slopeFindSlot(sensorId);
  if (s >= 0 && (slopeSlots[s].storedCdAir != cdAirPf || slopeSlots[s].cdAirLearned))
  {
    slopeSlots[s].storedCdAir = cdAirPf;
    slopeSlots[s].cdAirLearned = false;
    slopeSlots[s].dirty = true;
  }
  portEXIT_CRITICAL(&slopeLocalMux);
}

static double slopeMedianTimes2(int64_t* v, int count)
{
  std::sort(v, v + count);
  return (count % 2) ? 2.0 * (double)v[count / 2] : (double)(v[count / 2 - 1] + v[count / 2]);
}

// The cloud's hourly aggregation (migration 046) of one hour's readings.
static SlopeHourRec slopeAggregate(const SlopeSample* samples, int count)
{
  SlopeHourRec rec;
  memset(&rec, 0, sizeof(rec));
  static int64_t y[SLOPE_LOCAL_SAMPLE_CAP], cd[SLOPE_LOCAL_SAMPLE_CAP], cm[SLOPE_LOCAL_SAMPLE_CAP],
      rs[SLOPE_LOCAL_SAMPLE_CAP], tip[SLOPE_LOCAL_SAMPLE_CAP];
  int ny = 0, ncd = 0, ncm = 0, nrs = 0, ntip = 0, nOpen = 0;
  for (int k = 0; k < count; k++)
  {
    const SlopeSample& p = samples[k];
    const bool open = p.parsed && p.rsoilDeci >= SLOPE_LOCAL_RSOIL_OPEN_DECIOHM;
    if (open || (!p.parsed && p.moisture == 0)) nOpen++;
    if (p.parsed && !open) { y[ny++] = p.moisture; rs[nrs++] = p.rsoilDeci; }
    if (p.parsed && p.cdCenti != 0) cd[ncd++] = p.cdCenti;
    if (p.parsed) cm[ncm++] = open ? 0 : p.cmDeci;
    if (p.tipValid) tip[ntip++] = p.tipQuarterC;
  }
  rec.n = (uint8_t)std::min(count, 255);
  rec.nOpen = (uint8_t)std::min(nOpen, 255);
  if (ny) { const uint32_t v = (uint32_t)slopeMedianTimes2(y, ny); rec.flags |= SLOPE_HAS_Y; rec.y2lo = v & 0xFFFF; rec.hi |= (v >> 16) & 1; }
  if (ncd) { const uint32_t v = (uint32_t)slopeMedianTimes2(cd, ncd); rec.flags |= SLOPE_HAS_CD; rec.cd2lo = v & 0xFFFF; rec.hi |= ((v >> 16) & 1) << 1; }
  if (ncm) { const uint32_t v = (uint32_t)slopeMedianTimes2(cm, ncm); rec.flags |= SLOPE_HAS_CM; rec.cm2lo = v & 0xFFFF; rec.hi |= ((v >> 16) & 1) << 2; }
  if (nrs) { rec.flags |= SLOPE_HAS_RSOIL; rec.rsoil2 = (uint32_t)slopeMedianTimes2(rs, nrs); }
  if (ntip) { rec.flags |= SLOPE_HAS_TIP; rec.tip2 = (int16_t)slopeMedianTimes2(tip, ntip); }
  return rec;
}

static msv4_soil::Row slopeRowOf(int32_t hour, const SlopeHourRec& rec)
{
  msv4_soil::Row row;
  row.hour = hour;
  row.n = rec.n;
  // The cloud rounds the share to 4 places; the rule only compares it with 0.5, where both agree.
  row.open = rec.n ? (double)rec.nOpen / (double)rec.n : msv4_soil::NA;
  if (rec.flags & SLOPE_HAS_Y) row.y = (double)((uint32_t)rec.y2lo | ((uint32_t)(rec.hi & 1) << 16)) / 2.0;
  if (rec.flags & SLOPE_HAS_CD) row.cd = (double)((uint32_t)rec.cd2lo | ((uint32_t)((rec.hi >> 1) & 1) << 16)) / 200.0;
  if (rec.flags & SLOPE_HAS_CM) row.cm = (double)((uint32_t)rec.cm2lo | ((uint32_t)((rec.hi >> 2) & 1) << 16)) / 20.0;
  if (rec.flags & SLOPE_HAS_RSOIL) row.rsoil = (double)rec.rsoil2 / 20.0;
  if (rec.flags & SLOPE_HAS_TIP) row.tip = (double)rec.tip2 / 8.0;
  return row;
}

// Appends one finished hour, keeping the record dense from firstHour and at most the window long.
static void slopeAppendHour(SlopeSlot& slot, int32_t hour, const SlopeHourRec& rec)
{
  if (slot.count == 0)
  {
    slot.firstHour = hour;
  }
  else
  {
    const int32_t last = slot.firstHour + slot.count - 1;
    if (hour <= last) return; // cannot happen: hours are finished in order
    const int32_t gap = hour - last - 1;
    if (gap >= SLOPE_LOCAL_WINDOW_H)
    {
      slot.count = 0;
      slot.firstHour = hour;
      slot.truncated = true;
    }
    else
    {
      const int32_t need = slot.count + gap + 1 - SLOPE_LOCAL_WINDOW_H;
      if (need > 0)
      {
        memmove(slot.rows, slot.rows + need, (size_t)(slot.count - need) * sizeof(SlopeHourRec));
        slot.count -= need;
        slot.firstHour += need;
        slot.truncated = true;
      }
      for (int32_t g = 0; g < gap; g++) memset(&slot.rows[slot.count++], 0, sizeof(SlopeHourRec));
    }
  }
  slot.rows[slot.count++] = rec;
  slot.dirty = true;
}

// Takes one hour into the soil rule. True when the probe was out of the soil in that hour, or was last seen so.
static bool waterAdvance(water_left::Memory& m, const SlopeSlot& slot, const msv4_soil::Row& r, int line)
{
  using namespace msv4_soil;
  Vec<Hour> hours;
  Vec<Ctx> ctx;
  for (int t = r.hour - B::AIR_JUMP_HOURS; t <= r.hour; ++t)
  {
    const int k = t - slot.firstHour;
    const Row q = t == r.hour ? r : k >= 0 && k < slot.count ? slopeRowOf(t, slot.rows[k]) : Row{};
    Hour h;
    h.n = q.n; h.open = q.open; h.y = q.y; h.cm = q.cm; h.rsoil = q.rsoil;
    h.cs = soilCapacitance(q.cd, q.cm, m.air);
    hours.push_back(h);
    // A confirmed air hour resets m.start. Every observation since that
    // start has already passed isAir. Reclassifying the oldest of those
    // without its predecessor turns gradual drying into a removal.
    const bool knownSoil = t < r.hour && m.start >= 0 && t >= m.start;
    ctx.push_back(!located(h) ? GAP : knownSoil ? SOIL : isAir(hours, ctx, (int)hours.size()-1) ? AIR : SOIL);
  }
  const bool outside = ctx.back() == AIR || (ctx.back() == GAP && m.outside);
  water_left::advance(m, r, outside, line);
  return outside;
}

// The probe's air reference: the cloud's or an earlier one of its own, else the median of its first hours in air,
// else the default.
static double slopeAirCd(SlopeSlot& slot, const msv4_soil::Row* preview)
{
  using namespace msv4_soil;
  portENTER_CRITICAL(&slopeLocalMux);
  double air = slot.storedCdAir > 0 ? (double)slot.storedCdAir : NA;
  portEXIT_CRITICAL(&slopeLocalMux);
  if (!has(air) && (!has(slot.water.air) || slot.water.start < 0))
  {
    Vec<Row> rows;
    for (int k = 0; k < slot.count; ++k)
      if (slot.rows[k].n) rows.push_back(slopeRowOf(slot.firstHour + k, slot.rows[k]));
    if (preview) rows.push_back(*preview);
    const double learned = autoAirCd(rows);
    if (has(learned) && autoAirCdFinal(rows))
    {
      portENTER_CRITICAL(&slopeLocalMux);
      if (!(slot.storedCdAir > 0))
      {
        slot.storedCdAir = (float)learned;
        slot.cdAirLearned = true;
        slot.dirty = true;
      }
      air = slot.storedCdAir;
      portEXIT_CRITICAL(&slopeLocalMux);
    }
  }
  return has(air) ? air : DEFAULT_AIR_CD_PF;
}

// The last soil or air readings into `last`, newest last. 0 when the newest is too old to say anything about now.
static int slopeLastReadings(const SlopeSlot& slot, SlopeSample (&last)[3])
{
  portENTER_CRITICAL(&slopeLocalMux);
  const int count = slot.lastCount;
  memcpy(last, slot.last, sizeof(last));
  portEXIT_CRITICAL(&slopeLocalMux);
  return count && slopeUptimeMs() - last[count - 1].uptimeMs <= SLOPE_LOCAL_LAST_READING_MS ? count : 0;
}

// Takes the newest reading by itself into `soil`, a copy of the finished hours, as if it were the whole hour. False when it
// was in air, or there is none. The rules work in clock hours, so by themselves they notice a change only once it fills most of
// an hour. Nothing is kept from this: each reading is judged again, so a false one shows only until the next.
static bool slopeNewestInSoil(const SlopeSlot& slot, water_left::Memory& soil, int32_t nowHour, int line)
{
  SlopeSample last[3];
  const int count = slopeLastReadings(slot, last);
  return count && !waterAdvance(soil, slot, slopeRowOf(nowHour, slopeAggregate(last + count - 1, 1)), line);
}

// For a card that asks for water: whether the last readings already show a watering, 20 to 100 minutes before the hours do.
// One reading is enough for a watering the soil rule would find, and two of the last three for the smaller climb that restarts
// the days timer.
static bool slopeWateredJustNow(const SlopeSlot& slot, water_left::Memory& soil, int32_t nowHour, int line, bool timer)
{
  using namespace msv4_soil;
  if (!slopeNewestInSoil(slot, soil, nowHour, line)) return false;
  if (soil.wet == nowHour) return true;
  SlopeSample last[3];
  if (!timer || slopeLastReadings(slot, last) < 3) return false;
  for (const SlopeSample& p : last) if (p.rsoilDeci >= SLOPE_LOCAL_RSOIL_OPEN_DECIOHM) return false;
  return water_timer::climbed(water_timer::middle(last[0].moisture, last[1].moisture, last[2].moisture), slot.timerHour,
                              slot.firstHour + slot.count - 1, [&](int32_t hour) {
    const int k = hour - slot.firstHour;
    return k >= 0 && k < slot.count ? slopeRowOf(hour, slot.rows[k]).y : NA;
  });
}

// Runs the soil rule and the timer for one slot: the finished hours are kept, the hour in progress only shows, on a
// copy, so one packet cannot move either for good. Both always run, so a card can switch between them.
static void slopeRunSlot(int s, int32_t nowHour, const SlopeSample* current, int currentCount)
{
  using namespace msv4_soil;
  SlopeSlot& slot = slopeSlots[s];
  portENTER_CRITICAL(&cardSettingsMux);
  const uint8_t lineSetting = cardWaterLinePercent[slot.sensorId];
  const uint8_t waterDays = cardWaterDays[slot.sensorId];                       // the days timer, 0 = the soil rule
  portEXIT_CRITICAL(&cardSettingsMux);
  const int line = water_left::threshold(lineSetting);                          // the card's reminder line
  Row preview;
  if (currentCount) preview = slopeRowOf(nowHour, slopeAggregate(current, currentCount));
  auto& soil = slot.water;
  // A card saved before the timer ran in soil mode: start from what the soil rule knows.
  water_timer::Clock timer{slot.timerHour, slot.timerPeak};
  if (timer.origin < 0) timer = {std::max(soil.start, soil.wet), NA};
  const double air = slopeAirCd(slot, currentCount ? &preview : nullptr);
  if (soil.air != air)
  {
    soil = water_left::Memory{};
    soil.air = air;
    slot.dirty = true;
  }
  const int oldLine = soil.line;
  for (int k = std::max<int32_t>(0, soil.hour + 1 - slot.firstHour); k < slot.count; ++k)
  {
    if (!slot.rows[k].n) continue;
    const int32_t before = soil.hour;
    const bool outside = waterAdvance(soil, slot, slopeRowOf(slot.firstHour + k, slot.rows[k]), line);
    timer = water_timer::follow(timer, before, slot.firstHour + k, outside);
  }
  water_left::decide(soil, line);
  auto moistureAt = [&](int32_t hour) {
    if (currentCount && hour == nowHour) return preview.y;
    const int k = hour - slot.firstHour;
    return k >= 0 && k < slot.count ? slopeRowOf(hour, slot.rows[k]).y : NA;
  };
  timer = water_timer::latest(timer, soil, slot.firstHour, slot.firstHour + slot.count - 1, moistureAt);
  const bool samePeak = has(timer.peak) ? timer.peak == slot.timerPeak : !has(slot.timerPeak);
  if (oldLine != line || timer.origin != slot.timerHour || !samePeak) slot.dirty = true;
  slot.timerHour = timer.origin;
  slot.timerPeak = (float)timer.peak;

  auto view = soil;
  if (currentCount)
  {
    const bool outside = waterAdvance(view, slot, preview, line);
    timer = water_timer::latest(water_timer::follow(timer, soil.hour, nowHour, outside), view, slot.firstHour, nowHour, moistureAt);
  }
  Status st = water_left::status(view, nowHour, line);
  if (waterDays) st = water_timer::status(st, timer.origin, waterDays, nowHour);
  bool fromNewest = currentCount == 1 && soil.start < 0;   // the first soil reading of a new pot
  if (st.ready && st.verdict != msv4_soil::OK)
  {
    view = soil;
    fromNewest = slopeWateredJustNow(slot, view, nowHour, line, waterDays != 0);
    if (fromNewest)
    {
      st = water_left::status(view, nowHour, line);
      if (waterDays) st = water_timer::status(st, nowHour, waterDays, nowHour);
    }
  }
  else if (st.outOfSoil)
  {
    // Put into a pot since: the hour still holds more air than soil. Out of the soil means a new pot, so nothing of the old one
    // shows, and the count starts now.
    view = water_left::Memory{};
    view.air = soil.air;
    fromNewest = slopeNewestInSoil(slot, view, nowHour, line);
    if (fromNewest)
    {
      st = water_left::status(view, nowHour, line);
      if (waterDays) st = water_timer::status(st, nowHour, waterDays, nowHour);
    }
  }
  st.cdAirDefault = !(slot.storedCdAir > 0);
  int32_t dry = 0, wet = 0;
  const bool bounds = slot.latestDisplayValid &&
      msv4_soil::slopeBounds(st, (double)slot.latestDisplayMoisture, dry, wet);
  AutoCalState answer;
  answer.ready = st.ready && bounds;
  if (answer.ready)
  {
    answer.verdict = st.verdict == msv4_soil::OK ? WaterVerdict::Ok
      : st.verdict == WATER_NOW ? WaterVerdict::WaterNow : WaterVerdict::Overdue;
    // 0 % is only ever said with an alert.
    if (has(st.waterLeft))
      answer.waterLeft = (int16_t)std::lround(std::max(st.verdict == msv4_soil::OK ? 1.0 : 0.0, std::min(100.0, st.waterLeft)));
  }
  answer.dryBound = answer.ready ? dry : 0;
  answer.wetBound = answer.ready ? wet : 0;
  answer.region = answer.ready;
  answer.uncertain = st.uncertain || (st.ready && !bounds);
  answer.outOfSoil = !st.ready && st.outOfSoil;
  answer.soonerThanUsual = false;
  answer.daysSinceLastWatering = msv4_soil::has(st.hoursSinceWatering) ? (float)(st.hoursSinceWatering / 24.0) : -1.0f;
  answer.lastWateredAtMs = -1.0;
  portENTER_CRITICAL(&historyQueueMux);
  const uint64_t anchorEpochMs = cloudTimeAnchorEpochMs;
  const uint32_t anchorMillis = cloudTimeAnchorMillis;
  portEXIT_CRITICAL(&historyQueueMux);
  if (msv4_soil::has(st.lastWateredHour) && anchorEpochMs != 0)
  {
    // The local clock and the cloud's both run at the receiver's rate: line them up at this moment.
    const int64_t uptime = slopeUptimeMs();
    const double epochNow = (double)anchorEpochMs + (double)(uint32_t)(millis() - anchorMillis);
    answer.lastWateredAtMs = epochNow - (double)(slopeLocalMsAt(uptime) - (int64_t)st.lastWateredHour * 3600000LL);
  }
  answer.pulledAtMillis = max(1UL, (unsigned long)millis());
  portENTER_CRITICAL(&slopeLocalMux);
  slot.answer = answer;
  slot.hasAnswer = true;
  slot.reason = st.reason;
  slot.verdict = st.ready ? st.verdict : msv4_soil::LEARNING;
  slot.percent = (float)st.percent;
  slot.waterLeft = (float)st.waterLeft;
  slot.level = (float)st.level;
  slot.ranLine = lineSetting;
  slot.ranDays = waterDays;
  slot.cdAirUsed = (float)st.cdAir;
  slot.cdAirDefault = st.cdAirDefault;
  slot.hoursInRecord = slot.count;
  slot.fromNewest = fromNewest;
  slot.judging = false;
  portEXIT_CRITICAL(&slopeLocalMux);
}

// The cloud only supplies the timestamp of an explicit calibration reset.
// Apply it once on the owner task, never while another core saves the file.
void slopeRequestReset(uint8_t sensorId, uint32_t resetAt)
{
  if (!slopeLocalReady || !resetAt) return;
  portENTER_CRITICAL(&slopeLocalMux);
  const int s = slopeFindSlot(sensorId);
  if (s >= 0 && resetAt > slopeSlots[s].resetAt && resetAt > slopeSlots[s].requestedReset)
    slopeSlots[s].requestedReset = resetAt;
  portEXIT_CRITICAL(&slopeLocalMux);
}

// Whether the card's reminder settings are not the ones its answer was worked out with. The tick asks, so a change from
// the phone page or the cloud needs no signal of its own.
static bool slopeSettingsChanged(const SlopeSlot& slot)
{
  portENTER_CRITICAL(&cardSettingsMux);
  const bool changed = slot.ranLine != cardWaterLinePercent[slot.sensorId] || slot.ranDays != cardWaterDays[slot.sensorId];
  portEXIT_CRITICAL(&cardSettingsMux);
  return slot.hasAnswer && changed;
}

// "Learn this pot again", with slopeLocalMux held and the real time known. Forgets everything before the reset and keeps the
// hours since: a receiver that was offline can hear of a reset days after it was made, and those hours hold the new pot's
// watering. The caller runs both rules over them again.
static void slopeApplyReset(SlopeSlot& slot)
{
  slot.resetAt = slot.requestedReset;
  slot.dirty = true;
  // On the local clock. The stamp is in whole seconds, so readings of that second count as before it, and the hour it was
  // made in goes too: it holds readings of both pots.
  const int64_t since = ((int64_t)slot.resetAt + 1) * 1000LL - slopeUtcOffsetMs;
  const int64_t firstWholeHour = (since + 3599999LL) / 3600000LL;
  const uint16_t old = (uint16_t)std::max<int64_t>(0, std::min<int64_t>(slot.count, firstWholeHour - slot.firstHour));
  // 2026-12-24: one from before the oldest hour on record has nothing to clear (sensor 11's of 10-15 would have wiped its
  // record of 12-12 on). A record already cut at its window may still carry an older reference, so that is rebuilt.
  if (slot.count > 0 && old == 0 && !slot.truncated) return;
  const bool keepTimer = slot.count > 0 && old == 0 && (int64_t)slot.timerHour * 3600000LL >= since;
  if (slot.count == 0 || old > 0) slot.truncated = false;   // nothing since the reset is missing
  slot.count -= old;
  slot.firstHour += old;
  memmove(slot.rows, slot.rows + old, (size_t)slot.count * sizeof(SlopeHourRec));
  uint8_t oldSamples = 0;
  while (oldSamples < slot.sampleCount && slopeLocalMsAt(slot.samples[oldSamples].uptimeMs) < since) oldSamples++;
  slot.sampleCount -= oldSamples;
  memmove(slot.samples, slot.samples + oldSamples, slot.sampleCount * sizeof(SlopeSample));
  slot.water = water_left::Memory{};
  slot.lastCount = 0;
  if (keepTimer) return;
  slot.timerHour = -1;
  slot.timerPeak = NAN;
}

extern volatile bool sensorDataDirty; // display/CardSlots.h

// The slope task folds finished hours, runs the rule every 10 minutes and saves. It also runs it at once after a reset, a new
// setting, or a reading that may end an alert or give the card its number.
void slopeLocalTick()
{
  if (!slopeLocalReady || slopeSlots == nullptr) return;
  const uint32_t nowMs = millis();
  const int64_t uptime = slopeUptimeMs();
  if (!slopeClockResolved) slopeResolveClock(uptime);
  if (!slopeClockResolved) return;
  slopeKeepUtc(uptime);
  const int32_t nowHour = slopeHourOf(slopeLocalMsAt(uptime));
  const bool runDue = slopeLastRunMs == 0 || nowMs - slopeLastRunMs >= SLOPE_LOCAL_RUN_INTERVAL_MS;

  static SlopeSample local[SLOPE_LOCAL_SAMPLE_CAP];
  for (int s = 0; s < SLOPE_LOCAL_SLOTS; s++)
  {
    // Take the readings out under the lock; aggregate, run and save outside it.
    int count = 0;
    bool used = false;
    bool atOnce = false;
    portENTER_CRITICAL(&slopeLocalMux);
    used = slopeSlots[s].used;
    if (used)
    {
      SlopeSlot& slot = slopeSlots[s];
      // Held until the time is known: the reset is in UTC, the hours are not.
      if (slot.requestedReset > slot.resetAt && slopeUtcOffsetMs != 0)
      {
        slopeApplyReset(slot);
        atOnce = true;
      }
      if (slot.judgeNow)
      {
        slot.judgeNow = false;
        slot.judging = true;   // until slopeRunSlot() has the answer
        atOnce = true;
      }
      count = slopeSlots[s].sampleCount;
      memcpy(local, slopeSlots[s].samples, sizeof(SlopeSample) * count);
    }
    portEXIT_CRITICAL(&slopeLocalMux);
    if (!used) continue;
    atOnce |= slopeSettingsChanged(slopeSlots[s]);
    // Fold every finished hour (readings come in uptime order).
    int k = 0;
    bool folded = false;
    while (k < count)
    {
      const int32_t hour = slopeHourOf(slopeLocalMsAt(local[k].uptimeMs));
      if (hour >= nowHour) break;
      int end = k;
      while (end < count && slopeHourOf(slopeLocalMsAt(local[end].uptimeMs)) == hour) end++;
      SlopeHourRec rec = slopeAggregate(local + k, end - k);
      portENTER_CRITICAL(&slopeLocalMux);
      slopeAppendHour(slopeSlots[s], hour, rec);
      portEXIT_CRITICAL(&slopeLocalMux);
      k = end;
      folded = true;
    }
    if (k > 0)
    {
      // Drop the folded readings; keep any that arrived meanwhile.
      portENTER_CRITICAL(&slopeLocalMux);
      SlopeSlot& slot = slopeSlots[s];
      const int remaining = slot.sampleCount - k;
      memmove(slot.samples, slot.samples + k, sizeof(SlopeSample) * remaining);
      slot.sampleCount = remaining;
      portEXIT_CRITICAL(&slopeLocalMux);
    }
    if (!runDue && !folded && !atOnce) continue;
    slopeRunSlot(s, nowHour, local + k, count - k);
    if (atOnce) sensorDataDirty = true;
    if (slopeSlots[s].dirty)
    {
      // Cleared before the save so a change made meanwhile re-marks it; put back if the save failed.
      slopeSlots[s].dirty = false;
      if (!slopeSaveSlot(slopeSlots[s])) slopeSlots[s].dirty = true;
      else {
        portENTER_CRITICAL(&slopeLocalMux);
        slopeSlots[s].savedResetAt = slopeSlots[s].resetAt;
        portEXIT_CRITICAL(&slopeLocalMux);
      }
    }
  }
  if (runDue) slopeLastRunMs = nowMs == 0 ? 1 : nowMs;
  if (slopeLastClockSaveMs == 0 || nowMs - slopeLastClockSaveMs >= SLOPE_LOCAL_CLOCK_SAVE_MS)
  {
    slopeSaveClock(slopeLocalMsAt(uptime));
    slopeLastClockSaveMs = nowMs == 0 ? 1 : nowMs;
  }
}

// The receiver's own answer for a sensor, when it has one.
bool slopeLocalAnswer(uint8_t sensorId, AutoCalState& out)
{
  if (!slopeLocalReady || slopeSlots == nullptr) return false;
  bool found = false;
  uint16_t reading = 0;
  msv4_soil::Status st;
  portENTER_CRITICAL(&slopeLocalMux);
  const int s = slopeFindSlot(sensorId);
  if (s >= 0 && slopeSlots[s].hasAnswer)
  {
    const SlopeSlot& slot = slopeSlots[s];
    out = slot.answer;
    st.ready = out.ready;
    st.percent = slot.percent;
    st.verdict = (msv4_soil::State)slot.verdict;
    reading = slot.latestDisplayMoisture;
    found = true;
  }
  portEXIT_CRITICAL(&slopeLocalMux);
  // A packet can change the displayed number between ten-minute updates.
  // Keep the encoded bounds anchored to it, so a page that reads only
  // them cannot flip while the local decision is unchanged.
  if (found && st.ready)
  {
    int32_t dry, wet;
    if (msv4_soil::slopeBounds(st, reading, dry, wet))
    {
      out.dryBound = dry;
      out.wetBound = wet;
    }
    else
    {
      out.ready = out.region = false;
      out.uncertain = true;
      out.verdict = WaterVerdict::None;
      out.waterLeft = -1;
    }
  }
  return found;
}

// For /data: what the receiver worked out, and whether the card is showing it.
void slopeLocalDescribe(uint8_t sensorId, bool shown, JsonObject out)
{
  if (!slopeLocalReady || slopeSlots == nullptr) return;
  // A few fields, not the slot: its readings array is kilobytes and this runs on the web task.
  struct
  {
    uint16_t count;
    uint32_t savedResetAt;
    bool truncated;
    uint8_t sampleCount;
    float msPerWake;
    bool hasAnswer;
    AutoCalState answer;
    uint8_t reason;
    uint8_t verdict;
    float waterLeft;
    float level;
    float cdAirUsed;
    bool cdAirDefault;
    bool cdAirLearned;
  } copy;
  bool found = false;
  portENTER_CRITICAL(&slopeLocalMux);
  const int s = slopeFindSlot(sensorId);
  if (s >= 0)
  {
    const SlopeSlot& slot = slopeSlots[s];
    copy.count = slot.count;
    copy.savedResetAt = slot.savedResetAt;
    copy.truncated = slot.truncated;
    copy.sampleCount = slot.sampleCount;
    copy.msPerWake = slot.msPerWake;
    copy.hasAnswer = slot.hasAnswer;
    copy.answer = slot.answer;
    copy.reason = slot.reason;
    copy.verdict = slot.verdict;
    copy.waterLeft = slot.waterLeft;
    copy.level = slot.level;
    copy.cdAirUsed = slot.cdAirUsed;
    copy.cdAirDefault = slot.cdAirDefault;
    copy.cdAirLearned = slot.cdAirLearned;
    found = true;
  }
  portEXIT_CRITICAL(&slopeLocalMux);
  if (!found) return;
  JsonObject local = out.createNestedObject("receiverSlope");
  local["shown"] = shown;
  local["waterRuleVersion"] = 4; // independent of the unchanged V3 checkpoint format
  local["hours"] = copy.count;
  if (copy.savedResetAt) local["savedResetAt"] = copy.savedResetAt;
  local["truncated"] = copy.truncated;
  local["waiting"] = copy.sampleCount;
  local["clock"] = !slopeClockResolved ? "waiting" : slopeClockFrom == SlopeClockFrom::Time ? "time"
      : slopeClockFrom == SlopeClockFrom::Probe ? "probe" : "zero";
  local["timeOffMin"] = (long)(slopeClockOutageMs / 60000LL);
  if (copy.msPerWake > 0) local["msPerWake"] = copy.msPerWake;
  if (!copy.hasAnswer) return;
  local["reason"] = msv4_soil::reasonText((msv4_soil::Reason)copy.reason);
  local["verdict"] = copy.answer.ready ? msv4_soil::stateText((msv4_soil::State)copy.verdict) : nullptr;
  if (!isnan(copy.waterLeft)) local["waterLeft"] = copy.waterLeft;
  if (!isnan(copy.level)) local["level"] = copy.level;
  if (!isnan(copy.cdAirUsed)) local["cdAir"] = copy.cdAirUsed;
  // learned: from this probe's own first hours in air; cloud: sent by the cloud; default: DEFAULT_AIR_CD_PF
  local["cdAirSource"] = isnan(copy.cdAirUsed) ? "none" : copy.cdAirDefault ? "default" :
                        copy.cdAirLearned ? "learned" : "cloud";
  local["ready"] = copy.answer.ready;
  local["uncertain"] = copy.answer.uncertain;
  local["outOfSoil"] = copy.answer.outOfSoil;
  local["daysSinceLastWatering"] = copy.answer.daysSinceLastWatering;
}

const uint32_t SLOPE_LOCAL_TASK_STACK_BYTES = 12288;
void slopeLocalTask(void*)
{
  slopeTaskHandle = xTaskGetCurrentTaskHandle();
  for (;;)
  {
    const uint32_t started = millis();
    const uint32_t lastRunBefore = slopeLastRunMs;
    slopeLocalTick();
    if (slopeLastRunMs != lastRunBefore)
    {
      // A new answer: let the cards and /data pick it up.
      sensorDataDirty = true;
      Serial.printf("[Treebeard slope] ran in %lu ms\n", (unsigned long)(millis() - started));
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));   // slopeLocalIngest() wakes it early
  }
}
