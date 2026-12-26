// One hour of an MSV4 probe's readings, and what the soil rule (WaterLeft.h) and the days timer (WaterTimer.h) share:
// soil capacitance, the probe's air reference, the check that a probe is out of the soil, and the answer they give.
//
// The air reference, the air check and the bounds match the cloud's (receiver-snapshot/water-balance.ts and slope.ts),
// so the card and the History charts agree. verify_water_left.mjs and verify_slope_local.mjs compare them.
//
// Plain C++17 with no Arduino dependency, so the host tests compile exactly this file. Missing values
// (SQL/JS null) are NaN here; every comparison below checks has() first, as the TS checks !== null.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#ifdef ARDUINO
#include "esp_heap_caps.h"
#endif

namespace msv4_soil
{

#ifdef ARDUINO
// On the receiver every buffer the model makes comes from PSRAM, so an hourly run never churns the
// internal heap that TLS and WiFi need contiguous (2026-08-31 / 2026-10-14 receiver TLS stalls).
template <class T>
struct PsramAllocator
{
  using value_type = T;
  PsramAllocator() noexcept {}
  template <class U> PsramAllocator(const PsramAllocator<U>&) noexcept {}
  T* allocate(size_t count)
  {
    void* p = heap_caps_malloc_prefer(count * sizeof(T), 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT);
    if (p == nullptr) abort();
    return static_cast<T*>(p);
  }
  void deallocate(T* p, size_t) noexcept { heap_caps_free(p); }
};
template <class T, class U> bool operator==(const PsramAllocator<T>&, const PsramAllocator<U>&) { return true; }
template <class T, class U> bool operator!=(const PsramAllocator<T>&, const PsramAllocator<U>&) { return false; }
template <class T> using Vec = std::vector<T, PsramAllocator<T>>;
#else
template <class T> using Vec = std::vector<T>;
#endif

static const double NA = std::numeric_limits<double>::quiet_NaN();
static inline bool has(double x) { return !std::isnan(x); }

// water-balance.ts BALANCE: the constants of the air reference, the air check and the sun check.
namespace B
{
static const double AIR_CM_PF = 8.0;
static const double AIR_RSOIL_OHM = 30000.0;
// Dry soil must never read as air: msv4_watering_model.py has the measurements behind these.
static const double AIR_RSOIL_ANY_OHM = 85000.0;
static const double AIR_CS_PF = 1.2;
static const double AIR_SURE_RSOIL_OHM = 110000.0;
static const double AIR_SURE_CS_PF = 0.5;
static const int AIR_JUMP_HOURS = 6;
static const size_t AIR_JUMP_READINGS = 3;
static const double AIR_JUMP_CS_PF = 1.0;
static const double AIR_JUMP_RSOIL = 1.35;
static const double HOT_ABOVE_C = 6.0;
static const double HOT_ABS_C = 32.0;
static const int CONTEXT_HOURS = 72;
static const int MAX_GAP_H = 48;               // SPLICE_MAX_GAP_H: a longer silence may be another pot
static const double AIR_REF_RSOIL_OHM = 50000.0;
static const size_t AIR_REF_MIN_HOURS = 3;
} // namespace B

// 2026-12-09 (maintainer): the air Cd a probe falls back to when it has none of its own. Sensor 14's,
// global for now, to be refined. Equal to slope.ts DEFAULT_AIR_CD_PF (verify_water_left.mjs checks).
static const double DEFAULT_AIR_CD_PF = 23.7825;

// One hour of one probe, as msv2_read_sensor_hourly_moisture serves it (migration 046).
struct Row
{
  int32_t hour = 0;   // hours on the caller's clock
  int n = 0;          // readings that hour
  double open = NA;   // share of them reading nothing conducting
  double y = NA;      // median stored moisture number (not open)
  double cd = NA;     // median Cd, pF
  double cm = NA;     // median Cm, pF (0 when open)
  double rsoil = NA;  // median Rsoil, ohm (not open)
  double tip = NA;    // median tip temperature, C
  bool csGiven = false; // test only (water-balance.ts BalanceRow.cs): a soil capacitance given directly
  double cs = NA;
};

// Python's statistics.median over the non-NaN values, or NaN below `minimum` of them.
static inline double med(Vec<double> v, size_t minimum = 1)
{
  v.erase(std::remove_if(v.begin(), v.end(), [](double x) { return !has(x); }), v.end());
  if (v.size() < minimum || v.empty()) return NA;
  std::sort(v.begin(), v.end());
  const size_t m = v.size() >> 1;
  return (v.size() % 2) ? v[m] : (v[m - 1] + v[m]) / 2;
}

static inline double soilCapacitance(double cd, double cm, double cdAir)
{
  if (!has(cd) || !has(cm) || !has(cdAir) || cm <= 0) return NA;
  const double cx = cd - cdAir;
  return cx * (1 + cx / cm);
}

// The air value when none is stored: the median Cd of the air hours before the first in-soil hour.
static inline double autoAirCd(const Vec<Row>& rows)
{
  Vec<double> air;
  for (const Row& r : rows)
  {
    if (r.n == 0) continue;
    const double open = has(r.open) ? r.open : 0.0;
    const bool dry = open >= 0.5 || !has(r.y) || (has(r.rsoil) && r.rsoil > B::AIR_REF_RSOIL_OHM);
    if (!dry) break;
    if (has(r.cd)) air.push_back(r.cd);
  }
  return air.size() >= B::AIR_REF_MIN_HOURS ? med(air) : NA;
}

// Whether autoAirCd() is final, i.e. the record has reached the first hour that is not dry, so no later air hour can
// join its median. SlopeLocal.h keeps the value only then (2026-12-08 review: keeping the first estimate froze 13 pF
// where the probe's air hours were 3 at 13 pF and 7 at 15 pF).
static inline bool autoAirCdFinal(const Vec<Row>& rows)
{
  for (const Row& r : rows)
  {
    if (r.n == 0) continue;
    const double open = has(r.open) ? r.open : 0.0;
    const bool dry = open >= 0.5 || !has(r.y) || (has(r.rsoil) && r.rsoil > B::AIR_REF_RSOIL_OHM);
    if (!dry) return true;
  }
  return false;
}

enum Ctx : uint8_t { GAP, AIR, SOIL, HOT };

struct Hour
{
  int n = 0;
  double open = NA, y = NA, cs = NA, cm = NA, rsoil = NA, tip = NA;
};

// Whether any reading of the hour can tell soil from air (water-balance.ts located()). A repeated packet carries the last
// moisture number without the values behind it: an hour of nothing else is a gap, not air.
static inline bool located(const Hour& h) { return h.n > 0 && (has(h.y) || (has(h.open) && h.open > 0)); }

// Whether hour i was measured in air; ctx is filled up to i (water-balance.ts isAir()).
static inline bool isAir(const Vec<Hour>& hours, const Vec<Ctx>& ctx, int i)
{
  const Hour& h = hours[i];
  if ((has(h.open) ? h.open : 0.0) >= 0.5 || !has(h.y)) return true;
  if (has(h.rsoil) && h.rsoil > B::AIR_SURE_RSOIL_OHM && (!has(h.cs) || h.cs < B::AIR_SURE_CS_PF)) return true;
  const bool likely = (!has(h.cs) || h.cs < B::AIR_CS_PF) &&
      ((has(h.rsoil) && h.rsoil > B::AIR_RSOIL_ANY_OHM) ||
       (has(h.cm) && h.cm < B::AIR_CM_PF && (!has(h.rsoil) || h.rsoil > B::AIR_RSOIL_OHM)));
  if (!likely) return false;
  // Already in air, or nothing recent in the soil to compare with: the limits decide.
  const int from = std::max(0, i - B::AIR_JUMP_HOURS);
  int last = i - 1;
  while (last >= from && ctx[last] == GAP) last--;
  if (last < from || ctx[last] == AIR) return true;
  Vec<double> csBefore, rsoilBefore;
  size_t found = 0;
  for (int j = i - 1; j >= from && found < B::AIR_JUMP_READINGS; j--)
  {
    if (ctx[j] != SOIL) continue;
    found++;
    if (has(hours[j].cs)) csBefore.push_back(hours[j].cs);
    if (has(hours[j].rsoil)) rsoilBefore.push_back(hours[j].rsoil);
  }
  const double wasCs = med(csBefore);
  const double wasRsoil = med(rsoilBefore);
  if (!has(h.cs) || !has(wasCs)) return true;
  return wasCs - h.cs >= B::AIR_JUMP_CS_PF ||
      (has(h.rsoil) && has(wasRsoil) && h.rsoil >= B::AIR_JUMP_RSOIL * wasRsoil);
}

enum State : uint8_t { LEARNING, OK, WATER_NOW, OVERDUE };

static inline const char* stateText(State s)
{
  switch (s)
  {
    case LEARNING: return "learning";
    case OK: return "ok";
    case WATER_NOW: return "water now";
    case OVERDUE: return "overdue";
  }
  return "?";
}

enum Reason : uint8_t { REASON_OK, REASON_NO_HOURS, REASON_OUT_OF_SOIL, REASON_LEARNING };

static inline const char* reasonText(Reason r)
{
  switch (r)
  {
    case REASON_OK: return "ok";
    case REASON_NO_HOURS: return "no hours";
    case REASON_OUT_OF_SOIL: return "out of the soil";
    case REASON_LEARNING: return "learning wet reference";
  }
  return "?";
}

static const double WATER_NOW_PERCENT = -10.0;
static const double OVERDUE_PERCENT = -30.0;

// What the soil rule or the timer says about a plant.
struct Status
{
  bool ready = false;
  Reason reason = REASON_NO_HOURS;
  bool uncertain = false;
  bool outOfSoil = false;     // the latest usable hour reads as air: the card says NOT IN SOIL
  State verdict = LEARNING;   // meaningful when ready
  double percent = NA;        // display percent (encoded for the alert states)
  double waterLeft = NA;      // the soil rule's water left at the latest hour (unclamped)
  double level = NA;          // the reminder line the soil rule ran with
  double lastWateredHour = NA;
  double hoursSinceWatering = NA;
  double cdAir = NA;
  bool cdAirDefault = false;  // cdAir is DEFAULT_AIR_CD_PF, not this probe's
};

// JavaScript's Math.round (halves toward +infinity).
static inline double jsRound(double x) { return std::floor(x + 0.5); }

// slope.ts slopeBounds: dry/wet around the latest reading so the receiver's own
// percent = (reading - dry) * 100 / (wet - dry) shows the rule's percent and verdict.
static inline bool slopeBounds(const Status& st, double latestReading, int32_t& dryOut, int32_t& wetOut)
{
  if (!st.ready || !has(st.percent) || !has(latestReading)) return false;
  const double R = latestReading;
  const double p = st.percent / 100;
  const double span = std::floor(std::min(std::min(p > 0 ? R / p : INFINITY, p < 1 ? (65535 - R) / (1 - p) : INFINITY), 65535.0));
  if (!(span >= 50)) return false;
  const double dry = jsRound(R - p * span);
  const double wet = dry + span;
  if (dry < 0 || wet > 65535 || wet <= dry) return false;
  const double encoded = (R - dry) * 100 / (wet - dry);
  auto displays = [&](double pct) {
    const State shown = pct <= -21 ? OVERDUE : pct < 0 ? WATER_NOW : OK;
    return shown == st.verdict;
  };
  if (!(displays(jsRound(encoded)) && displays(-jsRound(-encoded)))) return false;
  dryOut = (int32_t)dry;
  wetOut = (int32_t)wet;
  return true;
}

} // namespace msv4_soil
