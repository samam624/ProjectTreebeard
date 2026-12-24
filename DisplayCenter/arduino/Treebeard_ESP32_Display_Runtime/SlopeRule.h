// The MSV4 slope water-now rule, on the receiver (2026-12-08), for a receiver with no cloud: local-only
// WiFi, cloud sync off, or no cloud answer for a while. A line-for-line port of the cloud's
// receiver-snapshot slope.ts and the part of water-balance.ts's runBalance() the rule reads (context,
// step detection, splices, teaching, spliced soil capacitance). runBalance's water balance itself is
// left out: nothing the rule reads depends on it. The reference chain is
//   MSV4/scripts/msv4_slope_rule.py  ->  slope.ts (parity: slope.test.ts)  ->  this file
// (parity: DisplayCenter/scripts/verify_slope_rule_cpp.mjs, which compiles this header on the host
// and replays every cloud fixture hour by hour against slope.ts). Change one, change all three.
//
// 2026-12-15 (maintainer approved; MSV4/docs/MSV4_POT_MEMORY_PLAN_2026-12-14.md): the C rate stays the trigger;
// LEVEL is per plant (the card's moisture.waterLine percent, default 25); WATER NOW also needs water left (from
// temperature-corrected ln(Rsoil / soil C), steps classified by R*C) <= holdLeft; the OK percent is water left.
//
// 2026-12-23 (maintainer; MSV4/docs/MSV4_SLOW_PHASE_RULE_2026-12-23.md): WATER NOW once the pot has dried at or
// below LEVEL of its fastest speed this cycle for slowH hours in a row, and the 14-day reminder needs the same
// water left. Was: a reference speed fixed 84 h after the watering, held 12 h.
//
// Plain C++17 with no Arduino dependency, so the host test compiles exactly this file. Missing values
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

namespace slope_rule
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

// slope.ts SLOPE
struct SlopeParams
{
  double level = 0.25;         // slow: drying at or below this share of the cycle's fastest speed
  int slowH = 72;              // ... for this many measured hours in a row (2026-12-23)
  int settleH = 6;             // the speed reads nothing from the first hours after a watering
  int windowH = 24;            // speed: the fall between the medians of two neighbouring windows this long
  int backstopH = 14 * 24;     // maintainer 2026-12-08; since 2026-12-23 only with water left <= holdLeft
  int overdueAfterH = 48;      // maintainer 2026-12-08: OVERDUE 2 days after WATER NOW
  int displayMedianH = 24;
  size_t minPerWindow = 8;
  double holdLeft = 25.0;      // 2026-12-15: WATER NOW also needs water left at or below this
  bool useLeft = true;         // false: the rule before 2026-12-15
  bool depthClock = true;      // 2026-12-15: false = water-left-v1 (a depth step restarts the clock)
};

// slope.ts WATER_LEFT
struct WaterLeftParams
{
  double tempK = 0.033;        // 2026-12-16: fitted against the scale (was 0.012)
  double span = 4.25;
  double onset = 0.10;
  double step = 0.30;
  double rcSteady = 0.04;
  double depthMax = 3.0;       // 2026-12-23: a fall this large is water, never a push (slope.ts DEPTH_MAX)
  double waterFall = 1.5;      // 2026-12-24: a wetter step this large is a watering the step test missed (WATER_FALL)
  int waterAfterH = 24;        // ... but not in a pot's first hours (WATER_AFTER_H)
  int bookedNearH = 3;         // ... nor when the step test judged it already (BOOKED_NEAR_H)
  double rcGap = 0.06;
  double gapDy = 0.05;
  int refractoryH = 6;
  size_t floorN = 24;  // finish collecting within a day of watering
  size_t floorMin = 12;
  int showH = 6;
  int settleH = 6;  // the floor ignores the first 6 h after a watering (free water draining; 2026-12-15)
};

static const double DEFAULT_WATER_LINE_PERCENT = 25.0;

// slope.ts levelOf: the card's moisture.waterLine percent as LEVEL (NaN: default), clamped to 5..60 %.
static inline double levelOf(double waterLinePercent)
{
  const double v = std::isfinite(waterLinePercent) ? waterLinePercent : DEFAULT_WATER_LINE_PERCENT;
  return std::max(5.0, std::min(60.0, v)) / 100.0;
}

// water-balance.ts BALANCE, the constants runBalance's context, steps and splices use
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
static const int STEP_PRE_H = 4;
static const int STEP_POST_H = 3;
static const double STEP_SIGMA = 10.0;
static const double STEP_FLOOR = 500.0;
static const double NOISE_FLOOR = 25.0;
static const int SETTLE_H0 = 12, SETTLE_H1 = 24;
static const int STEP_AT0 = 12, STEP_AT1 = 24;
static const int SPLICE_MAX_GAP_H = 48;
static const int RETURN_SETTLE_H = 3;
static const size_t TEACH = 2;
static const double AIR_REF_RSOIL_OHM = 50000.0;
static const size_t AIR_REF_MIN_HOURS = 3;
} // namespace B

static const double WATER_NOW_PERCENT = -10.0;
static const double OVERDUE_PERCENT = -30.0;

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

static inline double mean(const Vec<double>& v)
{
  double s = 0;
  for (double x : v) s += x;
  return s / (double)v.size();
}

// Python slice bounds (negative indices count from the end; bounds clamp) as [a, b).
static inline void pySlice(int n, int start, int stop, int& a, int& b)
{
  auto norm = [n](int x) { return x < 0 ? std::max(0, n + x) : std::min(n, x); };
  a = norm(start);
  b = norm(stop);
  if (b < a) b = a;
}

static inline Vec<double> sliceOf(const Vec<double>& v, int start, int stop)
{
  int a, b;
  pySlice((int)v.size(), start, stop, a, b);
  return Vec<double>(v.begin() + a, v.begin() + b);
}

