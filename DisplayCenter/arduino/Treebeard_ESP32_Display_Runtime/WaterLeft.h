// MSV4 soil reminders. Advance only on completed receiver hours. A partial
// hour is a preview on a copy, so one packet cannot reset a stored alert.
#pragma once
#include "SlopeRule.h"

namespace water_left {
using namespace slope_rule;

constexpr int DEFAULT_LINE = 20;
constexpr double LARGE_FALL = 1.5;   // strong wetting, even across a short restart gap
constexpr double DEPTH_LIMIT = 3.0;  // larger than the measured depth changes
inline int threshold(int line) { return line ? std::max(5, std::min(60, line)) : DEFAULT_LINE; }

// No pointers in the LittleFS checkpoint. Windows match waterLeftHourly:
// 24 settled samples to learn the wet reference, six clock hours to display.
struct Reading {
  double y = NA, product = NA, raw = NA;
};
struct Memory {
  int32_t hour = -1, start = -1, wet = -1, alert = -1, step = -100;
  int32_t lastGood = -1, pending = -1;
  double air = NA, floor = NA, left = NA, shift = 0;
  Reading before;
  double settled[24] = {}, recent[6] = {};
  int32_t recentAt[6] = {};
  uint8_t count = 0, next = 0, line = 0;
  bool outside = false, valid = false, needsWatering = false;
  // Soil tip temperatures for the existing sun/heat check.
  float tips[B::CONTEXT_HOURS] = {};
  int32_t tipAt[B::CONTEXT_HOURS] = {};
};
static_assert(sizeof(Memory) <= 1024, "keep the checkpoint small");

inline double median(const double* a, int n) {
  double copy[24];
  if (!n || n > 24) return NA;
  std::copy(a, a+n, copy);
  std::sort(copy, copy+n);
  return (copy[(n-1)/2] + copy[n/2]) / 2;
}

inline void decide(Memory& m, int line) {
  if (m.line != line) {
    m.line = line;
    if (m.left > line) m.alert = -1;
  }
  if (m.valid && m.alert < 0 && m.left <= line) m.alert = m.hour;
}

// The caller supplies the preceding six hours for the same dry-soil vs
// air check used by the legacy model. No scan back to the last watering.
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
  m.hour = t;
  m.outside = outside;
  m.valid = false;
  if (outside || !has(r.tip) || !(r.rsoil > 0)) return;
  const double c = r.csGiven ? r.cs : soilCapacitance(r.cd, r.cm, m.air);
  if (!(c > 0)) return;
  Vec<double> temperatures;
  for (int i = 0; i < B::CONTEXT_HOURS; ++i)
    if (m.tipAt[i] > 0 && t - m.tipAt[i] < B::CONTEXT_HOURS) temperatures.push_back(m.tips[i]);
  const bool hot = r.tip > B::HOT_ABS_C ||
      (temperatures.size() >= 12 && r.tip - med(temperatures) > B::HOT_ABOVE_C);
  // Keep the corrected curve through sun, as in waterLeftHourly. A hot
  // observation cannot start a segment, prove a step or trigger an alert.
  if (hot && (m.start < 0 || m.pending >= 0)) return;
  if (!hot) {
    m.tips[t % B::CONTEXT_HOURS] = r.tip;
    m.tipAt[t % B::CONTEXT_HOURS] = t + 1;
  }
  m.lastGood = t;
  if (m.start < 0) m.start = t;

  const WaterLeftParams w;
  const double raw = std::log(r.rsoil / c);
  const Reading now{raw + w.tempK * (r.tip - 20), std::log(r.rsoil * c), raw};
  const double dy = now.y - m.before.y;
  const double drc = now.product - m.before.product;
  const bool supported = !hot && has(m.before.product) && dy * (raw - m.before.raw) > 0;
  // A suspected step is held out until the next usable hour. Compare
  // across a short restart gap against the last pre-step measurement.
  if (m.pending >= 0) {
    const int k = m.pending;
    m.pending = -1;
    bool classified = false;
    // The first day includes packing the blade into the mix. The recorded
    // Dugtrio repack moved y by 0.35 within two hours of insertion.
    if (supported && dy <= -w.step && (k - m.start >= 24 || m.needsWatering || dy <= -DEPTH_LIMIT) &&
        (drc <= -w.rcSteady || dy <= -DEPTH_LIMIT)) {
      m.needsWatering = false;
      m.wet = k;
      m.alert = -1;
      m.left = has(m.floor) ? 100 * (1 - (now.y - m.shift - m.floor) / w.span) : 100;
      classified = true;
    } else if (supported && ((std::fabs(dy) >= w.step && std::fabs(drc) < w.rcSteady) ||
                             (drc >= w.rcGap && dy >= w.gapDy))) {
      m.shift += dy;
      classified = true;
    }
    if (classified) m.step = k;
    m.before = now;
    if (classified) return;
  } else if (supported && std::fabs(dy) >= w.onset && (t - m.step >= w.refractoryH || dy <= -LARGE_FALL)) {
    m.pending = t;
    return;
  }
  m.before = now;
  if (hot) m.before.product = NA;
  const double z = now.y - m.shift;
  m.recent[t % 6] = z;
  m.recentAt[t % 6] = t + 1;
  const int settledFrom = m.wet < 0 ? m.start : m.wet + w.settleH;
  if (m.needsWatering) return;
  if (t >= settledFrom) {
    m.settled[m.next] = z;
    m.next = (m.next + 1) % 24;
    if (m.count < 24) ++m.count;
    if (m.count >= w.floorMin)
      m.floor = std::fmin(m.floor, median(m.settled, m.count));
  }
  if (!has(m.floor)) return;
  double shown[6], settled[6];
  int n = 0, ns = 0;
  for (int j = 0; j < 6; ++j) {
    const int at = m.recentAt[j] - 1;
    if (at < std::max(0, std::max(t - 5, (int)m.wet))) continue;
    shown[n++] = m.recent[j];
    if (at >= settledFrom) settled[ns++] = m.recent[j];
  }
  if (ns) m.floor = std::min(m.floor, median(settled, ns));
  m.left = 100 * (1 - (median(shown, n) - m.floor) / w.span);
  m.valid = !hot && t >= settledFrom && n >= 3;
  decide(m, line);
}

inline Status status(Memory& m, int now, int line) {
  decide(m, line);
  Status s;
  s.cdAir = m.air;
  s.level = line / 100.0;
  s.outOfSoil = m.outside;
  s.waterLeft = m.left;
  if (m.wet >= 0) {
    s.lastWateredHour = m.wet;
    s.hoursSinceWatering = now - m.wet;
  }
  if (m.outside) { s.reason = REASON_OUT_OF_SOIL; s.uncertain = true; return s; }
  if (!has(m.left) || now - m.lastGood > B::SPLICE_MAX_GAP_H) {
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
