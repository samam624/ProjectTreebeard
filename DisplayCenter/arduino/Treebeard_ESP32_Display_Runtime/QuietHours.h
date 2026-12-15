// The hours the receiver makes no sound, and the hours the probes' LEDs stay dark (2026-12-12).
//
// The receiver gets UTC from the cloud and has no time zone, so US Pacific time is worked out here:
// UTC-8, or UTC-7 from 2:00 on the second Sunday of March to 2:00 on the first Sunday of November.
// A receiver anywhere else needs this file changed.
//
// Plain C++ with no Arduino dependency: DisplayCenter/scripts/verify_quiet_hours.mjs compiles
// exactly this file on the host and compares it with the host's own America/Los_Angeles.
#pragma once

#include <stdint.h>

namespace quiet_hours
{
// Minutes after local midnight; start inclusive, end exclusive; both windows run past midnight.
constexpr int SOUND_START = 20 * 60;  // the maintainer, 2026-12-12: "muted from 8pm to 10am"
constexpr int SOUND_END = 10 * 60;
constexpr int LED_START = 22 * 60;
constexpr int LED_END = 8 * 60;

// Days from 1970-01-01 to the first of a month, proleptic Gregorian.
inline int64_t daysToMonth(int year, int month)
{
  const int y = month <= 2 ? year - 1 : year;
  const int m = month <= 2 ? month + 9 : month - 3;
  const int64_t era = y / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * m + 2) / 5;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// The day number of the nth Sunday of a month. 1970-01-01 was a Thursday.
inline int64_t nthSunday(int year, int month, int n)
{
  const int64_t first = daysToMonth(year, month);
  const int weekday = (int)((first + 4) % 7);  // 0 = Sunday
  return first + (7 - weekday) % 7 + 7 * (n - 1);
}

inline int localMinuteOfDay(uint64_t utcMs)
{
  const int64_t s = (int64_t)(utcMs / 1000);
  int year = 1970 + (int)(s / 31556952);       // right, or one off at a year's edge, where it is winter
  const int64_t summerStart = nthSunday(year, 3, 2) * 86400 + 10 * 3600;  // 02:00 PST
  const int64_t summerEnd = nthSunday(year, 11, 1) * 86400 + 9 * 3600;    // 02:00 PDT
  const int64_t local = s - (s >= summerStart && s < summerEnd ? 7 : 8) * 3600;
  return (int)((local % 86400) / 60);
}

inline bool inWindow(int minute, int start, int end)
{
  return start <= end ? minute >= start && minute < end : minute >= start || minute < end;
}

inline bool soundMuted(uint64_t utcMs) { return inWindow(localMinuteOfDay(utcMs), SOUND_START, SOUND_END); }
inline bool ledDark(uint64_t utcMs) { return inWindow(localMinuteOfDay(utcMs), LED_START, LED_END); }
} // namespace quiet_hours