static inline bool anyNa(const Vec<double>& v)
{
  for (double x : v) if (!has(x)) return true;
  return false;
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

// Receiver only (no slope.ts counterpart): whether autoAirCd() is final, i.e. the record has reached
// the first hour that is not dry, so no later air hour can join its median. SlopeLocal.h keeps the
// value only then (2026-12-08 review: keeping the first estimate froze 13 pF where the probe's air
// hours were 3 at 13 pF and 7 at 15 pF).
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

struct Watering
{
  int i = 0;
  double pre = NA;
  double stepRaw = 0;
  double settled = NA;
  int nextI = -1;       // -1: null
  double preCs = NA;
  double settledCs = NA;
  bool confirmed = false;
  int settleFrom = -1;  // -1: null
};

static inline int anchorOf(const Watering& w) { return w.settleFrom < 0 ? w.i : w.settleFrom; }

struct Taught
{
  bool has = false;
  bool hasCs = false;
  double csStep = 0;
};

struct Segment
{
  int start = 0;
  Vec<Watering> waterings;
  Taught taught;
};

struct Run
{
  int32_t first = 0;
  Vec<Hour> hours;           // the dense hours, unspliced (water left reads Rsoil, soil C and tip)
  Vec<Ctx> ctx;
  Vec<uint8_t> pausedReturn; // state "paused (return)"
  Vec<Segment> segments;
  Vec<double> cs;            // soil capacitance, spliced like the stored number
};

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

static inline Run runBalance(const Vec<Row>& rowsIn, double cdAir)
{
  Run run;
  Vec<Row> rows = rowsIn;
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.hour < b.hour; });
  const int32_t first = rows.front().hour;
  const int32_t last = rows.back().hour;
  const int n = (int)(last - first + 1);
  Vec<Hour> hours(n);
  for (const Row& r : rows) // a later duplicate hour wins, as the TS Map does
  {
    Hour h;
    if (r.n != 0)
    {
      h.n = r.n;
      h.open = r.open;
      h.y = r.y;
      h.cm = r.cm;
      h.rsoil = r.rsoil;
      h.tip = r.tip;
      const double open = has(r.open) ? r.open : 0.0;
      h.cs = r.csGiven ? r.cs : (open >= 0.5 ? NA : soilCapacitance(r.cd, r.cm, cdAir));
    }
    hours[r.hour - first] = h;
  }
  run.first = first;

  Vec<Ctx>& ctx = run.ctx;
  ctx.assign(n, GAP);
  for (int i = 0; i < n; i++)
  {
    const Hour& h = hours[i];
    if (!h.n) continue;
    ctx[i] = isAir(hours, ctx, i) ? AIR : SOIL;
  }
  for (int i = 0; i < n; i++)
  {
    const Hour& h = hours[i];
    if (ctx[i] != SOIL || !has(h.tip)) continue;
    Vec<double> past;
    for (int j = std::max(0, i - B::CONTEXT_HOURS); j < i; j++)
      if (ctx[j] == SOIL && has(hours[j].tip)) past.push_back(hours[j].tip);
    const double base = med(past);
    if (h.tip > B::HOT_ABS_C || (has(base) && past.size() >= 12 && h.tip - base > B::HOT_ABOVE_C)) ctx[i] = HOT;
  }

  double offset = 0;
  double csOffset = 0;
  Vec<double>& cs = run.cs;
  cs.assign(n, NA);
  Vec<double> ys(n, NA);
  Vec<double> tips(n);
  Vec<double> hy(n), hcs(n);
  for (int i = 0; i < n; i++) { tips[i] = hours[i].tip; hy[i] = hours[i].y; hcs[i] = hours[i].cs; }
  Vec<Segment>& segments = run.segments;
  segments.reserve(8);
  int segIdx = -1;
  int lastSoil = -1;
  int skipUntil = -1;
  int steadyFrom = -1;
  struct Pending { bool active = false; int ir = 0; double before = NA; double rBefore = NA; int il = 0; int gap = 0; } pending;
  run.pausedReturn.assign(n, 0);

  auto soilWindow = [&](int a, int b) {
    Vec<double> out;
    for (int j = std::max(0, a); j < std::min(n, b); j++) if (ctx[j] == SOIL && has(ys[j])) out.push_back(ys[j]);
    return out;
  };
  auto noise = [&](int i) {
    Vec<double> vals;
    for (int j = std::max(0, i - B::CONTEXT_HOURS); j < i; j++) if (ctx[j] == SOIL && has(hours[j].y)) vals.push_back(hours[j].y);
    Vec<double> diffs;
    for (size_t k = 1; k < vals.size(); k++) diffs.push_back(vals[k] - vals[k - 1]);
    if (diffs.size() < 6) return 100.0;
    const double m = med(diffs);
    Vec<double> dev;
    for (double d : diffs) dev.push_back(std::fabs(d - m));
    return std::max(B::NOISE_FLOOR, 1.4826 * med(dev));
  };
  auto rate24 = [&](int i) {
    const double a = med(soilWindow(i - 2, i + 1));
    const double b = med(soilWindow(i - 26, i - 23));
    if (!has(a) || !has(b) || segIdx < 0) return NA;
    for (const Watering& w : segments[segIdx].waterings) if (w.i <= i && w.i > i - 26) return NA;
    return (a - b) / 24;
  };
  auto returnChange = [&](int last, int now, int since, const Vec<double>& series) {
    auto change = [&](const Vec<double>& values, int lag) {
      const Vec<double> a = sliceOf(values, last - lag - 2, last - lag + 1);
      const Vec<double> b = sliceOf(values, now - lag - 1, now - lag + 1);
      if (!anyNa(a) && !anyNa(b))
      {
        const double mb = med(b);
        const double ma = med(a);
        if (!has(mb) || !has(ma)) return NA;
        return mb - ma;
      }
      return NA;
    };
    const double tipChange = change(tips, 0);
    struct Cand { double distance; int lag; double delta; };
    Vec<Cand> candidates;
    for (int lag = 24; lag <= B::CONTEXT_HOURS; lag += 24)
    {
      if (last - lag - 2 < since || now - lag >= last) continue;
      int a, b;
      pySlice(n, last - lag - 2, now - lag + 1, a, b);
      bool allSoil = true;
      for (int j = a; j < b; j++) if (ctx[j] != SOIL) { allSoil = false; break; }
      if (!allSoil) continue;
      const double delta = change(series, lag);
      if (has(delta))
      {
        const double temp = change(tips, lag);
        const double distance = has(temp) && has(tipChange) ? std::fabs(temp - tipChange) : INFINITY;
        candidates.push_back({distance, lag, delta});
      }
    }
    if (candidates.empty()) return NA;
    std::sort(candidates.begin(), candidates.end(), [](const Cand& p, const Cand& q) {
      if (p.distance != q.distance) return p.distance < q.distance;
      if (p.lag != q.lag) return p.lag < q.lag;
      return p.delta < q.delta;
    });
    return candidates[0].delta;
  };
  auto bookWatering = [&](int k, double dy, bool confirmed) {
    Segment& s = segments[segIdx];
    if (!confirmed && !s.taught.has) s.waterings.clear();
    const double preS = med(soilWindow(k - 6, k));
    if (!s.waterings.empty()) s.waterings.back().nextI = k;
    const double preCs = med(sliceOf(cs, std::max(s.start, k - 6), k), 3);
    Watering w;
    w.i = k;
    w.pre = preS;
    w.stepRaw = dy;
    w.preCs = preCs;
    w.confirmed = confirmed;
    s.waterings.push_back(w);
  };
  auto capFloorOf = [&](const Segment& s) {
    return std::max(0.5, 0.1 * (s.taught.has && s.taught.hasCs ? s.taught.csStep : 0.0));
  };

  for (int i = 0; i < n; i++)
  {
    const Hour& h = hours[i];
    const Ctx c = ctx[i];
    if (c == SOIL)
    {
      bool hotOnly = lastSoil >= 0;
      if (lastSoil >= 0) for (int j = lastSoil + 1; j < i; j++) if (ctx[j] != HOT) { hotOnly = false; break; }
      if (lastSoil >= 0 && i - lastSoil > 1 && segIdx >= 0 && !hotOnly)
      {
        // A return that never settled (RETURN_SETTLE_H) does not end the absence: see water-balance.ts.
        if (!pending.active)
        {
          int il = lastSoil;
          // 2026-12-23: a restart in the hour after a watering: measure from before the rise (water-balance.ts).
          const Segment& s = segments[segIdx];
          if (il - 1 >= s.start && ctx[il - 1] == SOIL && has(hours[il].y) && has(hours[il - 1].y) &&
              (s.waterings.empty() || s.waterings.back().i < il) &&
              hours[il].y - hours[il - 1].y > std::max((double)B::STEP_SIGMA * noise(il), (double)B::STEP_FLOOR)) il--;
          pending.before = med(soilWindow(il - 2, il + 1));
          pending.rBefore = rate24(il);
          pending.il = il;
        }
        pending.active = true;
        pending.ir = i;
        pending.gap = i - pending.il - 1;
      }
      if (segIdx < 0)
      {
        Segment s;
        s.start = i;
        segments.push_back(s);
        segIdx = (int)segments.size() - 1;
        skipUntil = i + 24;
        steadyFrom = i;
      }
      if (pending.active && i >= pending.ir + B::RETURN_SETTLE_H)
      {
        const int ir = pending.ir, il = pending.il, gap = pending.gap;
        const double before = pending.before, rBefore = pending.rBefore;
        Segment& seg = segments[segIdx];
        Vec<double> afterVals;
        for (int j : {i - 1, i}) if (ctx[j] == SOIL && has(hours[j].y)) afterVals.push_back(hours[j].y);
        const double after = med(afterVals);
        bool unseen = true;
        for (int j = il + 1; j < ir; j++) if (ctx[j] == AIR) { unseen = false; break; }
        // Hours in AIR: a new segment, never spliced (2026-12-14, water-balance.ts).
        if (unseen && gap <= B::SPLICE_MAX_GAP_H && has(before) && has(after))
        {
          const int since = !seg.waterings.empty() ? seg.waterings.back().i + B::SETTLE_H0 : seg.start;
          const double change = returnChange(il, i, since, ys);
          const double expect = before + (has(change) ? change : (has(rBefore) ? rBefore : 0.0) * (i - il));
          const double delta = (after - offset) - expect;
          const double beforeCs = med(sliceOf(cs, std::max(seg.start, il - 2), il + 1));
          const double afterCs = med({hours[i - 1].cs, hours[i].cs});
          double newCsOffset = NA;
          if (has(beforeCs) && has(afterCs))
          {
            const double rc = returnChange(il, i, since, cs);
            newCsOffset = afterCs - beforeCs - (has(rc) ? rc : 0.0);
          }
          Vec<double> preCm;
          for (int j = std::max(seg.start, il - 3); j < il + 1; j++) if (ctx[j] == SOIL && has(hours[j].cm)) preCm.push_back(hours[j].cm);
          const double postCm = med({hours[i - 1].cm, hours[i].cm});
          const double gapDcs = has(newCsOffset) ? newCsOffset - csOffset : NA;
          const double capFloor = capFloorOf(seg);
          const bool watered = unseen && delta > std::max(B::STEP_SIGMA * noise(il + 1), B::STEP_FLOOR) &&
              has(gapDcs) && gapDcs > capFloor && !preCm.empty() && has(postCm) &&
              postCm > *std::max_element(preCm.begin(), preCm.end());
          if (!watered)
          {
            offset += delta;
            if (has(newCsOffset)) csOffset = newCsOffset;
          }
          for (int j = ir; j < i; j++) if (has(hours[j].y) && ctx[j] == SOIL) ys[j] = hours[j].y - offset;
          steadyFrom = ir;
          if (watered)
          {
            Watering* lastW = seg.waterings.empty() ? nullptr : &seg.waterings.back();
            if (lastW != nullptr && lastW->nextI < 0 && ir - anchorOf(*lastW) < B::SETTLE_H1)
            {
              lastW->settleFrom = ir;
              lastW->stepRaw += delta;
            }
            else
            {
              bookWatering(ir, delta, true);
            }
          }
        }
        else
        {
          Segment s;
          s.start = ir;
          segments.push_back(s);
          segIdx = (int)segments.size() - 1;
          offset = 0;
          csOffset = 0;
          for (int j = ir; j < i; j++) if (has(hours[j].y) && ctx[j] == SOIL) ys[j] = hours[j].y;
          skipUntil = ir + 24;
          steadyFrom = ir;
        }
        pending.active = false;
        skipUntil = std::max(skipUntil, i + B::STEP_PRE_H);
        for (int j = ir; j < i; j++) cs[j] = has(hours[j].cs) ? hours[j].cs - csOffset : NA;
      }
      lastSoil = i;
      ys[i] = has(h.y) ? h.y - offset : NA;
      cs[i] = has(h.cs) ? h.cs - csOffset : NA;
    }

    // step detection, confirmed STEP_POST_H - 1 hours after the step hour
    int k = i - (B::STEP_POST_H - 1);
    if (segIdx >= 0 && k > segments[segIdx].start + B::STEP_PRE_H && k > skipUntil && !pending.active)
    {
      Segment& seg = segments[segIdx];
      Vec<int> postIdx;
      for (int j = k; j < i + 1; j++) if (ctx[j] == SOIL && has(hours[j].y)) postIdx.push_back(j);
      Vec<int> preIdx;
      for (int j = k - 1; j >= std::max(std::max(seg.start, steadyFrom), k - 12); j--)
      {
        if (ctx[j] == SOIL && has(hours[j].y)) preIdx.push_back(j);
        if ((int)preIdx.size() == B::STEP_PRE_H) break;
      }
      std::reverse(preIdx.begin(), preIdx.end());
      if ((int)postIdx.size() == B::STEP_POST_H && preIdx.size() >= 3)
      {
        Vec<double> preY, postY, preC, postC, postM;
        for (int j : preIdx) { preY.push_back(hours[j].y); preC.push_back(hours[j].cs); }
        for (int j : postIdx) { postY.push_back(hours[j].y); postC.push_back(hours[j].cs); postM.push_back(hours[j].cm); }
        const double pre = med(preY);
        const double post = med(postY);
        Vec<double> trend;
        for (int j = k - 13; j < k; j++)
        {
          if (j > 0 && ctx[j] == SOIL && ctx[j - 1] == SOIL && has(hours[j].y) && has(hours[j - 1].y))
            trend.push_back(hours[j].y - hours[j - 1].y);
        }
        double sp = 0, sq = 0;
        for (int j : postIdx) sp += j;
        for (int j : preIdx) sq += j;
        const double centres = sp / postIdx.size() - sq / preIdx.size();
        const double dy = post - pre - (trend.size() >= 6 ? med(trend) * centres : 0.0);
        if (std::fabs(dy) > std::max(B::STEP_SIGMA * noise(k), B::STEP_FLOOR))
        {
          const double preCs = med(preC);
          const double postCs = med(postC);
          const double dcs = !has(preCs) || !has(postCs) ? NA : postCs - preCs;
          // place the step on the hour of the biggest jump in its direction (first on ties)
          int best = -1;
          double bestVal = -INFINITY;
          for (int j = k - 1; j < i + 1; j++)
          {
            if (j - 1 < 0) continue;
            const double a = hours[j].y;
            const double b = hours[j - 1].y;
            if (!has(a) || !has(b)) continue;
            const double d = dy > 0 ? a - b : -(a - b);
            if (d > bestVal) { bestVal = d; best = j; }
          }
          if (best >= 0) k = best;
          const double capFloor = capFloorOf(seg);
          Vec<double> preCm;
          for (int j : preIdx) if (has(hours[j].cm)) preCm.push_back(hours[j].cm);
          const double postCm = med(postM);
          const bool cmRise = !preCm.empty() && has(postCm) && postCm > *std::max_element(preCm.begin(), preCm.end());
          enum { WATERING, UNCONFIRMED, SHIFT, MERGED } kind;
          if (dy > 0 && (!has(dcs) || dcs > capFloor) && cmRise) kind = WATERING;
          else if (dy > 0 && (!has(dcs) || dcs > 0.5 || cmRise)) kind = UNCONFIRMED;
          else kind = SHIFT;
          Watering* lastW = seg.waterings.empty() ? nullptr : &seg.waterings.back();
          const bool rawUnconfirmed = kind == UNCONFIRMED;
          if ((kind == WATERING || kind == UNCONFIRMED) && lastW != nullptr && lastW->nextI < 0 &&
              k - anchorOf(*lastW) < B::SETTLE_H1)
          {
            kind = MERGED;
          }
          skipUntil = k + 6;
          if (kind == SHIFT)
          {
            steadyFrom = k;
            offset += dy;
            csOffset += has(dcs) ? dcs : 0.0;
            for (int j = k; j < i + 1; j++)
            {
              if (has(hours[j].y)) ys[j] = hours[j].y - offset;
              if (has(hours[j].cs)) cs[j] = hours[j].cs - csOffset;
            }
          }
          else if (kind == MERGED)
          {
            lastW->settleFrom = k;
            lastW->stepRaw += dy;
            if (rawUnconfirmed) lastW->confirmed = false;
          }
          else
          {
            bookWatering(k, dy, kind == WATERING);
          }
        }
      }
    }

    // settle bookkeeping and teaching
    if (segIdx >= 0)
    {
      Segment& seg = segments[segIdx];
      for (Watering& w : seg.waterings)
      {
        if (i == anchorOf(w) + B::STEP_AT1 && w.nextI < 0 && !pending.active)
        {
          const size_t least = (size_t)std::min(7, B::STEP_AT1 - B::STEP_AT0);
          w.settled = med(soilWindow(anchorOf(w) + B::STEP_AT0, i + 1), least);
          w.settledCs = med(sliceOf(cs, anchorOf(w) + B::STEP_AT0, i + 1), least);
        }
      }
      if (!seg.taught.has && seg.waterings.size() >= B::TEACH)
      {
        const Watering& w0 = seg.waterings[seg.waterings.size() - 2];
        const Watering& w1 = seg.waterings[seg.waterings.size() - 1];
        if (w0.confirmed && w1.confirmed && has(w0.settled) && has(w0.pre) && w0.settled > w0.pre &&
            has(w1.settled) && has(w1.pre) && w1.settled > w1.pre)
        {
          seg.taught.has = true;
          if (has(w0.preCs) && has(w0.settledCs) && has(w1.preCs) && has(w1.settledCs))
          {
            seg.taught.hasCs = true;
            seg.taught.csStep = ((w0.settledCs - w0.preCs) + (w1.settledCs - w1.preCs)) / 2;
          }
        }
      }
    }

    // the hour-by-hour state: only "paused (return)" is read by the rule
    if (c == SOIL && pending.active) run.pausedReturn[i] = 1;
  }
  run.hours = std::move(hours);
  return run;
}

