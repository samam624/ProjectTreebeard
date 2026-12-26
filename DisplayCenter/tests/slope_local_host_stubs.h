// Just enough of the ESP32 Arduino environment for SlopeLocal.h to compile and run on the host
// (slope_local_host_test.cpp): an in-memory LittleFS, a settable clock, and the few receiver types and
// globals SlopeLocal.h reads. Field names match Treebeard_ESP32_Display_Runtime.ino.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

using std::isnan;

// The ESP32 headers put these names in the global scope (rom/ets_sys.h), so "OK" alone does not compile there.
typedef enum { OK = 0, FAIL, PENDING, BUSY, CANCEL } STATUS;

// ---- clock
inline int64_t fakeUptimeUs = 0;
inline int64_t esp_timer_get_time() { return fakeUptimeUs; }
inline uint32_t millis() { return (uint32_t)(fakeUptimeUs / 1000); }
template <class A, class B> inline auto max(A a, B b) -> decltype(a + b) { return a > b ? a : b; }

// ---- FreeRTOS / heap
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
inline void* heap_caps_calloc(size_t n, size_t size, int) { return calloc(n, size); }
inline void vTaskDelay(int) {}
#define pdMS_TO_TICKS(x) (x)

// ---- Serial
struct HostSerial
{
  bool quiet = true;
  void println(const char* s) { if (!quiet) printf("%s\n", s); }
  void printf(const char* fmt, ...)
  {
    if (quiet) return;
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
  }
};
inline HostSerial Serial;

// ---- LittleFS in memory
#define FILE_READ "r"
#define FILE_WRITE "w"
inline std::map<std::string, std::vector<uint8_t>> hostFiles;
// Fault injection for slopeSaveSlot()/slopeSaveClock():
inline bool hostRenameFails = false;       // rename() returns false, the receiver keeps running
inline bool hostPowerCutAtRename = false;  // power is cut as rename() is reached: it never happens
inline bool hostPoweredOff = false;        // after the cut nothing more reaches the flash
inline int hostRenames = 0;
inline std::string hostFaultTarget;        // only a rename onto this path is faulted ("" = any)
struct File
{
  std::string path;
  bool writing = false;
  bool valid = false;
  size_t pos = 0;
  explicit operator bool() const { return valid; }
  size_t read(uint8_t* buf, size_t len)
  {
    const std::vector<uint8_t>& data = hostFiles[path];
    const size_t n = std::min(len, data.size() - std::min(pos, data.size()));
    memcpy(buf, data.data() + pos, n);
    pos += n;
    return n;
  }
  size_t size() const { return hostFiles[path].size(); }
  size_t write(const uint8_t* buf, size_t len)
  {
    if (hostPoweredOff) return len;
    std::vector<uint8_t>& data = hostFiles[path];
    data.insert(data.end(), buf, buf + len);
    return len;
  }
  void close() {}
};
struct HostLittleFS
{
  bool exists(const char* p) { return hostFiles.count(p) != 0; }
  File open(const char* p, const char* mode)
  {
    File f;
    f.path = p;
    if (strcmp(mode, FILE_WRITE) == 0) { if (!hostPoweredOff) hostFiles[p].clear(); f.valid = true; f.writing = true; }
    else f.valid = hostFiles.count(p) != 0;
    return f;
  }
  bool remove(const char* p) { return hostPoweredOff ? true : hostFiles.erase(p) != 0; }
  bool rename(const char* a, const char* b)
  {
    if (hostPoweredOff) return true;
    const bool target = hostFaultTarget.empty() || hostFaultTarget == b;
    if (hostPowerCutAtRename && target) { hostPoweredOff = true; return true; }
    if (target) hostRenames++;
    if (hostRenameFails && target) return false;
    auto it = hostFiles.find(a);
    if (it == hostFiles.end()) return false;
    hostFiles[b] = it->second;
    hostFiles.erase(a);
    return true;
  }
};
inline HostLittleFS LittleFS;

// ---- ArduinoJson: accepts and ignores what slopeLocalDescribe() writes
struct JsonObject
{
  struct Sink { template <class T> Sink& operator=(const T&) { return *this; } };
  JsonObject createNestedObject(const char*) { return JsonObject(); }
  Sink operator[](const char*) { return Sink(); }
};

// ---- receiver types and globals SlopeLocal.h reads (Treebeard_ESP32_Display_Runtime.ino)
const uint8_t MAX_SENSOR_ID = 16;
const uint32_t MSV4_RSOIL_MASK = 0x00FFFFFFUL;
static inline uint16_t msv4CmDeciPf(uint32_t packed) { return (uint16_t)(packed & 0xFFFFUL); }
static inline uint16_t msv4CdCentiPf(uint32_t packed) { return (uint16_t)(packed >> 16); }

enum class WaterVerdict : uint8_t { None, Ok, WaterNow, Overdue };
struct AutoCalState
{
  bool ready = false;
  WaterVerdict verdict = WaterVerdict::None;
  int16_t waterLeft = -1;
  int dryBound = 0;
  int wetBound = 0;
  float daysSinceLastWatering = -1.0f;
  double lastWateredAtMs = -1.0;
  uint32_t pulledAtMillis = 0;
  bool dryBoundTrendingLower = false;
  bool uncertain = false;
  bool outOfSoil = false;
  bool soonerThanUsual = false;
  bool region = false;
};

struct SensorReading
{
  uint32_t wake = 0;
  uint16_t moisture = 0;
  uint16_t measuredMoisture = 0;
  bool hasRaw = false;
  bool wideRaw = false;
  bool msv4 = false;
  uint8_t tankPhase = 0;
  uint32_t rawFdcCounts = 0;
  uint32_t rawBareTankFdcCounts = 0;
  bool boardTempValid = false;
  int16_t rawBoardTempQuarterC = 0;
};

inline portMUX_TYPE historyQueueMux = 0;
// 2026-12-15: each plant's water-now line from its card (the sketch's cacheTemperatureCompensationModes)
inline portMUX_TYPE temperatureCompensationMux = 0;
inline uint8_t cardWaterLinePercent[MAX_SENSOR_ID + 1] = {};
inline uint8_t cardWaterDays[MAX_SENSOR_ID + 1] = {};   // 2026-12-17 watering timer
inline uint64_t cloudTimeAnchorEpochMs = 0;
inline uint32_t cloudTimeAnchorMillis = 0;
inline volatile bool sensorDataDirty = false;
// The cloud's or a phone's time, as the offset from esp_timer; 0 = not told this boot.
inline int64_t hostLiveClockOffsetMs = 0;
inline bool liveClockUtcMs(uint64_t& utcMs)
{
  if (hostLiveClockOffsetMs == 0) return false;
  utcMs = (uint64_t)(fakeUptimeUs / 1000 + hostLiveClockOffsetMs);
  return true;
}
