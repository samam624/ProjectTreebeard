// MSV4 soil reminders. Advance only on completed receiver hours. A partial
// hour is a preview on a copy, so one packet cannot reset a stored alert.
//
// 2026-12-24 (maintainer: "i just want this to work with simple logic for a majority of real watering conditions"):
//   1. The level is ln(Rsoil / soil C), temperature corrected: the median of the last six hours.
//   2. A watering or rain: resistance under 60 % of its highest in the last day, as measured and corrected to 25 C,
//      so heat alone never counts. At most one a day, and none in a probe's first day in soil.
//   3. 100 % is the wettest settled level in the day after one; the median of the last three.
//   4. WATER NOW at the line or below, until a watering or until water left is CLEAR points above the line.
// Knocks and pushes are not told apart: they move the level until the next watering sets 100 % again. The version before
// took them out by R x C, and took real rain out with them. plant-dashboard/water-left-history.ts draws the same
// rule; verify_water_left.mjs compares the two. Record: cloud/docs/HISTORY_WATERING_LINES_2026-12-24.md
#pragma once
#include "SlopeRule.h"

namespace water_left {
using namespace slope_rule;

constexpr int DEFAULT_LINE = 10;
constexpr int DAY = 24;
constexpr double WATERED_BELOW = 0.6;
constexpr double CLEAR = 10;
constexpr double SOAKED = 70;        // rain that leaves water left under this is too light to set 100 %
constexpr double R_TEMP_K = 0.02;    // per C, only to tell water from heat
constexpr double TEMP_K = 0.033;     // of ln(R / C) per C, and points per unit: slope.ts WATER_LEFT
constexpr double SPAN = 4.25;
inline int threshold(int line) { return line ? std::max(5, std::min(60, line)) : DEFAULT_LINE; }

// No pointers in the LittleFS checkpoint. One slot per hour of the last day (tips: three days); NAN = no reading.
struct Memory {
  int32_t hour = -1, start = -1, wet = -1, alert = -1, lastGood = -1;
  double air = NA, floor = NA, left = NA;
  double refs[3] = {NA, NA, NA};     // settled level after each of the last three waterings, newest last
  double vote = NA;                  // the latest watering's, while its day runs
  double lastR = NA, lastR25 = NA;   // the latest reading, for a watering while the receiver was off
  float y[DAY], r[DAY], r25[DAY];
  float tips[B::CONTEXT_HOURS];      // soil hours only, for the existing sun/heat check
  uint8_t line = 0;
  bool outside = false, valid = false, needsWatering = false;
  Memory() {
    for (float* a : {y, r, r25}) std::fill(a, a + DAY, NAN);
    std::fill(tips, tips + B::CONTEXT_HOURS, NAN);
  }
};
static_assert(sizeof(Memory) <= 1024, "keep the checkpoint small");

inline double percentOf(const Memory& m, double y) { return 100 * (1 - (y - m.floor) / SPAN); }

inline void decide(Memory& m, int line) {
  if (m.line != line) {
    m.line = line;
    if (m.left > line) m.alert = -1;
  }
  if (!m.valid) return;
  if (m.alert >= 0 && m.left >= line + CLEAR) m.alert = -1;
  if (m.alert < 0 && m.left <= line) m.alert = m.hour;
}

// The caller supplies the preceding six hours for the dry-soil vs air
// check used by the legacy model. No scan back to the last watering.
inline void advance(Memory& m, const Row& r, bool outside, int line) {
  const int t = r.hour;
  if (t <= m.hour || !r.n) return;
  if (outside || (m.lastGood >= 0 && t - m.lastGood > B::SPLICE_MAX_GAP_H + 1)) {
    const double air = m.air;
    m = Memory{};
    m.air = air;
    // A long silence may mean a different pot. Do not learn the already
    // dry returning soil as a fresh 100% reference.
    m.needsWatering = !outside;
  }
  for (int h = std::max<int>(m.hour + 1, t - B::CONTEXT_HOURS + 1); h <= t; ++h) {
    if (h < 0) continue;
    m.tips[h % B::CONTEXT_HOURS] = NAN;
    m.y[h % DAY] = m.r[h % DAY] = m.r25[h % DAY] = NAN;
  }
  m.hour = t;
  m.outside = outside;
  m.valid = false;
  if (outside || !has(r.tip) || !(r.rsoil > 0)) return;
  const double c = r.csGiven ? r.cs : soilCapacitance(r.cd, r.cm, m.air);
  if (!(c > 0)) return;
  Vec<double> tips;
  for (float v : m.tips) if (std::isfinite(v)) tips.push_back(v);
  // Sun on the pot: the level stays on the curve but starts no pot, teaches nothing and triggers nothing.
  const bool hot = r.tip > B::HOT_ABS_C || (tips.size() >= 12 && r.tip - med(tips) > B::HOT_ABOVE_C);
  if (hot && m.start < 0) return;
  if (!hot) m.tips[t % B::CONTEXT_HOURS] = (float)r.tip;
  m.lastGood = t;
  if (m.start < 0) m.start = t;

  const double r25 = r.rsoil * std::max(0.25, 1 + R_TEMP_K * (r.tip - 25));
  const int from = m.wet >= 0 ? m.wet + DAY : m.needsWatering ? m.start : m.start + DAY;
  double high = m.lastR, high25 = m.lastR25;
  for (int h = std::max(from, t - DAY + 1); h < t; ++h) {
    if (!std::isfinite(m.r[h % DAY])) continue;
    high = has(high) ? std::max(high, (double)m.r[h % DAY]) : m.r[h % DAY];
    high25 = has(high25) ? std::max(high25, (double)m.r25[h % DAY]) : m.r25[h % DAY];
  }
  if (has(high) && r.rsoil < WATERED_BELOW * high && r25 < WATERED_BELOW * high25) {
    m.wet = t;
    m.alert = -1;
    m.needsWatering = false;
    m.vote = NA;
    m.lastR = m.lastR25 = NA;
  } else if (t >= from) {
    m.lastR = r.rsoil;
    m.lastR25 = r25;
  }
  m.y[t % DAY] = (float)(std::log(r.rsoil / c) + TEMP_K * (r.tip - 20));
  m.r[t % DAY] = (float)r.rsoil;
  m.r25[t % DAY] = (float)r25;
  if (m.needsWatering) return;

  Vec<double> recent;                // from the watering on: the hours before it were another level
  for (int h = std::max(std::max(0, t - 5), (int)m.wet); h <= t; ++h)
    if (std::isfinite(m.y[h % DAY])) recent.push_back(m.y[h % DAY]);
  const double level = med(recent);
  const int age = t - (m.wet >= 0 ? m.wet : m.start);
  // The first six hours drain, so the first settled level is the median of hours 6 to 11.
  if (!hot && age >= 11 && age < DAY && recent.size() >= 3) {
    if (m.wet < 0) m.floor = has(m.floor) ? std::min(m.floor, level) : level;
    else if (has(m.vote) ? level < m.vote : !has(m.floor) || percentOf(m, level) >= SOAKED) {
      if (!has(m.vote)) { m.refs[0] = m.refs[1]; m.refs[1] = m.refs[2]; }
      m.refs[2] = m.vote = level;
      Vec<double> refs;
      for (double v : m.refs) if (has(v)) refs.push_back(v);
      m.floor = med(refs);
    }
  }
  // If reception or heat blocked hours 11..23, salvage only settled,
  // cool readings from that first day still in the ring. Never call a
  // later dry reading 100% just because reception came back.
  // An insertion reference can be dry. The first qualifying watering
  // still needs a chance to replace it, even after two missed windows.
  if (!hot && age >= DAY && age < 2 * DAY && (!has(m.floor) || (m.wet >= 0 && !has(m.refs[2])))) {
    const int start = t - age;
    Vec<double> settled;
    for (int h = std::max(start + 6, t - DAY + 1); h < start + DAY; ++h)
      if (std::isfinite(m.tips[h % B::CONTEXT_HOURS]) && std::isfinite(m.y[h % DAY]))
        settled.push_back(m.y[h % DAY]);
    const double fallback = med(settled, 3);
    if (has(fallback) && (!has(m.floor) || percentOf(m, fallback) >= SOAKED)) {
      m.floor = fallback;
      if (m.wet >= 0) m.refs[2] = m.vote = fallback;
    }
  }
  if (!has(m.floor)) {
    // Keep the immediate watering indication only during settling.
    m.left = m.wet >= 0 && age < DAY ? 100 : NA;
    return;
  }
  m.left = percentOf(m, level);
  m.valid = !hot && recent.size() >= 3 && (m.wet < 0 || age >= 6);
  decide(m, line);
}

inline Status status(Memory& m, int now, int line) {
  decide(m, line);
  Status s;
  s.cdAir = m.air;
  s.level = line / 100.0;
  s.outOfSoil = m.outside;
  // Older V3 checkpoints could hold a provisional 100 without a reference.
  s.waterLeft = has(m.floor) || (m.wet >= 0 && now - m.wet < DAY) ? m.left : NA;
  if (m.wet >= 0) {
    s.lastWateredHour = m.wet;
    s.hoursSinceWatering = now - m.wet;
  }
  if (m.outside) { s.reason = REASON_OUT_OF_SOIL; s.uncertain = true; return s; }
  if (!has(s.waterLeft) || now - m.lastGood > B::SPLICE_MAX_GAP_H) {
    s.learning = true;
    s.reason = REASON_WAITING;
    return s;
  }
  s.reason = REASON_OK;
  s.ready = true;
  s.verdict = m.alert < 0 ? slope_rule::OK : now - m.alert >= 48 ? OVERDUE : WATER_NOW;
  s.percent = s.verdict == slope_rule::OK ? std::max(1.0, std::min(100.0, m.left)) :
              s.verdict == WATER_NOW ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  return s;
}
} // namespace water_left