enum StepKind : uint8_t { STEP_WETTER, STEP_DEPTH, STEP_CONTACT };

struct StepEvent
{
  int i = 0;
  StepKind kind = STEP_WETTER;
  double dy = 0;
};

struct WaterLeft
{
  Vec<double> left;    // NaN on hours left out of the curve
  Vec<double> shown;   // the latest value in the segment
  Vec<StepEvent> events;
  int freshAt = -1;       // slope.ts fresh: a watering-sized step in the last hour, not confirmed yet; -1 none
  double freshLeft = NA;
};

// One vote per confirmed watering. The insertion estimate is temporary and
// never enters the three-watering median. All fields are checkpoint-safe.
struct WetReference
{
  double samples[12] = {}, values[3] = {};
  uint8_t count = 0, used = 0;

  void beginWatering() { count = 0; }

  void observe(double z, int age, const WaterLeftParams& w, double& floor)
  {
    const bool insertion = age < 0;
    const size_t needed = insertion ? w.floorMin : (size_t)w.showH;
    if (count >= needed || needed > 12) return;
    if (!insertion && (age < w.settleH || (size_t)age >= w.floorN)) return;
    samples[count++] = z;
    if (count != needed) return;
    std::sort(samples, samples + count);
    const double value = (samples[(count - 1) / 2] + samples[count / 2]) / 2;
    if (insertion) { floor = value; return; }
    if (used == 3) {
      values[0] = values[1];
      values[1] = values[2];
      --used;
    }
    values[used++] = value;
    if (used == 1) floor = value;
    else if (used == 2) floor = (values[0] + values[1]) / 2;
    else {
      const double lo = std::min(values[0], values[1]);
      const double hi = std::max(values[0], values[1]);
      floor = std::max(lo, std::min(value, hi));
    }
  }
};

