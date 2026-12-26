// The days timer: a card with moisture.waterDays reminds after that many days without water, whatever the soil does.
//
// 2026-12-23 (maintainer): any watering restarts it, and rain that keeps the soil soaked holds it full.
//   1. The count starts when the probe goes into the soil, and again after a silence that may mean another pot.
//   2. It restarts at each watering the soil rule finds (WaterLeft.h), and when the moisture number climbs RISE within
//      RISE_H hours, which catches a small watering or a slow soak.
//   3. After either, it holds while the number stays within HOLD of its highest since.
//   4. WATER NOW after the set days, OVERDUE two days later.
// It runs for every probe, so a card switched to days shows the real count at once. SlopeLocal.h keeps one number per
// probe on flash, the hour the count starts from: a watering can be older than the 30 days of hours it keeps.
#pragma once
#include "WaterLeft.h"

namespace water_timer {
using namespace msv4_soil;

constexpr double HOLD = 430;
constexpr double RISE = 800;
constexpr int RISE_H = 24;
constexpr int OVERDUE_AFTER_H = 48;

// One finished hour. `origin` is the hour the count starts from, -1 = not in soil.
inline int32_t follow(int32_t origin, int32_t previousHour, int32_t hour, bool outside) {
  if (outside) return -1;
  const bool longSilence = previousHour >= 0 && hour - previousHour > B::MAX_GAP_H + 1;
  return origin < 0 || longSilence ? hour : origin;
}

// Moves the origin to the last watering, soak or soaked hour among the hours still kept. `moistureAt(hour)` is NaN
// for an hour without a soil reading.
template <class MoistureAt>
int32_t latest(int32_t origin, const water_left::Memory& soil, int32_t firstHour, int32_t lastHour, MoistureAt moistureAt) {
  if (origin < 0) return origin;
  origin = std::max(origin, soil.wet);
  int32_t since = std::max(firstHour, soil.start >= 0 ? soil.start : origin);  // hours before were another watering, or pot
  bool wetted = false;
  double peak = NA;
  for (int32_t h = since; h <= lastHour; ++h) {
    if (h == soil.wet) { wetted = true; peak = NA; since = h; }
    const double y = moistureAt(h);
    if (!has(y)) continue;
    // The climb: the middle of three readings in a row, against its lowest in the last day.
    double a = NA, b = NA, now = NA, low = INFINITY;
    for (int32_t k = std::max(since, h - RISE_H - 2); k <= h; ++k) {
      const double q = moistureAt(k);
      if (!has(q)) continue;
      if (has(a)) {
        now = std::max(std::min(a, b), std::min(std::max(a, b), q));
        low = std::min(low, now);
      }
      a = b;
      b = q;
    }
    if (has(now) && now - low >= RISE) { wetted = true; peak = NA; since = h; }
    if (!wetted) continue;
    peak = has(peak) ? std::max(peak, y) : y;
    if (y >= peak - HOLD) origin = std::max(origin, h);
  }
  return origin;
}

// The timer's answer in place of the soil rule's. `soil` still says whether the probe is in the soil.
inline Status status(Status soil, int32_t origin, int days, int32_t now) {
  if (soil.outOfSoil) return soil;
  Status s = soil;
  s.uncertain = false;
  s.ready = origin >= 0;
  s.reason = s.ready ? REASON_OK : REASON_NO_HOURS;
  if (!s.ready) return s;
  s.lastWateredHour = origin;
  s.hoursSinceWatering = now - origin;
  const double due = days * 24.0;
  s.verdict = s.hoursSinceWatering < due ? msv4_soil::OK : s.hoursSinceWatering < due + OVERDUE_AFTER_H ? WATER_NOW : OVERDUE;
  s.percent = s.verdict == msv4_soil::OK ? std::max(1.0, std::min(100.0, 100.0 * (1.0 - s.hoursSinceWatering / due)))
            : s.verdict == WATER_NOW ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  return s;
}
}  // namespace water_timer
