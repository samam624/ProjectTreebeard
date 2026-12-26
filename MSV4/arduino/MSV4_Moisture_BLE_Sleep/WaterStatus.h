// The receiver's WATER NOW answer, as the probe hears it (2026-12-12).
//
// The probe cannot work the answer out for itself: the slope rule needs weeks of hourly medians, a
// restart would lose them, and a second copy of the rule could disagree with the display. So the
// receiver, which already holds the answer it shows on the card (the cloud's, or its own rule when
// there is no cloud), broadcasts it for a few seconds after it hears an MSV4 probe, and the probe
// listens for a moment once its own advertising window has closed.
//
// Plain C++ with no Arduino dependency: MSV4/tests/test_msv4_water_blink.py compiles exactly this
// file on the host, together with the receiver's writer.
//
// THE PACKET IS AN ABI with DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/
// src/ble/WaterBeacon.h.
// Change one side, change the other. Manufacturer data of a non-connectable advertisement:
//   [0-1]  company ID 0xFFFF, LE
//   [2-5]  magic "TBWS" (Treebeard water status), distinct from "MSV2", "MSV3" and "TBCM"
//   [6]    layout version, 2 (1 had no byte 11 and was never on a deployed probe or receiver)
//   [7-8]  known mask, LE: bit (sensorId - 1) = the receiver has an answer for that sensor
//   [9-10] water mask, LE: same bits, 1 = its card says WATER NOW (overdue included)
//   [11]   flags: bit0 = quiet hours, keep the LED dark. The receiver has the clock, the probe not.
//
// It is NOT authenticated. Anything in radio range can send one, so it may only ever work a light:
// never let it change what the probe measures, sends, or allows.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace water_status
{
constexpr uint16_t COMPANY_ID = 0xFFFF;
constexpr uint8_t MAGIC[4] = {'T', 'B', 'W', 'S'};
constexpr uint8_t LAYOUT = 2;
constexpr size_t PACKET_LEN = 12;
constexpr uint8_t FLAG_QUIET = 0x01;
constexpr uint8_t MAX_SENSOR_ID = 16;
constexpr uint8_t AD_TYPE_MANUFACTURER = 0xFF;

enum class Answer : uint8_t { None, Ok, WaterNow, WaterNowQuiet };

// What one received advertisement says about this sensor. `data` is whatever was on the air, from
// any device in range, so every length is checked before it is used. Bluefruit's own
// BLEScanner::parseReportByType() is NOT used: it subtracts an unchecked AD length from a uint8_t,
// so one malformed advertisement walks it past the end of the buffer.
inline Answer parseAdvertisement(const uint8_t* data, size_t len, uint8_t sensorId)
{
  if (data == nullptr || sensorId == 0 || sensorId > MAX_SENSOR_ID) return Answer::None;
  size_t at = 0;
  while (at + 2 <= len)
  {
    const size_t adLen = data[at];               // type byte + value
    if (adLen == 0 || adLen > len - at - 1) return Answer::None;
    if (data[at + 1] == AD_TYPE_MANUFACTURER && adLen - 1 == PACKET_LEN)
    {
      const uint8_t* p = data + at + 2;
      if ((uint16_t)(p[0] | (p[1] << 8)) == COMPANY_ID && memcmp(p + 2, MAGIC, sizeof(MAGIC)) == 0 &&
          p[6] == LAYOUT)
      {
        const uint16_t known = (uint16_t)(p[7] | (p[8] << 8));
        const uint16_t water = (uint16_t)(p[9] | (p[10] << 8));
        const uint16_t bit = (uint16_t)(1U << (sensorId - 1));
        if (!(known & bit)) return Answer::None;
        if (!(water & bit)) return Answer::Ok;
        return (p[11] & FLAG_QUIET) ? Answer::WaterNowQuiet : Answer::WaterNow;
      }
    }
    at += adLen + 1;
  }
  return Answer::None;
}

// Wakes below are REPORTING wakes: one every ten minutes in production.
constexpr uint8_t HOLD_WAKES = 6;         // a WATER NOW is believed this long without hearing it again
constexpr uint8_t MISSES_TO_BACK_OFF = 3; // this many wakes in a row without an answer...
constexpr uint8_t BACK_OFF_EVERY = 6;     // ...and it listens only every 6th wake until one comes
// If the probe died while it was listening, it does not listen again for this long (a day).
constexpr uint8_t FAULT_HOLD_WAKES = 144;
// Strictly above: the maintainer's gate (2026-12-12), on this wake's own battery reading.
constexpr float MIN_BATTERY_MV = 3800.0f;
// The pattern: a group of three blinks this often all the way through the sleep, because a light
// that shows for half a second every ten minutes is never seen. The LED shares its rail with the
// front end, and blinking just before a sweep made the sweep noisy (262165), so it stops early.
constexpr uint32_t BLINK_EVERY_MS = 15000;
constexpr uint32_t BLINK_PAUSE_MS = 30000;

// With `gone` ms of a `total` ms sleep behind it: may another group and its rest still begin, and
// leave the pause before the next wake?
inline bool groupFits(uint32_t gone, uint32_t total)
{
  return total > BLINK_PAUSE_MS + BLINK_EVERY_MS && gone <= total - BLINK_PAUSE_MS - BLINK_EVERY_MS;
}

struct Link
{
  uint8_t hold = 0;       // wakes the last WATER NOW is still believed for
  bool quiet = false;     // that answer came with the quiet-hours flag
  uint8_t misses = 0;     // wakes in a row that listened and got no answer; saturates
  uint8_t skip = 0;       // wakes to sit out before listening again
  uint8_t faultHold = 0;  // wakes left before listening is allowed again after a fault
  uint16_t answers = 0;   // since boot; saturate
  uint16_t silences = 0;
};

inline bool batteryAllows(bool vbatOk, float vbatMv) { return vbatOk && vbatMv > MIN_BATTERY_MV; }

// Once per reporting wake. True = listen now, then report what was heard with heard().
// A wake that does not listen ages the last answer instead.
inline bool wantsToListen(Link& s, bool batteryOk)
{
  bool listen = batteryOk;
  if (s.faultHold > 0)
  {
    s.faultHold--;
    listen = false;
  }
  else if (listen && s.skip > 0)
  {
    s.skip--;
    listen = false;
  }
  if (!listen && s.hold > 0) s.hold--;
  return listen;
}

inline void heard(Link& s, Answer a)
{
  if (a == Answer::None)
  {
    if (s.silences < 0xFFFF) s.silences++;
    if (s.misses < 0xFF) s.misses++;
    if (s.misses >= MISSES_TO_BACK_OFF) s.skip = BACK_OFF_EVERY - 1;
    if (s.hold > 0) s.hold--;
    return;
  }
  if (s.answers < 0xFFFF) s.answers++;
  s.misses = 0;
  s.skip = 0;
  s.hold = a == Answer::Ok ? 0 : HOLD_WAKES;
  s.quiet = a == Answer::WaterNowQuiet;
}

inline bool shouldBlink(const Link& s, bool batteryOk) { return batteryOk && s.hold > 0 && !s.quiet; }
} // namespace water_status