// slope.ts waterLeftHourly, line for line.
static inline WaterLeft waterLeftHourly(const Run& run, const WaterLeftParams& W = WaterLeftParams())
{
  const Vec<Hour>& hours = run.hours;
  const int n = (int)hours.size();
  Vec<double> y(n, NA), lrc(n, NA);
  bool inSoil = false;
  for (int i = 0; i < n; i++)
  {
    const Hour& h = hours[i];
    if (run.ctx[i] != HOT) inSoil = run.ctx[i] == SOIL;
    if (inSoil && has(h.rsoil) && h.rsoil > 0 && has(h.cs) && h.cs > 0 && has(h.tip))
    {
      y[i] = std::log(h.rsoil / h.cs) + W.tempK * (h.tip - 20);
      if (run.ctx[i] == SOIL) lrc[i] = std::log(h.rsoil * h.cs);
    }
  }
  auto supportsStep = [&](int a, int b, double dy) {
    return dy * (hours[b].rsoil / hours[b].cs - hours[a].rsoil / hours[a].cs) > 0;
  };
  Vec<uint8_t> isStart(n, 0);
  for (const Segment& s : run.segments) if (s.start >= 0 && s.start < n) isStart[s.start] = 1;
  WaterLeft out;
  out.left.assign(n, NA);
  out.shown.assign(n, NA);
  Vec<double> zs(n, NA);
  WetReference reference;
  int seg0 = -1;
  double shift = 0;
  double floorV = NA;
  int last = -99;
  int pending = -1;
  double latest = NA;
  int wet = -99;  // the last wetter step (a watering): the floor skips the draining hours after it
  for (int i = 0; i < n; i++)
  {
    if (isStart[i])
    {
      seg0 = i; shift = 0; floorV = NA; last = -99; pending = -1; reference = WetReference{}; latest = NA; wet = -99;
    }
    if (seg0 < 0) continue;
    bool skip = false;
    if (pending >= 0 && pending == i - 1)
    {
      const int k = pending;
      if (has(y[k - 1]) && has(y[i]) && has(lrc[k - 1]) && has(lrc[i]) && supportsStep(k - 1, i, y[i] - y[k - 1]))
      {
        const double dy = y[i] - y[k - 1];
        const double drc = lrc[i] - lrc[k - 1];
        int kind = -1;
        if (dy <= -W.step && (drc <= -W.rcSteady || dy <= -W.depthMax)) kind = STEP_WETTER;
        else if (std::fabs(dy) >= W.step && std::fabs(drc) < W.rcSteady) kind = STEP_DEPTH;
        else if (drc >= W.rcGap && dy >= W.gapDy) kind = STEP_CONTACT;
        if (kind >= 0)
        {
          out.events.push_back({k, (StepKind)kind, dy});
          last = k;
          skip = true;
          if (kind != STEP_WETTER) shift += dy;
          else
          {
            wet = k;
            reference.beginWatering();
            // 2026-12-23: this hour's own soil stands until the next one joins the curve (slope.ts).
            if (has(floorV)) latest = 100 * (1 - (y[i] - shift - floorV) / W.span);
          }
        }
      }
    }
    pending = -1;
    const double yi = y[i];
    const double yp = i > 0 ? y[i - 1] : NA;
    if (!skip && i - 1 >= seg0 && i - last >= W.refractoryH && has(yi) && has(yp) && has(lrc[i - 1]) &&
        has(lrc[i]) && std::fabs(yi - yp) >= W.onset && supportsStep(i - 1, i, yi - yp))
    {
      pending = i;
      skip = true;
    }
    if (has(yi) && !skip)
    {
      const double z = yi - shift;
      zs[i] = z;
      if (run.ctx[i] == SOIL) reference.observe(z, wet < 0 ? -1 : i - wet, W, floorV);
      Vec<double> w;
      for (int j = std::max(std::max(seg0, i - W.showH + 1), wet); j <= i; j++) w.push_back(zs[j]);
      const double wm = med(w);
      if (has(floorV) && has(wm))
      {
        out.left[i] = 100 * (1 - (wm - floorV) / W.span);
        latest = out.left[i];
      }
    }
    out.shown[i] = latest;
  }
  if (seg0 >= 0 && pending >= 0 && pending == n - 1 && pending - seg0 > W.waterAfterH)
  {
    const double b = y[pending];
    const double dy = b - y[pending - 1];
    const double drc = lrc[pending] - lrc[pending - 1];
    if (dy <= -W.waterFall && (drc <= -W.rcSteady || dy <= -W.depthMax))
    {
      out.freshAt = pending;
      out.freshLeft = has(floorV) ? 100 * (1 - (b - shift - floorV) / W.span) : NA;
    }
  }
  return out;
}

// slope.ts keepClockThroughDepth (2026-12-15, maintainer approved): a watering within one hour of a wetward
// depth step (R*C steady: the blade pushed deeper) does not restart the clock. From that hour on soil C is
// divided by the step's gain (raw hourly soil C one hour after / one hour before) and anchored at the last
// value before it. With no such step, cs and waterings come back unchanged (x / 1 + 0 is x). 2026-12-24: a wetter step
// of waterFall or more that the step test missed is added to the waterings.
static inline void keepClockThroughDepth(const Run& run, const Vec<StepEvent>& events, Vec<double>& cs,
                                         Vec<int>& waterings, const WaterLeftParams& W = WaterLeftParams())
{
  const Vec<double>& raw = run.cs;
  const int n = (int)raw.size();
  cs = raw;
  waterings.clear();
  Vec<int> depths;
  for (const StepEvent& e : events) if (e.kind == STEP_DEPTH && e.dy < 0) depths.push_back(e.i);
  auto isDepth = [&](int k) { return std::find(depths.begin(), depths.end(), k) != depths.end(); };
  for (size_t idx = 0; idx < run.segments.size(); idx++)
  {
    const Segment& seg = run.segments[idx];
    const int end = idx + 1 < run.segments.size() ? run.segments[idx + 1].start : n;
    Vec<int> fixes;
    for (const Watering& w : seg.waterings)
    {
      int match = -1;
      const int tries[3] = {w.i, w.i - 1, w.i + 1};
      for (int k : tries)
      {
        if (isDepth(k) && k > seg.start && k + 1 < n && has(raw[k - 1]) && has(raw[k]) && has(raw[k + 1]))
        {
          match = k;
          break;
        }
      }
      if (match < 0) waterings.push_back(w.i);
      else if (std::find(fixes.begin(), fixes.end(), match) == fixes.end()) fixes.push_back(match);
    }
    for (const StepEvent& e : events)
    {
      if (e.kind != STEP_WETTER || e.dy > -W.waterFall || e.i <= seg.start + W.waterAfterH || e.i >= end) continue;
      bool judged = false;
      for (const Watering& w : seg.waterings) if (std::abs(w.i - e.i) <= W.bookedNearH) judged = true;
      if (!judged) waterings.push_back(e.i);
    }
    if (fixes.empty()) continue;
    double gain = 1.0;
    double offset = 0.0;
    for (int i = seg.start; i < end; i++)
    {
      if (std::find(fixes.begin(), fixes.end(), i) != fixes.end())
      {
        gain *= run.hours[i + 1].cs / run.hours[i - 1].cs;
        offset = cs[i - 1] - raw[i + 1] / gain;
        cs[i] = cs[i - 1];
      }
      else if (has(raw[i]))
      {
        cs[i] = raw[i] / gain + offset;
      }
    }
  }
}

enum State : uint8_t { LEARNING, OK, WATER_NOW, OVERDUE };

struct Hourly
{
  Vec<State> state;
  Vec<double> percent; // display percent while OK
  Vec<double> ratio;
  Vec<int> cycle;      // index of the cycle's watering, -1: none
  Vec<double> left;    // water left (latest in the segment), NaN without R, C and tip
  Vec<int> fired;      // the hour the standing alert started, -1: none (receiver only)
  int freshAt = -1;    // a watering in the last hour, not confirmed yet (slopeStatus only), -1: none
  double freshLeft = NA;
};

static inline Hourly slopeHourly(const Run& run, const SlopeParams& S = SlopeParams())
{
  Vec<double> wl;
  Vec<double> cs;
  Vec<int> waterings;
  int freshAt = -1;
  double freshLeft = NA;
  if (S.useLeft)
  {
    WaterLeft wlh = waterLeftHourly(run);
    wl = wlh.shown;
    if (S.depthClock)
    {
      keepClockThroughDepth(run, wlh.events, cs, waterings);
      freshAt = wlh.freshAt;
      freshLeft = wlh.freshLeft;
    }
  }
  else wl.assign(run.cs.size(), NA);
  if (!(S.useLeft && S.depthClock))
  {
    cs = run.cs;
    for (const Segment& s : run.segments) for (const Watering& w : s.waterings) waterings.push_back(w.i);
  }
  const Vec<Ctx>& ctx = run.ctx;
  const int n = (int)cs.size();
  Vec<int> bounds = waterings;
  for (const Segment& s : run.segments) bounds.push_back(s.start);
  std::sort(bounds.begin(), bounds.end());
  bounds.erase(std::unique(bounds.begin(), bounds.end()), bounds.end());
  auto isWatering = [&](int i) { return std::find(waterings.begin(), waterings.end(), i) != waterings.end(); };

  auto win = [&](int end, int start) {
    Vec<double> v;
    for (int j = std::max(start, end - S.windowH); j < end; j++) if (ctx[j] == SOIL && has(cs[j])) v.push_back(cs[j]);
    return med(v, S.minPerWindow);
  };
  auto speed = [&](int i, int start) {
    const double a = win(i, start);
    const double b = win(i - S.windowH, start);
    return !has(a) || !has(b) ? NA : (b - a) / (S.windowH / 24.0);
  };
  auto dry = [&](int i) { return !has(wl[i]) || wl[i] <= S.holdLeft; };

  Hourly out;
  out.freshAt = freshAt;
  out.freshLeft = freshLeft;
  out.state.assign(n, LEARNING);
  out.percent.assign(n, NA);
  out.ratio.assign(n, NA);
  out.cycle.assign(n, -1);
  out.fired.assign(n, -1);
  for (size_t k = 0; k < bounds.size(); k++)
  {
    const int i0 = bounds[k];
    const int i1 = k + 1 < bounds.size() ? bounds[k + 1] : n;
    // No watering yet: LEARNING, but the rule runs from the insertion and may say WATER NOW (slope.ts).
    const bool unwatered = !isWatering(i0);
    double peak = NA;
    int slow = 0;
    int fired = -1;
    double shown = 100.0;
    for (int i = i0; i < i1; i++)
    {
      if (!unwatered) out.cycle[i] = i0;
      if (fired < 0)
      {
        const double v = speed(i, i0 + S.settleH);
        if (has(v) && v > 0 && (!has(peak) || v > peak)) peak = v;
        // An hour with no speed neither counts nor breaks the slow run.
        if (has(v) && has(peak))
        {
          out.ratio[i] = v / peak;
          slow = out.ratio[i] <= S.level ? slow + 1 : 0;
          if (slow >= S.slowH && dry(i)) fired = i;
        }
      }
      if (fired < 0 && i - i0 >= S.backstopH && dry(i)) fired = i;
      if (fired >= 0)
      {
        out.state[i] = i - fired >= S.overdueAfterH ? OVERDUE : WATER_NOW;
        out.fired[i] = fired;
        continue;
      }
      if (unwatered) continue;
      out.state[i] = OK;
      Vec<double> recent;
      for (int j = std::max(i0, i - S.displayMedianH + 1); j <= i; j++) if (has(out.ratio[j])) recent.push_back(out.ratio[j]);
      if (!recent.empty())
      {
        const double p = (med(recent) - S.level) / (1 - S.level) * 100;
        shown = std::min(shown, std::max(0.0, std::min(100.0, p)));
      }
      out.percent[i] = has(wl[i]) ? std::max(1.0, std::min(100.0, wl[i])) : shown;
    }
  }
  out.left = wl;
  return out;
}

enum Reason : uint8_t { REASON_OK, REASON_NO_HOURS, REASON_NO_AIR, REASON_NEVER_IN_SOIL, REASON_OUT_OF_SOIL, REASON_PAUSED_RETURN, REASON_WAITING };

static inline const char* reasonText(Reason r)
{
  switch (r)
  {
    case REASON_OK: return "ok";
    case REASON_NO_HOURS: return "no hours";
    case REASON_NO_AIR: return "no air reference";
    case REASON_NEVER_IN_SOIL: return "never in soil";
    case REASON_OUT_OF_SOIL: return "out of the soil";
    case REASON_PAUSED_RETURN: return "paused (return)";
    case REASON_WAITING: return "waiting for a watering";
  }
  return "?";
}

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

// 2026-12-09 (maintainer): the air Cd a probe falls back to when it has none of its own. Sensor 14's,
// global for now, to be refined. Equal to slope.ts DEFAULT_AIR_CD_PF (verify_slope_rule_cpp.mjs checks).
static const double DEFAULT_AIR_CD_PF = 23.7825;

// 2026-12-23 (maintainer): the simple watering timer's clock, slope.ts timerClock(): the insertion, then every
// watering, slow soak and hour the soil stays saturated. Constants equal to slope.ts WATER_TIMER.
static const double TIMER_HOLD = 430.0;
static const double TIMER_RISE = 800.0;
static const int TIMER_RISE_H = 24;

struct TimerClock
{
  int at = -1;          // index into the run, -1: never in soil
  bool wetted = false;  // false: it still runs from the insertion (or from the record's edge)
};

static inline TimerClock timerClock(const Run& run)
{
  TimerClock out;
  if (run.segments.empty()) return out;
  const Segment& seg = run.segments.back();
  const int n = (int)run.hours.size();
  Vec<uint8_t> isEvent(n, 0);
  for (const Watering& w : seg.waterings)
  {
    isEvent[w.i] = 1;
    if (w.settleFrom >= 0) isEvent[w.settleFrom] = 1;
  }
  out.at = seg.start;
  double peak = -INFINITY;
  int since = seg.start;
  for (int i = seg.start; i < n; i++)
  {
    if (isEvent[i]) { out.at = i; out.wetted = true; peak = -INFINITY; since = i; }
    const double y = run.hours[i].y;
    if (!has(y) || run.ctx[i] == AIR || run.ctx[i] == GAP) continue;
    if (out.wetted)
    {
      peak = std::max(peak, y);
      if (y >= peak - TIMER_HOLD) out.at = i;
    }
    double a = NA, b = NA, now = 0, low = INFINITY;
    int count = 0;
    for (int j = std::max(since, i - TIMER_RISE_H - 2); j <= i; j++)
    {
      const double q = run.hours[j].y;
      if (!has(q) || run.ctx[j] == AIR || run.ctx[j] == GAP) continue;
      if (++count >= 3)
      {
        now = std::max(std::min(a, b), std::min(std::max(a, b), q));  // median of 3
        low = std::min(low, now);
      }
      a = b;
      b = q;
    }
    if (count >= 3 && now - low >= TIMER_RISE) { out.at = i; out.wetted = true; peak = y; since = i; }
  }
  return out;
}

struct Status
{
  bool ready = false;
  Reason reason = REASON_NO_HOURS;
  bool learning = false;
  bool uncertain = false;
  bool outOfSoil = false;     // the latest usable hour reads as air: the card says NOT IN SOIL
  State verdict = LEARNING;   // meaningful when ready
  double percent = NA;        // display percent (encoded for the alert states)
  double ratio = NA;
  double waterLeft = NA;      // water left at the latest hour (unclamped), NaN without R/C
  double level = NA;          // the LEVEL the rule ran with
  double lastWateredHour = NA;
  double hoursSinceWatering = NA;
  double cdAir = NA;
  bool cdAirAuto = false;
  bool cdAirDefault = false;  // cdAir is DEFAULT_AIR_CD_PF, not this probe's
  // Receiver only: the hour the current measurement period (the run's last segment) starts, NA none.
  double segmentStartHour = NA;
  double alertHour = NA;      // receiver only: the hour the standing WATER NOW started, NA none
  int waterDays = 0;          // 2026-12-17: the watering timer's days (applyWaterDays), 0 = slope rule
  double timerHour = NA;      // 2026-12-23: the watering timer's clock (timerClock); the slope rule ignores it
  bool timerWetted = false;   // receiver only: a wetting set timerHour, not the start of the record or pot
  bool fresh = false;         // receiver only: the watering is this hour's and unconfirmed: show it, store nothing
};

static inline Status slopeStatus(const Vec<Row>& rows, double storedCdAir, double nowHour,
                                 const SlopeParams& S = SlopeParams())
{
  Status st;
  st.level = S.level;
  if (rows.empty()) { st.reason = REASON_NO_HOURS; return st; }
  const double autoCd = !has(storedCdAir) ? autoAirCd(rows) : NA;
  st.cdAir = has(storedCdAir) ? storedCdAir : has(autoCd) ? autoCd : DEFAULT_AIR_CD_PF;
  st.cdAirAuto = !has(storedCdAir) && has(autoCd);
  st.cdAirDefault = !has(storedCdAir) && !has(autoCd);
  if (!has(st.cdAir)) { st.reason = REASON_NO_AIR; st.uncertain = true; return st; }
  const Run run = runBalance(rows, st.cdAir);
  const int lastIdx = (int)run.ctx.size() - 1;
  int latest = lastIdx;
  while (latest > 0 && (run.ctx[latest] == GAP || run.ctx[latest] == HOT)) latest--;
  st.outOfSoil = run.ctx[latest] == AIR;
  if (run.segments.empty()) { st.reason = REASON_NEVER_IN_SOIL; st.learning = true; return st; }
  st.segmentStartHour = (double)run.first + run.segments.back().start;
  const Hourly sl = slopeHourly(run, S);
  const int c = sl.cycle[lastIdx];
  if (c >= 0)
  {
    st.lastWateredHour = (double)run.first + c;
    st.hoursSinceWatering = nowHour - st.lastWateredHour;
  }
  const TimerClock clock = timerClock(run);
  if (clock.at >= 0) st.timerHour = (double)run.first + clock.at;
  st.timerWetted = clock.wetted;
  if (st.outOfSoil) { st.reason = REASON_OUT_OF_SOIL; st.uncertain = true; return st; }
  if (run.pausedReturn[latest])
  {
    // After hours in air a new segment is certain: LEARNING already (slope.ts).
    bool seenAir = false;
    for (int j = latest; j >= 0 && (run.ctx[j] != SOIL || run.pausedReturn[j]); j--) if (run.ctx[j] == AIR) seenAir = true;
    st.reason = REASON_PAUSED_RETURN;
    st.learning = seenAir;
    st.uncertain = !seenAir;
    return st;
  }
  // 2026-12-24: a watering shows in the hour it happens. The hours after it decide whether it stays (slope.ts).
  if (sl.freshAt >= 0)
  {
    st.fresh = true;
    st.ready = true;
    st.reason = REASON_OK;
    st.verdict = OK;
    st.percent = has(sl.freshLeft) ? std::max(1.0, std::min(100.0, sl.freshLeft)) : 100.0;
    st.waterLeft = sl.freshLeft;
    st.lastWateredHour = (double)run.first + sl.freshAt;
    st.hoursSinceWatering = nowHour - st.lastWateredHour;
    st.timerHour = st.lastWateredHour;
    st.timerWetted = true;
    return st;
  }
  const State verdict = sl.state[lastIdx];
  if (verdict == LEARNING) { st.reason = REASON_WAITING; st.learning = true; return st; }
  st.ready = true;
  st.reason = REASON_OK;
  st.verdict = verdict;
  st.percent = verdict == OK ? sl.percent[lastIdx] : verdict == WATER_NOW ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  st.ratio = sl.ratio[lastIdx];
  st.waterLeft = sl.left[lastIdx];
  if (sl.fired[lastIdx] >= 0) st.alertHour = (double)run.first + sl.fired[lastIdx];
  return st;
}

// JavaScript's Math.round (halves toward +infinity).
static inline double jsRound(double x) { return std::floor(x + 0.5); }

// 2026-12-17 (maintainer): the WATERING TIMER, slope.ts applyWaterDays. A card with moisture.waterDays
// keeps the rule's watering detection (lastWateredHour) and drops its dryness verdict: WATER NOW once
// waterDays days have passed since the last detected watering, OVERDUE overdueAfterH after that. Out of
// soil stays NOT IN SOIL; no watering seen in this pot reads LEARNING until one.
static const int WATER_DAYS_MIN = 1;
static const int WATER_DAYS_MAX = 60;

// slope.ts waterDaysOf: whole days 1..60, or 0 (the timer is off).
static inline int waterDaysOf(double v)
{
  if (!has(v) || !(v > 0)) return 0;
  const double d = jsRound(v);
  return (int)std::max((double)WATER_DAYS_MIN, std::min((double)WATER_DAYS_MAX, d));
}

static inline Status applyWaterDays(Status st, int waterDays, double nowHour, const SlopeParams& S = SlopeParams())
{
  if (waterDays <= 0) return st;
  st.waterDays = waterDays;
  if (st.outOfSoil || st.reason == REASON_NO_HOURS) return st;
  if (has(st.timerHour)) st.lastWateredHour = st.timerHour;
  if (!has(st.lastWateredHour))
  {
    st.ready = false;
    st.reason = REASON_WAITING;
    st.learning = true;
    st.uncertain = false;
    st.verdict = LEARNING;
    st.percent = NA;
    st.ratio = NA;
    return st;
  }
  const double since = nowHour - st.lastWateredHour;
  const double dueH = (double)waterDays * 24.0;
  const State verdict = since >= dueH + S.overdueAfterH ? OVERDUE : since >= dueH ? WATER_NOW : OK;
  st.ready = true;
  st.reason = REASON_OK;
  st.learning = false;
  st.uncertain = false;
  st.verdict = verdict;
  st.percent = verdict == OK ? std::max(1.0, std::min(100.0, 100.0 * (1.0 - since / dueH)))
             : verdict == WATER_NOW ? WATER_NOW_PERCENT : OVERDUE_PERCENT;
  st.hoursSinceWatering = since;
  return st;
}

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

} // namespace slope_rule
