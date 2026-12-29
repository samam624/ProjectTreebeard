// SlopeLocal.h (the receiver's own MSV4 answers: hourly store, clock, persistence, the soil rule of WaterLeft.h and
// the days timer of WaterTimer.h) run on the host against a simulated probe, with an in-memory LittleFS
// (slope_local_host_stubs.h). It checks what the comparison with the cloud (verify_water_left.mjs) cannot: the
// receiver's own record over time.
//   - 6 h powered in air, then into soil; three weekly waterings, then none.
//   - The probe's air reference outlives the air hours it was learned from, which leave the 30-day record (2026-12-08).
//   - The pot goes WATER NOW then OVERDUE after the waterings stop, and stays OVERDUE past day 30.
//   - A restart (receiver off 2 h) keeps the record and the air reference, and the clock measures the
//     time off from the probe's wake counter.
//   - The days timer: waterings, rain, slow soaks, a new pot, a switch from the soil rule and back.
//   - A changed reminder setting shows at once, and every probe number has a place.
// And from reviews:
//   - the probe silent 100 h with the receiver on: it may be another pot, so no OVERDUE from before the silence;
//   - the air reference is the median of ALL the air hours before insertion, not the first three;
//   - the real time, once told, comes back after a restart with no cloud and no phone (2026-12-13);
//   - a save cut short (power cut before the rename, or a failed rename) does not lose the record;
//   - a probe that changed how often it reports while the receiver was off does not spoil the clock (2026-12-25);
//   - a reset heard of days late keeps the hours since it was made;
//   - an hour of repeated packets alone is not a probe out of its soil.
// Build and run: node DisplayCenter/tests/verify_slope_local.mjs [-v]
#include "slope_local_host_stubs.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/watering/SlopeLocal.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static const int64_t WAKE_US = 10LL * 60LL * 1000000LL; // the probe's 10-minute cadence
static const uint8_t SENSOR = 12;
static uint32_t wake = 100;
static double realHours = 0;   // true time since the start, in hours

// Simulated pot: water fraction w, exponential drying (tau 3 days), refilled at each watering.
static double w = 0.9;
static const double TAU_H = 72.0;
static double tauH = TAU_H;   // scenarioWetPot dries far slower

static uint16_t airCdCenti = 1350;  // Cd in air, 0.01 pF

static SensorReading reading(bool inAir)
{
  SensorReading r;
  r.wake = wake;
  r.msv4 = true;
  r.hasRaw = true;
  r.wideRaw = true;
  r.tankPhase = 1;
  r.boardTempValid = true;
  const double diurnal = std::sin(realHours / 24.0 * 2 * 3.14159265358979);
  r.rawBoardTempQuarterC = (int16_t)std::lround((20.0 + diurnal) * 4);
  const double noise = std::sin(wake * 12.9898) * 0.5; // small and deterministic
  if (inAir)
  {
    r.rawFdcCounts = 4000000UL;                                   // open
    r.rawBareTankFdcCounts = ((uint32_t)airCdCenti << 16) | 0;     // Cd (13.50 pF), Cm 0
    r.measuredMoisture = 0;
  }
  else
  {
    const double cx = 1.0 + 8.0 * w;                               // pF over air
    const double cdCenti = (13.50 + cx) * 100 + noise;
    const double cmDeci = (15.0 + 15.0 * w) * 10 + noise;
    r.rawBareTankFdcCounts = ((uint32_t)std::lround(cdCenti) << 16) | (uint32_t)std::lround(cmDeci);
    r.rawFdcCounts = (uint32_t)std::lround((2000.0 + 20000.0 * (1 - w)) * 10);
    r.measuredMoisture = (uint16_t)std::lround(3000 + 30000 * w + noise * 20);
  }
  r.moisture = r.measuredMoisture;
  return r;
}

// One wake: the probe reports, the receiver ingests and ticks.
static void checkAnswer();

static void step(bool inAir, bool receiverOn = true, bool heard = true)
{
  realHours += 1.0 / 6.0;
  if (!inAir) w *= std::exp(-(1.0 / 6.0) / tauH);
  wake++;
  if (!receiverOn) return;
  fakeUptimeUs += WAKE_US;
  if (heard)
  {
    const SensorReading r = reading(inAir);
    slopeLocalIngest(SENSOR, r);
  }
  slopeLocalTick();
  checkAnswer();
}

static const SlopeSlot* slot()
{
  const int s = slopeFindSlot(SENSOR);
  return s < 0 ? nullptr : &slopeSlots[s];
}

// After every packet: the card's fields say what the rule decided, and so does the dry/wet pair kept for older readers.
static void checkAnswer()
{
  const SlopeSlot* sl = slot();
  AutoCalState a;
  if (!sl || !slopeLocalAnswer(SENSOR, a)) return;
  if (!a.ready)
  {
    CHECK(a.verdict == WaterVerdict::None && a.waterLeft == -1, "no answer, but verdict %d and %d %% left", (int)a.verdict, a.waterLeft);
    return;
  }
  const auto rule = (msv4_soil::State)sl->verdict;
  const double shown = std::round((double)(sl->latestDisplayMoisture - a.dryBound) * 100 / (a.wetBound - a.dryBound));
  const auto range = shown <= -21 ? WaterVerdict::Overdue : shown < 0 ? WaterVerdict::WaterNow : WaterVerdict::Ok;
  const auto want = rule == msv4_soil::OK ? WaterVerdict::Ok : rule == msv4_soil::WATER_NOW ? WaterVerdict::WaterNow : WaterVerdict::Overdue;
  CHECK(a.verdict == want && range == want, "the rule says %d, the card %d, the range %d", (int)want, (int)a.verdict, (int)range);
  CHECK(std::isnan(sl->waterLeft) ? a.waterLeft == -1
        : std::fabs(a.waterLeft - std::max(want == WaterVerdict::Ok ? 1.0 : 0.0, std::min(100.0, (double)sl->waterLeft))) <= 0.51,
        "the rule has %.2f %% left, the card %d", sl->waterLeft, a.waterLeft);
}

static const char* verdictName()
{
  const SlopeSlot* sl = slot();
  if (!sl || !sl->hasAnswer) return "none";
  if (sl->answer.ready) return msv4_soil::stateText((msv4_soil::State)sl->verdict);
  return msv4_soil::reasonText((msv4_soil::Reason)sl->reason);
}

static void restart(double offHours)
{
  // Everything in RAM is gone; LittleFS (hostFiles) stays. Power is back.
  hostPoweredOff = false;
  hostPowerCutAtRename = false;
  hostRenameFails = false;
  hostFaultTarget.clear();
  slopeSlots = nullptr;
  slopeLocalReady = false;
  slopeClockResolved = false;
  slopeClockFrom = SlopeClockFrom::Zero;
  slopeClockOutageMs = 0;
  slopeLastRunMs = 0;
  slopeLastClockSaveMs = 0;
  hostLiveClockOffsetMs = 0;
  // The receiver is off: the probe keeps waking and the pot keeps drying.
  for (int k = 0; k < (int)std::lround(offHours * 6); k++) step(false, false);
  fakeUptimeUs = 2000000; // 2 s into the new boot
  slopeLocalBegin();
}

// A new receiver with an empty flash and a new probe.
static void fresh()
{
  hostFiles.clear();
  restart(0);
  slopeClockSavedMs = 0;
  wake = 100;
  realHours = 0;
  w = 0.9;
  tauH = TAU_H;
  airCdCenti = 1350;
  fakeUptimeUs = 1000000;
  slopeLocalBegin();
}

static int64_t trueUtcMs();
static void tellTime(int64_t errorMs);

// No speed history, wall clock or cloud needed for the soil threshold.
static void scenarioWaterLeft()
{
  using namespace msv4_soil;
  const int defaultLine = water_left::threshold(0);
  CHECK(defaultLine == 10 && water_left::threshold(20) == 20 && water_left::threshold(2) == 5 &&
        water_left::threshold(70) == 60, "default and limits");
  water_left::Memory m;
  m.valid = true;
  m.hour = 12;
  m.floor = 1;
  m.left = 10.1;
  CHECK(water_left::status(m, 12, defaultLine).verdict == msv4_soil::OK, "above the default threshold");
  m.left = 10;
  CHECK(water_left::status(m, 12, defaultLine).verdict == WATER_NOW, "default includes exactly 10 percent");
  Row r;
  auto start = [&]() {
    m = water_left::Memory{};
    r = Row{};
    r.n = 6; r.tip = 20; r.csGiven = true; r.cs = 10; r.rsoil = 1000;
  };
  auto hour = [&](int t, int line = 20) { r.hour = t; water_left::advance(m, r, false, line); };
  // Resistance that puts water left at a level, on a pot whose 100 % is 1000 ohm over 10 pF at 20 C.
  auto at = [&](double left) { r.rsoil = 1000 * std::exp(4.25 * (1 - left / 100)); };

  // A plain dry-down: the six-hour curve and the hour the reminder starts.
  start();
  for (int t = 0; t < 24; ++t) hour(t);
  CHECK(m.left == 100 && m.alert < 0, "settled wet reference");
  for (int t = 24; t < 80; ++t) {
    r.rsoil = 1000 * std::exp(0.07 * (t - 23));
    hour(t);
    const double expected = 100 * (1 - 0.07 * (t - 25.5) / 4.25);
    if (t >= 30) CHECK(std::fabs(m.left - expected) < 1e-4, "six-hour curve at %d", t);
    if (t == 74) CHECK(m.alert < 0, "no early warning");
    if (t == 75) CHECK(m.alert == 75, "first hour at or below 20 percent");
  }
  CHECK(m.wet < 0, "drying is not a watering");
  CHECK(water_left::status(m, 79, 5).verdict == msv4_soil::OK, "lowering the line clears a premature alert");
  CHECK(water_left::status(m, 79, 20).verdict == WATER_NOW, "raising the line rechecks the current level");
  r.rsoil = 1000;
  hour(79);
  CHECK(m.alert == 79 && m.wet < 0, "the same hour is never counted twice");
  // One wet hour is a watering: the card changes at once.
  hour(80);
  CHECK(m.wet == 80 && m.alert < 0 && std::fabs(m.left - 100) < 1e-4, "a watering shows in its first hour");
  const double priorFloor = m.floor;
  r.rsoil = 1200;
  for (int t = 81; t <= 90; ++t) hour(t);
  CHECK(m.floor == priorFloor, "the first six hours drain and five samples cannot set 100 percent");
  hour(91);
  CHECK(std::fabs(m.floor - std::log(120.0)) < 1e-6, "the first watering replaces the insertion");
  r.rsoil = 600;
  hour(100);
  CHECK(m.wet == 80, "nothing counts for a day after a watering");
  r.rsoil = 1200;
  for (int t = 101; t < 130; ++t) hour(t);
  r.hour = 130;
  water_left::advance(m, r, true, 20);
  CHECK(water_left::status(m, 130, 20).outOfSoil && !has(m.floor) && m.wet < 0, "air forgets the pot");

  // Heat alone: resistance falls to 58 % while the soil warms 20 C. Corrected for heat it falls to 74 %.
  start();
  r.tip = 12;
  for (int t = 0; t < 60; ++t) hour(t);
  r.rsoil = 580;
  r.tip = 32;
  hour(60);
  CHECK(m.wet < 0, "warming is not a watering");

  // Rain on a pot at WATER NOW. A drizzle over a day counts like a pour.
  start();
  for (int t = 0; t < 30; ++t) hour(t);
  at(8);
  for (int t = 30; t < 60; ++t) hour(t);
  CHECK(m.alert >= 0, "dry pot asks for water");
  at(15);
  for (int t = 60; t < 70; ++t) hour(t);
  CHECK(m.alert >= 0 && m.wet < 0, "a few points up do not cancel WATER NOW");
  for (int t = 70; t < 82; ++t) { at(15 + (95 - 15) * (t - 69) / 12.0); hour(t); }
  CHECK(m.wet > 60 && m.alert < 0, "a 12 hour drizzle is a watering");
  for (int t = 82; t < 110; ++t) hour(t);
  CHECK(m.left > 90 && m.alert < 0, "soaked again (%.1f)", m.left);

  // Light rain clears the reminder but does not become the pot's 100 percent.
  start();
  for (int t = 0; t < 30; ++t) hour(t);
  at(8);
  for (int t = 30; t < 60; ++t) hour(t);
  at(50);
  for (int t = 60; t < 90; ++t) hour(t);
  CHECK(m.wet == 60 && m.alert < 0 && std::fabs(m.left - 50) < 0.1, "half soaked reads half full (%.1f)", m.left);
  at(9);
  for (int t = 90; t < 100; ++t) hour(t);
  CHECK(m.alert >= 90 && m.alert < 100, "and the reminder comes back at the same dryness");

  // Three waterings are kept, and the median of them is 100 percent.
  start();
  int t0 = 0;
  for (; t0 < 30; ++t0) hour(t0);
  auto cycle = [&](double left, double expected) {
    at(10);
    for (int k = 0; k < 30; ++k) hour(t0++);
    at(left);
    for (int k = 0; k < 30; ++k) hour(t0++);
    CHECK(std::fabs(100 * (1 - (m.floor - std::log(100.0)) / 4.25) - expected) < 0.1, "reference after %.0f is %.1f, expected %.1f",
          left, 100 * (1 - (m.floor - std::log(100.0)) / 4.25), expected);
  };
  cycle(100, 100);
  cycle(90, 95);
  cycle(110, 100);   // one extra-heavy watering does not move it
  cycle(92, 92);     // the oldest leaves: the median of 90, 110 and 92
  cycle(40, 92);     // too light to count

  // A gap over three days may be another pot: no reminder until the next watering.
  at(5);
  t0 += 100;
  for (int k = 0; k < 40; ++k) hour(t0++);
  CHECK(m.needsWatering && m.alert < 0 && !has(m.floor), "a long silence waits for a watering");
  at(100);
  for (int k = 0; k < 14; ++k) hour(t0++);
  CHECK(m.wet == t0 - 14 && has(m.floor) && m.left > 99, "then starts again");
  r.tip = NA;
  hour(t0++);
  CHECK(!m.valid && m.alert < 0, "missing temperature cannot trigger");

  fresh();
  for (int k = 0; k < 36; ++k) step(true);
  w = 1;
  for (int k = 0; k < 6 * 60; ++k) step(false);
  const int lastHour = slot()->water.hour;
  const double floor = slot()->water.floor;
  CHECK(has(floor), "checkpoint has a wet reference");
  restart(0);
  CHECK(slot()->water.hour == lastHour && slot()->water.floor == floor, "checkpoint restored exactly");
  // A reset made before this pot's first hour, heard of only now: nothing to clear.
  const int kept = slot()->count;
  slopeRequestReset(SENSOR, 100);
  step(false);
  CHECK(slot()->resetAt == 0 && slot()->count >= kept, "a reset waits until the time is known");
  tellTime(0);
  step(false);
  CHECK(slot()->resetAt == 100 && slot()->count >= kept && slot()->water.floor == floor,
        "a reset older than the record clears nothing (%d of %d hours, floor %.3f of %.3f)",
        slot()->count, kept, slot()->water.floor, floor);
  for (int k = 0; k < 12; ++k) step(false);
  restart(0);
  CHECK(slot()->resetAt == 100 && slot()->count >= kept && slot()->water.floor == floor, "and stays kept over a restart");
  for (int k = 0; k < 6; ++k) step(false);
  tellTime(0);
  const uint32_t resetAt = (uint32_t)(trueUtcMs() / 1000);
  slopeRequestReset(SENSOR, resetAt);
  for (int k = 0; k < 12; ++k) step(false);
  CHECK(!has(slot()->water.floor) && slot()->resetAt == resetAt && slot()->count < kept, "reset invalidates the old reference");
  for (int k = 0; k < 6 * 24; ++k) step(false);
  slopeRequestReset(SENSOR, resetAt);
  slopeRequestReset(SENSOR, 100);
  step(false);
  CHECK(has(slot()->water.floor), "repeated and older reset timestamps ignored");

  // Save partway through a watering's first day, then carry on exactly where it was.
  SlopeSlot saved = *slot();
  auto run = [&](water_left::Memory& x, int from, int to) {
    for (int t = from; t < to; ++t) {
      r = Row{};
      r.hour = t; r.n = 6; r.tip = 20; r.csGiven = true; r.cs = 10;
      r.rsoil = t < 60 ? 1000 * std::exp(0.05 * t) : 900 + t;
      water_left::advance(x, r, false, 10);
    }
  };
  saved.water = water_left::Memory{};
  run(saved.water, 0, 73);
  CHECK(saved.water.wet == 60 && has(saved.water.vote), "a watering whose level is still settling");
  auto uninterrupted = saved.water;
  CHECK(slopeSaveSlot(saved), "save it");
  saved.water = water_left::Memory{};
  CHECK(slopeLoadSlot(SENSOR, saved), "load it");
  run(saved.water, 73, 140);
  run(uninterrupted, 73, 140);
  CHECK(!memcmp(&saved.water, &uninterrupted, sizeof(uninterrupted)), "a restart changes nothing");

  // Files from the two older rules keep their rows and reset time, and are run through this rule again.
  char path[24];
  slopeSlotPath(SENSOR, path, sizeof(path));
  auto& bytes = hostFiles[path];
  SlopeFileHeader head;
  memcpy(&head, bytes.data(), sizeof(head));
  const size_t rows = head.count * sizeof(SlopeHourRec);
  const size_t offset = sizeof(head) + rows;
  for (const auto& [flag, size] : {std::pair<uint16_t, size_t>{SLOPE_FILE_WATER_V1, 936}, {SLOPE_FILE_WATER_V2, 872}}) {
    head.flags = (head.flags & SLOPE_FILE_CDAIR_LEARNED) | flag;
    head.checksum = 0;
    head.checksum = slopeChecksum((const uint8_t*)&head, sizeof(head)) ^ slopeChecksum(bytes.data()+sizeof(head), rows);
    memcpy(bytes.data(), &head, sizeof(head));
    bytes.resize(offset + size + 8, 7);
    const uint32_t checksum = slopeChecksum(bytes.data()+offset, size) ^ saved.resetAt;
    memcpy(bytes.data()+offset+size, &saved.resetAt, 4);
    memcpy(bytes.data()+offset+size+4, &checksum, 4);
    CHECK(slopeLoadSlot(SENSOR, saved) && saved.count == head.count && saved.resetAt == resetAt &&
          saved.water.hour < 0 && !has(saved.water.floor), "old file (%d bytes) kept for replay", (int)size);
  }
  bytes.back() ^= 1;
  CHECK(!slopeLoadSlot(SENSOR, saved), "an old file's checksum is still enforced");
}

static void scenarioFirstDay()
{
  using namespace msv4_soil;
  for (bool heat : {false, true}) {
    water_left::Memory m;
    Row r;
    r.n = 6; r.csGiven = true; r.cs = 10;
    for (int t = 0; t <= 240; t++) {
      const bool missed = (t >= 11 && t < 24) || (t >= 59 && t < 72);
      if (missed && !heat) continue;
      r.hour = t;
      r.tip = missed ? 33 : 20;
      r.rsoil = (t < 48 ? 15000 : 1500 * std::exp(4.1 * (t - 48) / 192)) / (1 + 0.02 * (r.tip - 20));
      water_left::advance(m, r, false, 10);
      if (t == 24) CHECK(has(m.floor), "salvage cool readings after insertion");
    }
    CHECK(m.wet == 48 && has(m.refs[2]) && m.left < 10 && water_left::status(m, 240, 10).verdict == WATER_NOW,
          "missed windows (heat %d): the first watering replaces the dry insertion", heat);
  }

  water_left::Memory m;
  Row r;
  r.n = 6; r.csGiven = true; r.cs = 10; r.tip = 20;
  for (int t = 0; t <= 120; t++) {
    if ((t >= 3 && t < 25) || (t >= 33 && t < 55)) continue;
    r.hour = t;
    r.rsoil = t < 30 ? 18000 : t < 33 ? 1000 : 24000;
    water_left::advance(m, r, false, 10);
  }
  CHECK(m.wet == 30 && !has(m.floor) && !has(m.left) && !water_left::status(m, 120, 10).ready,
        "no settled data: neither late dry soil nor a watering alone is 100 percent");
  m.left = 100;
  CHECK(!water_left::status(m, 120, 10).ready, "old checkpoint with no reference must relearn");
  for (int t = 121; t < 145; t++) {
    r.hour = t; r.rsoil = 1200;
    water_left::advance(m, r, false, 10);
  }
  CHECK(m.wet == 121 && has(m.floor) && m.valid, "a later watering recovers calibration");
}

static void scenarioDrySoil()
{
  fresh();
  auto& s = slopeSlots[0];
  slopeResetSlot(s, SENSOR);
  s.storedCdAir = 15;
  s.latestDisplayValid = true;
  for (int t = 0; t <= 241; ++t) {
    const double ramp = std::max(0.0, std::min(1.0, (t - 24) / 95.0));
    const double r = t < 120 ? 1500 + 80500 * ramp : 86000;
    const double cd = t < 120 ? 25 - 8.8 * ramp : 16.1;
    SlopeSample p{};
    p.parsed = p.tipValid = 1;
    p.tipQuarterC = 100;
    p.cdCenti = std::lround(cd * 100);
    p.cmDeci = 300;
    p.rsoilDeci = std::lround(r * 10);
    p.moisture = std::lround(10000 * std::log10(400000 / r));
    if (t == 241) { p.rsoilDeci = SLOPE_LOCAL_RSOIL_OPEN_DECIOHM; p.cdCenti = 1500; p.cmDeci = 0; p.moisture = 0; }
    s.latestDisplayMoisture = p.moisture;
    slopeAppendHour(s, t, slopeAggregate(&p, 1));
    slopeRunSlot(0, t+1, nullptr, 0);
    if (t >= 119 && t <= 240)
      CHECK(!s.water.outside && s.answer.ready && s.verdict == msv4_soil::OVERDUE, "dry soil at %d keeps its alert", t);
    if (t == 125) {
      CHECK(slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s), "restart just before the six-hour boundary");
      s.latestDisplayValid = true;
    }
  }
  CHECK(s.answer.outOfSoil && !s.answer.ready && !msv4_soil::has(s.water.floor), "real removal still clears the pot");
}

static void scenarioLongTimer()
{
  fresh();
  auto& s = slopeSlots[0];
  slopeResetSlot(s, SENSOR);
  s.storedCdAir = 15;
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  SlopeSample p{};
  p.parsed = p.tipValid = 1;
  p.tipQuarterC = 80;
  p.cdCenti = 2500;
  p.cmDeci = 300;
  p.rsoilDeci = 60000;
  p.moisture = 20000;
  cardWaterDays[SENSOR] = 40;
  const int end = 48 * 24;
  for (int t = 0; t < end; ++t) {
    slopeAppendHour(s, t, slopeAggregate(&p, 1));
    if (t % 24 == 23) slopeRunSlot(0, t+1, nullptr, 0);
  }
  CHECK(s.truncated && s.verdict == msv4_soil::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "timer starts at insertion and outlives the hourly record");
  cardWaterDays[SENSOR] = 0;
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.water.wet < 0 && slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s), "restart in soil mode before any watering");
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 40;
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.verdict == msv4_soil::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "switching back must keep 48 elapsed days, got %.2f", s.answer.daysSinceLastWatering);
  s.timerHour = -1; // a file from before 2026-12-25, saved in soil mode without a timer origin
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.verdict == msv4_soil::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "recover insertion from a soil checkpoint older than the record");
  cardWaterDays[SENSOR] = 0;
  p.rsoilDeci = SLOPE_LOCAL_RSOIL_OPEN_DECIOHM;
  p.cdCenti = 1500;
  p.cmDeci = 0;
  p.moisture = 0;
  slopeAppendHour(s, end, slopeAggregate(&p, 1));
  slopeRunSlot(0, end+1, nullptr, 0);
  CHECK(s.answer.outOfSoil && s.timerHour < 0, "removal in soil mode clears the old timer");
}

// Any watering restarts the days, and rain that keeps the soil soaked holds them full (maintainer, 2026-12-23).
// Resistance dries 12 % a day here; the moisture number follows it.
static void scenarioTimerWeather()
{
  fresh();
  auto& s = slopeSlots[0];
  slopeResetSlot(s, SENSOR);
  s.storedCdAir = 15;
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 5;
  int t = 0;
  double r = 3000;
  auto sampleOf = [](double ohm) {
    SlopeSample p{};
    p.parsed = p.tipValid = 1;
    p.tipQuarterC = 80;
    p.cdCenti = ohm > 0 ? 2500 : 1500;
    p.cmDeci = ohm > 0 ? 300 : 0;
    p.rsoilDeci = ohm > 0 ? (uint32_t)std::lround(ohm * 10) : SLOPE_LOCAL_RSOIL_OPEN_DECIOHM;
    p.moisture = ohm > 0 ? (uint16_t)std::lround(10000 * std::log10(400000 / ohm)) : 0;
    return p;
  };
  auto hour = [&](double ohm) {
    const SlopeSample p = sampleOf(ohm);
    slopeAppendHour(s, t++, slopeAggregate(&p, 1));
    slopeRunSlot(0, t, nullptr, 0);
  };
  auto dry = [&](int hours) { for (int k = 0; k < hours; k++) hour(r *= std::exp(0.12 / 24)); };

  dry(96);
  CHECK(s.timerHour == 0 && std::fabs(s.answer.daysSinceLastWatering - 4) < 0.01, "timer: from the insertion, not hour %d", (int)s.timerHour);

  r = 1500;
  for (int k = 0; k < 72; k++) hour(r * (1 + 0.02 * std::sin(k)));  // rain for three days
  CHECK(s.timerHour >= t - 3 && s.percent > 95, "timer: stays full through three days of rain (hour %d of %d)", (int)s.timerHour, t);
  const int rained = t;
  dry(72);
  CHECK(s.timerHour >= rained - 1 && s.timerHour <= rained + 24, "timer: counts from the end of the rain, hour %d, not %d", rained, (int)s.timerHour);

  const int held = s.timerHour;
  for (int k = 0; k < 24; k++) hour(r * (1 - 0.06 * std::sin(k * 0.26)));  // a day of small ups and downs
  CHECK(s.timerHour == held, "timer: a 6 %% wobble is no watering (hour %d)", (int)s.timerHour);

  for (int k = 0; k < 12; k++) hour(r *= 0.98);                    // a drizzle: 21 % over 12 h
  CHECK(s.timerHour >= t - 4 && s.water.wet < t - 100, "timer: a slow soak too light for the soil rule restarts it (hour %d of %d)", (int)s.timerHour, t);
  dry(72);
  hour(r *= 0.75);                                                  // a small watering in one hour
  hour(r);
  CHECK(s.timerHour >= t - 2, "timer: so does a small watering (hour %d of %d)", (int)s.timerHour, t);

  dry(48);
  const int before = s.timerHour;
  for (int k = 0; k < 6; k++) hour(r * 1.6);                        // pushed or pulled: drier, not wetter
  CHECK(s.timerHour == before, "timer: a drier step is no watering (hour %d)", (int)s.timerHour);
  r *= 1.6;

  // The hour in progress shows a watering at once and keeps nothing until it ends. Drier than after the last one, so only
  // the soil rule can tell it from the three readings it takes to see a climb.
  dry(120);
  const int kept = s.timerHour;
  const SlopeSample wet = sampleOf(r * 0.5);
  slopeRunSlot(0, t, &wet, 1);
  CHECK(s.answer.daysSinceLastWatering == 0 && s.percent == 100 && s.timerHour == kept, "timer: a watering shows at once, on a copy");
  slopeRunSlot(0, t, nullptr, 0);
  CHECK(s.answer.daysSinceLastWatering * 24 == t - kept, "timer: and is gone again if the hour was dry");

  // A card switched to the soil rule and back keeps counting, with a watering in between.
  cardWaterDays[SENSOR] = 0;
  r = 1500;
  hour(r);
  const int poured = t - 1;
  dry(96);
  CHECK(slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s), "timer: saved in soil mode");
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 5;
  slopeRunSlot(0, t, nullptr, 0);
  CHECK(s.timerHour >= poured && s.timerHour <= poured + 24, "timer: counted the watering while the soil rule was on (hour %d, not %d)", (int)s.timerHour, poured);

  // Out of the soil, then into another pot.
  hour(0);
  CHECK(s.answer.outOfSoil && s.timerHour < 0, "timer: NOT IN SOIL ends the count");
  for (int k = 0; k < 5; k++) hour(0);
  r = 6000;
  dry(30);
  CHECK(s.timerHour == t - 30 && !s.answer.outOfSoil, "timer: a new pot starts at zero, hour %d, not %d", t - 30, (int)s.timerHour);
}

// Rain that outlasts the 30 days of kept hours (review of 2026-12-25: WATER NOW on day 35, OVERDUE on day 37, in soaked soil).
static void scenarioLongRain()
{
  fresh();
  auto& s = slopeSlots[0];
  slopeResetSlot(s, SENSOR);
  s.storedCdAir = 15;
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 5;
  int t = 0, notFull = 0;
  auto hour = [&](double ohm) {
    SlopeSample p{};
    p.parsed = p.tipValid = 1;
    p.tipQuarterC = 80;
    p.cdCenti = 2500;
    p.cmDeci = 300;
    p.rsoilDeci = (uint32_t)std::lround(ohm * 10);
    p.moisture = (uint16_t)std::lround(10000 * std::log10(400000 / ohm));
    slopeAppendHour(s, t++, slopeAggregate(&p, 1));
    slopeRunSlot(0, t, nullptr, 0);
  };
  auto rain = [&](int days) {
    for (int k = 0; k < days * 24; k++)
    {
      hour(1500 * (1 + 0.02 * std::sin(k)));
      if (s.verdict != msv4_soil::OK || s.answer.daysSinceLastWatering > 0.5) notFull++;
    }
  };
  auto reload = [&] {
    const bool ok = slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s);
    s.latestDisplayValid = true;
    s.latestDisplayMoisture = 20000;
    return ok;
  };

  double r = 3000;
  for (int k = 0; k < 96; k++) hour(r *= std::exp(0.12 / 24));
  rain(33);
  CHECK(s.firstHour > s.water.wet && s.truncated, "long rain: the climb has left the record");
  const float peak = s.timerPeak;
  CHECK(reload() && s.timerPeak == peak && peak > 0, "long rain: the peak survives a restart (%.1f, was %.1f)", s.timerPeak, peak);
  rain(27);
  CHECK(notFull == 0, "long rain: full through 60 days (%d hours were not)", notFull);

  // Dry again: the days count from the end of the rain, also when that is older than the record.
  const int rained = t;
  r = 1500;
  for (int k = 0; k < 40 * 24; k++)
  {
    hour(r *= std::exp(0.12 / 24));
    if (k == 6 * 24) CHECK(s.verdict == msv4_soil::WATER_NOW, "long rain: WATER NOW once 5 dry days are over");
  }
  CHECK(s.firstHour > rained + 24 && s.timerHour >= rained - 1 && s.timerHour <= rained + 24,
        "long rain: 40 dry days on, still from the end of the rain, hour %d, not %d", rained, (int)s.timerHour);

  // Another pot must not inherit the peak.
  t += 100;
  hour(6000);
  CHECK(s.timerHour == t - 1 && !std::isfinite(s.timerPeak), "long rain: a possible new pot starts without a peak");

  // A file from before the peak was kept: the field held 0 or an alert hour. The climb is found again in the kept hours.
  for (int k = 0; k < 48; k++) hour(6000);
  rain(3);
  const int origin = s.timerHour;
  const float found = s.timerPeak;
  s.timerPeak = NAN;
  CHECK(reload() && !std::isfinite(s.timerPeak), "long rain: a file without a peak loads without one");
  slopeRunSlot(0, t, nullptr, 0);
  CHECK(s.timerHour == origin && s.timerPeak == found, "long rain: and finds it again (%.1f, was %.1f)", s.timerPeak, found);
}

// A probe on the default air value can read below it in dry soil. The soil rule then starts at the watering itself, and the
// timer took days to notice that watering (sensor 10's record to 2026-12-12).
static void scenarioTimerLateSoil()
{
  fresh();
  auto& s = slopeSlots[0];
  slopeResetSlot(s, SENSOR);
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 5;
  int t = 0;
  auto hour = [&](double ohm, int cdCenti) {
    SlopeSample p{};
    p.parsed = p.tipValid = 1;
    p.tipQuarterC = 80;
    p.cdCenti = cdCenti;
    p.cmDeci = 300;
    p.rsoilDeci = (uint32_t)std::lround(ohm * 10);
    p.moisture = (uint16_t)std::lround(10000 * std::log10(400000 / ohm));
    slopeAppendHour(s, t++, slopeAggregate(&p, 1));
    slopeRunSlot(0, t, nullptr, 0);
  };
  for (int k = 0; k < 72; k++) hour(14000, 2000);
  CHECK(s.water.start < 0 && s.timerHour == 0, "late soil: only the timer has started (%d, %d)", (int)s.water.start, (int)s.timerHour);
  const int poured = t;
  for (int k = 0; k < 3; k++) hour(2800, 2600);
  CHECK(s.water.start == poured && s.timerHour >= poured, "late soil: the watering restarts the days, hour %d, not %d", poured, (int)s.timerHour);
}

// The dry/wet pair a hosted page or an older reader turns back into a percent must land on the same verdict.
static void scenarioBounds()
{
  using namespace msv4_soil;
  int wrong = 0, none = 0;
  for (double percent : {OVERDUE_PERCENT, WATER_NOW_PERCENT, 1.0, 9.6, 10.0, 47.3, 99.5, 100.0})
    for (int reading = 100; reading <= 65400; reading += 100)
    {
      Status st;
      st.ready = true;
      st.percent = percent;
      st.verdict = percent == OVERDUE_PERCENT ? OVERDUE : percent == WATER_NOW_PERCENT ? WATER_NOW : msv4_soil::OK;
      int32_t dry = 0, wet = 0;
      if (!slopeBounds(st, reading, dry, wet)) { none++; continue; }
      const double shown = (double)(reading - dry) * 100 / (wet - dry);
      if (std::fabs(shown - percent) > 1.1 || dry < 0 || wet > 65535 ||
          (shown <= -21 ? OVERDUE : shown < 0 ? WATER_NOW : msv4_soil::OK) != st.verdict) wrong++;
    }
  CHECK(wrong == 0 && none == 0, "bounds: %d wrong, %d without", wrong, none);
}

static void scenarioPotSwap()
{
  fresh();
  for (int k = 0; k < 36; ++k) step(true);
  for (int k = 0; k < 48 * 6; ++k) step(false);
  tellTime(0);
  slopeLocalTick();
  const auto before = slot()->water.floor;
  const auto air = slot()->storedCdAir;
  CHECK(msv4_soil::has(before) && air > 0, "old pot learned");
  w = 1.0;
  step(false);  // moved with no reading in air
  CHECK(slot()->water.floor == before, "a move alone has no reliable signal");
  const auto at = (uint32_t)(trueUtcMs() / 1000);
  slopeRequestReset(SENSOR, at);
  slopeRequestReset(SENSOR, at - 1);
  sensorDataDirty = false;
  slopeLocalTick(); // same instant, deliberately before the next 10-minute evaluation
  CHECK(sensorDataDirty && slot()->savedResetAt == at && slot()->count == 0 && slot()->sampleCount == 0 &&
        !slot()->answer.ready && !msv4_soil::has(slot()->water.floor), "save the latest reset immediately");
  restart(0);
  CHECK(slot()->savedResetAt == at && slot()->storedCdAir == air && slot()->count == 0 &&
        !msv4_soil::has(slot()->water.floor), "reset survives reboot, preserving the air reference");
  for (int k = 0; k < 24 * 6; ++k) step(false);
  CHECK(slot()->answer.ready && slot()->water.floor != before, "new pot learns independently");
}

static void scenarioSilence();
static void scenarioAirMedian();
static void scenarioInterruptedSave(bool powerCut);
static void scenarioClockWithoutProbe();
static void scenarioDefaultAir();
static void scenarioWaterTimer();
static void scenarioKeptTime();
static void scenarioWetPot();
static void scenarioAlertOutlivesRecord();
static void scenarioRestartAfterWatering();
static void scenarioWateringShowsAtOnce();
static void scenarioWateringEndsAlert();
static void scenarioFirstReading();
static void scenarioClockAfterOutage();
static void scenarioLateReset();
static void scenarioSettingsAtOnce();
static void scenarioRepeatsOnly();
static void scenarioEveryProbe();

static void scenarioFiftyDays()
{
  fresh();
  CHECK(slopeClockResolved, "a fresh receiver starts its clock at once");

  // 6 h powered in air, then into the soil just watered.
  for (int k = 0; k < 36; k++) step(true);
  w = 0.95;
  bool sawWaterNow = false, sawOverdue = false;
  int notOverdueAfter = 0; // answers that left OVERDUE with no watering since
  const int waterDays[] = {3, 10, 17};
  int nextWater = 0;
  int day = 0;
  for (int k = 0; realHours < 50 * 24; k++)
  {
    if (nextWater < 3 && realHours >= waterDays[nextWater] * 24.0)
    {
      w = 1.0; // a full watering
      nextWater++;
    }
    step(false);
    const SlopeSlot* sl = slot();
    if (sl && sl->hasAnswer)
    {
      if (sl->answer.ready && sl->verdict == msv4_soil::WATER_NOW) sawWaterNow = true;
      const bool overdue = sl->answer.ready && sl->verdict == msv4_soil::OVERDUE;
      if (sawOverdue && !overdue) notOverdueAfter++;
      if (overdue) sawOverdue = true;
    }
    if ((int)(realHours / 24) != day)
    {
      day = (int)(realHours / 24);
      if (!Serial.quiet)
        printf("day %2d: %-22s hours %3u truncated %d cdAir %.3f stored %.3f\n", day, verdictName(),
               sl ? sl->count : 0, sl ? sl->truncated : 0, sl ? sl->cdAirUsed : NAN, sl ? sl->storedCdAir : NAN);
    }
  }
  const SlopeSlot* sl = slot();
  CHECK(sl != nullptr, "the probe has a slot");
  CHECK(sl->truncated, "50 days rolled the record past its 30-day window");
  CHECK(sawWaterNow, "WATER NOW after the waterings stopped");
  CHECK(sawOverdue, "OVERDUE 48 h later");
  CHECK(notOverdueAfter == 0, "OVERDUE throughout once reached (%d ten-minute answers were not; the last "
        "watering's lead-in hours leave the record on day 47)", notOverdueAfter);
  CHECK(sl->answer.ready && sl->verdict == msv4_soil::OVERDUE, "still OVERDUE on day 50 (last watering day 17 left the record on day 47), not %s", verdictName());
  CHECK(std::fabs(sl->cdAirUsed - 13.50) < 0.01, "air Cd is the probe's 13.50 pF, not %.3f", sl->cdAirUsed);
  CHECK(std::fabs(sl->storedCdAir - 13.50) < 0.01 && sl->cdAirLearned, "the learned air Cd is kept (%.3f)", sl->storedCdAir);

  // Receiver off for 2 h, then on: same record, same air reference, time off measured by the probe.
  const uint16_t countBefore = sl->count;
  const int32_t lastHourBefore = sl->firstHour + sl->count - 1;
  restart(2.0);
  sl = slot();
  CHECK(sl != nullptr && sl->count == countBefore, "the record came back from LittleFS");
  CHECK(sl != nullptr && std::fabs(sl->storedCdAir - 13.50) < 0.01 && sl->cdAirLearned, "the learned air Cd came back from LittleFS");
  CHECK(!slopeClockResolved, "the clock waits for a probe after a restart");
  for (int k = 0; k < 18; k++) step(false); // 3 h more
  sl = slot();
  if (!Serial.quiet) printf("time off measured: %lld min\n", (long long)(slopeClockOutageMs / 60000));
  CHECK(slopeClockResolved && slopeClockFrom == SlopeClockFrom::Probe, "a probe packet measured the time off");
  CHECK(std::llabs(slopeClockOutageMs - 2LL * 3600000LL) < 15LL * 60000LL,
        "time off measured as %lld min, not ~120", (long long)(slopeClockOutageMs / 60000));
  CHECK(sl->firstHour + sl->count - 1 >= lastHourBefore + 3, "hours continue after the time off");
  CHECK(sl->answer.ready && sl->verdict == msv4_soil::OVERDUE, "OVERDUE again after the restart, not %s", verdictName());

  // Watering after the restart starts a new cycle (100 %, not an alert).
  w = 1.0;
  for (int k = 0; k < 6 * 30; k++) step(false);
  sl = slot();
  CHECK(sl->answer.ready && sl->verdict == msv4_soil::OK, "a watering after the restart reads OK, not %s", verdictName());

  // A value from the cloud replaces the learned one, and is kept as the cloud's: first the same number
  // (the cloud's auto value usually is), then a different one.
  slopeLocalSetStoredCdAir(SENSOR, slot()->storedCdAir);
  CHECK(!slot()->cdAirLearned, "the cloud sending the learned value makes it the cloud's");
  slopeLocalSetStoredCdAir(SENSOR, 13.70f);
  for (int k = 0; k < 6; k++) step(false);
  sl = slot();
  CHECK(std::fabs(sl->storedCdAir - 13.70) < 1e-4 && !sl->cdAirLearned && std::fabs(sl->cdAirUsed - 13.70) < 1e-4,
        "the cloud's air Cd replaces the learned one");
  restart(0.5);
  sl = slot();
  CHECK(std::fabs(sl->storedCdAir - 13.70) < 1e-4 && !sl->cdAirLearned, "and is kept as the cloud's across a restart");

}

// Each scenario starts from fresh(), so they do not depend on each other: verify_slope_local.mjs asks for the list and
// runs one process per scenario, side by side. With no name, all of them in turn.
struct Scenario { const char* name; void (*run)(); };
static const Scenario SCENARIOS[] = {
  {"water-left", scenarioWaterLeft},
  {"first-day", scenarioFirstDay},
  {"dry-soil", scenarioDrySoil},
  {"pot-swap", scenarioPotSwap},
  {"fifty-days", scenarioFiftyDays},
  {"silence", scenarioSilence},
  {"air-median", scenarioAirMedian},
  {"power-cut-save", [] { scenarioInterruptedSave(true); }},
  {"failed-rename-save", [] { scenarioInterruptedSave(false); }},
  {"clock-without-probe", scenarioClockWithoutProbe},
  {"default-air", scenarioDefaultAir},
  {"kept-time", scenarioKeptTime},
  {"water-timer", scenarioWaterTimer},
  {"long-timer", scenarioLongTimer},
  {"timer-weather", scenarioTimerWeather},
  {"long-rain", scenarioLongRain},
  {"timer-late-soil", scenarioTimerLateSoil},
  {"bounds", scenarioBounds},
  {"wet-pot", scenarioWetPot},
  {"alert-outlives-record", scenarioAlertOutlivesRecord},
  {"restart-after-watering", scenarioRestartAfterWatering},
  {"watering-shows-at-once", scenarioWateringShowsAtOnce},
  {"watering-ends-alert", scenarioWateringEndsAlert},
  {"first-reading", scenarioFirstReading},
  {"clock-after-outage", scenarioClockAfterOutage},
  {"late-reset", scenarioLateReset},
  {"settings-at-once", scenarioSettingsAtOnce},
  {"repeats-only", scenarioRepeatsOnly},
  {"every-probe", scenarioEveryProbe},
};

int main(int argc, char** argv)
{
  const char* only = nullptr;
  Serial.quiet = true;
  for (int k = 1; k < argc; k++)
  {
    if (strcmp(argv[k], "--list") == 0)
    {
      for (const Scenario& s : SCENARIOS) printf("%s\n", s.name);
      return 0;
    }
    if (strcmp(argv[k], "-v") == 0) Serial.quiet = false;
    else only = argv[k];
  }
  int ran = 0;
  for (const Scenario& s : SCENARIOS)
    if (!only || strcmp(only, s.name) == 0) { s.run(); ran++; }
  CHECK(ran > 0, "no scenario called %s", only ? only : "");
  printf("%s: %s (%d failed)\n", only ? only : "all scenarios", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}

// 6 h in air, then soil watered on days 3, 10 and 17, until `days`. Called again with a later `days`,
// it carries on from where it stopped (insertion only the first time).
static int plantNextWater = -1;
static void plantAndRun(double days)
{
  if (realHours == 0) plantNextWater = -1;
  if (plantNextWater < 0)
  {
    for (int k = 0; k < 36; k++) step(true);
    w = 0.95;
    plantNextWater = 0;
  }
  const int waterDays[] = {3, 10, 17};
  while (realHours < days * 24)
  {
    if (plantNextWater < 3 && realHours >= waterDays[plantNextWater] * 24.0) { w = 1.0; plantNextWater++; }
    step(false);
  }
}

// Review 2026-12-08: 35 days, the probe silent 100 h (receiver on), then 12 h back. It may be another pot: the receiver
// says nothing until the next watering, and used to say OVERDUE from the watering before the silence.
static void scenarioSilence()
{
  fresh();
  plantAndRun(35);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OVERDUE, "silence: OVERDUE on day 35 before it, not %s", verdictName());
  for (int k = 0; k < 600; k++) step(false, true, false); // 100 h unheard
  for (int k = 0; k < 72; k++) step(false);               // 12 h heard again
  const SlopeSlot* sl = slot();
  CHECK(!(sl->answer.ready && sl->verdict == msv4_soil::OVERDUE),
        "silence: no OVERDUE from a watering before a 100 h silence (got %s)", verdictName());
  CHECK(!sl->answer.ready && sl->reason == msv4_soil::REASON_LEARNING, "silence: waits for a watering, not %s", verdictName());
  const int32_t back = slot()->timerHour;
  CHECK(back >= (35 * 24 + 99) && back <= (35 * 24 + 101), "silence: the timer counts from the return, not hour %d", (int)back);
  // From here to two weeks on, watered every 4 days: silent until the first, then never an alert.
  int early = 0, late = 0;
  for (int k = 0; k < 6 * 24 * 14; k++)
  {
    if (k % (6 * 24 * 4) == 6 * 24) w = 1.0;
    step(false);
    if (k < 6 * 24) early += slot()->answer.ready;
    else if (k >= 6 * 24 + 12) late += !(slot()->answer.ready && slot()->verdict == msv4_soil::OK);
  }
  CHECK(early == 0, "silence: no advice before the next watering (%d answers)", early);
  CHECK(late == 0, "silence: OK from that watering on (%d answers were not)", late);
}

// 2026-12-23 (maintainer): a slow pot that still holds water is never told to water, not at 14 days and not once
// its watering has left the 30-day record (the receiver used to call any such pot OVERDUE).
static void scenarioWetPot()
{
  fresh();
  for (int k = 0; k < 36; k++) step(true);
  w = 0.8;
  tauH = 100 * 24.0;
  int alerts = 0;
  while (realHours < 48 * 24)
  {
    if (std::fabs(realHours - 3 * 24.0) < 0.05) w = 1.0;
    step(false);
    if (slot()->answer.ready && slot()->verdict != msv4_soil::OK) alerts++;
  }
  CHECK(slot()->truncated, "wet pot: the watering has left the record");
  CHECK(alerts == 0, "wet pot: never WATER NOW or OVERDUE in 48 days (%d answers were)", alerts);
}

// 2026-12-23: an alert with no watering ever seen (the Hoya, watered as its probe went in) stands past day 30, over a
// restart, with the hour it started unchanged, until a watering ends it.
static void scenarioAlertOutlivesRecord()
{
  fresh();
  for (int k = 0; k < 36; k++) step(true);
  w = 1.0;
  while (realHours < 25 * 24) step(false);
  CHECK(slot()->verdict == msv4_soil::OVERDUE && slot()->water.wet < 0, "alert kept: OVERDUE on day 25 with no watering seen, not %s", verdictName());
  const int32_t started = slot()->water.alert;
  CHECK(started > 0, "alert kept: its first hour is known");
  int lost = 0;
  for (int k = 0; k < 6 * 24 * 20; k++)
  {
    step(false);
    if (!(slot()->answer.ready && slot()->verdict == msv4_soil::OVERDUE)) lost++;
    if (k == 6 * 24 * 14) { restart(1.0); for (int j = 0; j < 12; j++) step(false); }
  }
  CHECK(slot()->truncated && lost == 0, "alert kept: OVERDUE to day 45 (%d answers were not)", lost);
  CHECK(slot()->water.alert == started, "alert kept: from hour %d, now %d", (int)started, (int)slot()->water.alert);
  w = 1.0;
  for (int k = 0; k < 6 * 30; k++) step(false);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK && slot()->water.alert < 0, "alert kept: a watering ends it (%s)", verdictName());
}

// 2026-12-23: the main receiver was flashed 2 h after the Hoya was watered, which lost the hour after the watering
// (the running hour is only in RAM), and its own rule then missed the watering. A restart 10 min to 3 h after it.
static void scenarioRestartAfterWatering()
{
  for (int minutes = 10; minutes <= 180; minutes += 10)
  {
    fresh();
    for (int k = 0; k < 36; k++) step(true);
    w = 1.0;
    // At the 10% default the simulated pot still reads OK on day 12.
    while (realHours < 14 * 24) step(false);
    CHECK(slot()->answer.ready && slot()->verdict != msv4_soil::OK, "restart after watering: dry on day 14, not %s", verdictName());
    w = 1.0;
    for (int k = 0; k < minutes / 10; k++) step(false);
    restart(0.05);
    for (int k = 0; k < 6 * 12; k++) step(false);
    CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK, "restart %d min after the watering: OK 12 h later, not %s",
          minutes, verdictName());
  }
}

// 2026-12-24 (maintainer: "i watered and it went up to yellow and then back down to red instead of up to 100%"): a
// watering of an OVERDUE pot reads OK within the hour. If those readings do not make up most of the hour (a glitch), the
// alert comes back with the hour it started and the last watering untouched: only finished hours are stored.
// 2026-12-28 (maintainer): a watering ends every alert as fast as possible. The reading that shows it does, whatever the
// minute of the clock hour, for both reminders, and the alert stays away. A false one hides it only until the next reading.
static bool asksForWater()
{
  return slot()->answer.ready && slot()->verdict != msv4_soil::OK;
}
static void scenarioWateringEndsAlert()
{
  slopeTaskHandle = xTaskGetCurrentTaskHandle();
  for (const int days : {0, 5}) for (const bool light : {false, true}) for (int minute = 1; minute <= 6; minute++)
  {
    if (light && !days) continue;                 // the soil rule does not count a watering this small
    fresh();
    cardWaterDays[SENSOR] = days;
    for (int k = 0; k < 36; k++) step(true);
    w = 1.0;
    while (realHours < (days ? 9 : 25) * 24) step(false);
    CHECK(slot()->verdict == msv4_soil::OVERDUE, "ends alert: OVERDUE first, not %s", verdictName());
    while (slot()->sampleCount != minute) step(false);
    const auto stored = slot()->water;
    const int32_t origin = slot()->timerHour;
    const float since = slot()->answer.daysSinceLastWatering;
    const double dry = w;

    // One false wet reading. Read in the middle of an hour, so that nothing else is written meanwhile.
    if (minute == 2)
    {
      w = 1.0;
      step(false);
      CHECK(!asksForWater(), "ends alert: judged on one reading (%d days)", days);
      CHECK(slot()->water.alert == stored.alert && slot()->water.wet == stored.wet && slot()->timerHour == origin, "ends alert: and nothing of it is stored");
      w = dry;
      step(false);
      CHECK(slot()->verdict == msv4_soil::OVERDUE && slot()->answer.daysSinceLastWatering == since,
            "ends alert: back at the next dry reading, with the same days (%s, %.2f, not %.2f)", verdictName(), slot()->answer.daysSinceLastWatering, since);
      for (int k = 0; k < 6; k++) step(false);
      CHECK(slot()->verdict == msv4_soil::OVERDUE && slot()->timerHour == origin, "ends alert: also once its hour is finished, not %s", verdictName());
      while (slot()->sampleCount != minute) step(false);
    }

    // The packet itself: the slope task is woken, and the LED's answer waits until it is done.
    w = light ? w + 0.14 : 1.0;
    realHours += 1.0 / 6.0;
    wake++;
    fakeUptimeUs += WAKE_US;
    const int wakes = hostTaskWakes;
    CHECK(!slopeLocalJudging(), "ends alert: nothing to wait for before the reading");
    slopeLocalIngest(SENSOR, reading(false));
    CHECK(slopeLocalJudging() && hostTaskWakes == wakes + 1, "ends alert: the reading wakes the task and holds the LED's answer");
    slopeLastRunMs = millis();                    // not the 10-minute run: the reading alone does it
    slopeLocalTick();
    CHECK(!slopeLocalJudging(), "ends alert: the answer is there");
    if (light) step(false);                       // two of the last three
    CHECK(!asksForWater(), "ends alert: %s watering, %d days, %d readings into the hour: %s", light ? "light" : "full", days, minute, verdictName());
    int back = 0;
    for (int k = 0; k < 6 * 30; k++) { step(false); if (asksForWater()) back++; }
    CHECK(back == 0, "ends alert: and it stays away (%s, %d days, %d readings into the hour: back %d times)", light ? "light" : "full", days, minute, back);
    CHECK(slot()->timerHour > origin && (light || slot()->water.wet > stored.wet), "ends alert: and the finished hours have it");
    slopeLocalIngest(SENSOR, reading(false));
    CHECK(!slopeLocalJudging(), "ends alert: a plant that needs nothing is not waited for");
  }
}
// 2026-12-28: a card said UNCERTAIN or LEARNING until the next 10-minute run although the receiver knew the answer, or had what it
// needs for one. Now the first reading after a restart, or in a new pot, gives it.
static void scenarioFirstReading()
{
  // Only the reading: never the 10-minute run, which is put off here.
  auto hear = [](bool inAir) {
    realHours += 1.0 / 6.0; wake++; fakeUptimeUs += WAKE_US;
    slopeLocalIngest(SENSOR, reading(inAir));
    slopeLastRunMs = millis();
    sensorDataDirty = false;
    slopeLocalTick();
    checkAnswer();
  };
  auto told = [] { hostLiveClockOffsetMs = trueUtcMs() - fakeUptimeUs / 1000; };
  auto daysLeft = [] { return slot()->answer.ready && slot()->verdict == msv4_soil::OK ? cardWaterDays[SENSOR] - slot()->answer.daysSinceLastWatering : NAN; };

  // A restart, with the time known before the first reading: the hours are run once without one, then at the reading.
  for (const int days : {0, 10}) for (const bool wifi : {true, false})
  {
    fresh();
    wifiLocalOnly = !wifi;
    cardWaterDays[SENSOR] = (uint8_t)days;
    told();
    for (int k = 0; k < 36; k++) step(true);
    w = 1.0;
    for (int k = 0; k < 6 * 40; k++) step(false);
    const auto before = slot()->answer;
    CHECK(before.ready && before.verdict == WaterVerdict::Ok, "first reading: a number before the restart, not %s", verdictName());
    restart(1.0);
    if (wifi)
    {
      told();
      slopeLocalTick();
      CHECK(slopeClockResolved && !slot()->answer.ready, "first reading: no number before a reading");
    }
    hear(false);
    CHECK(slopeClockResolved, "first reading: %s", wifi ? "the time is known" : "without WiFi the probe's count is taken at once");
    CHECK(slot()->answer.ready && !slot()->answer.uncertain && sensorDataDirty, "first reading: the number at once (%d days, WiFi %d), not %s, uncertain %d",
          days, wifi, verdictName(), slot()->answer.uncertain);
    CHECK(std::abs(slot()->answer.waterLeft - before.waterLeft) <= 3 && std::fabs(slot()->answer.daysSinceLastWatering - before.daysSinceLastWatering) < 0.15,
          "first reading: the same one (%d and %.2f days, not %d and %.2f)", slot()->answer.waterLeft, slot()->answer.daysSinceLastWatering,
          before.waterLeft, before.daysSinceLastWatering);
    CHECK(!slopeLocalJudging(), "first reading: the LED's answer is there");
  }

  // With WiFi and no time yet, the clock still waits for it, and so does the number.
  fresh();
  told();
  wifiLocalOnly = false;
  for (int k = 0; k < 60; k++) step(false);
  restart(1.0);
  fakeUptimeUs += 60 * 1000000LL - WAKE_US;
  hear(false);
  CHECK(!slopeClockResolved, "first reading: with WiFi the clock waits for the time");

  // Into a new pot, at every point of the hour, after a short or a long time in air, with and without a pot before it.
  for (const bool potBefore : {false, true}) for (const int inAir : {1, 3, 20}) for (int minute = 1; minute <= 6; minute++)
  {
    fresh();
    cardWaterDays[SENSOR] = 10;
    if (potBefore)
    {
      w = 0.9;
      for (int k = 0; k < 6 * 24 * 12; k++) step(false);
      CHECK(slot()->verdict == msv4_soil::OVERDUE, "first reading: the old pot is overdue, not %s", verdictName());
      restart(80);
      wifiLocalOnly = true;
    }
    int tries = 0;
    do hear(true); while (tries++ < 12 && slot()->sampleCount != minute);
    for (int k = 1; k < inAir; k++) hear(true);
    CHECK(slot()->answer.outOfSoil, "first reading: NOT IN SOIL in air, not %s", verdictName());
    const int32_t origin = slot()->timerHour, finished = slot()->water.hour;
    w = 0.6;
    hear(false);
    CHECK(daysLeft() > 9.95 && sensorDataDirty, "first reading: 10 days left at the first soil reading (%d in air, %d into the hour, pot before %d), not %.2f, %s",
          inAir, minute, potBefore, daysLeft(), verdictName());
    CHECK(slot()->timerHour == origin || slot()->water.hour > finished, "first reading: nothing is stored before the hour ends");
    int off = 0;
    for (int k = 0; k < 6 * 12; k++) { hear(false); if (!(daysLeft() > 9.4)) off++; }
    CHECK(off == 0, "first reading: and it stays (%d in air, %d into the hour, pot before %d: %d answers were not)", inAir, minute, potBefore, off);
    CHECK(slot()->timerHour >= 0, "first reading: and the finished hours have it");

    // One reading that looks like soil while the probe is held: only until the next.
    for (int k = 0; k < 18; k++) hear(true);
    CHECK(slot()->answer.outOfSoil && slot()->timerHour < 0, "first reading: out again, not %s", verdictName());
    hear(false);
    hear(true);
    CHECK(slot()->answer.outOfSoil && slot()->timerHour < 0, "first reading: a false one is gone at the next, not %s", verdictName());
  }

  // On the soil reminder a new pot has no number yet: LEARNING at once.
  fresh();
  cardWaterDays[SENSOR] = 0;
  for (int k = 0; k < 20; k++) hear(true);
  hear(false);
  CHECK(!slot()->answer.ready && !slot()->answer.outOfSoil && !slot()->answer.uncertain, "first reading: LEARNING in a new pot, not %s", verdictName());
}

static void scenarioWateringShowsAtOnce()
{
  fresh();
  for (int k = 0; k < 36; k++) step(true);
  w = 1.0;
  while (realHours < 25 * 24) step(false);
  const int32_t started = slot()->water.alert;
  const int32_t watered = slot()->timerHour;
  CHECK(slot()->verdict == msv4_soil::OVERDUE && started > 0, "shows at once: OVERDUE first, not %s", verdictName());
  auto toHourStart = [] { do step(false); while (slot()->sampleCount != 1); };

  toHourStart();
  const double dry = w;
  w = 1.0;
  bool shown = false;
  for (int k = 0; k < 2; k++) { step(false); if (slot()->answer.ready && slot()->verdict == msv4_soil::OK) shown = true; }
  CHECK(shown, "shows at once: wet readings read OK within 20 min, not %s", verdictName());
  CHECK(slot()->water.alert == started && slot()->timerHour == watered, "shows at once: nothing stored before the hour ends");
  w = dry;
  for (int k = 0; k < 18; k++) step(false);
  CHECK(slot()->verdict == msv4_soil::OVERDUE && slot()->water.alert == started && slot()->timerHour == watered,
        "shows at once: a glitch leaves the alert as it was (%s, from hour %d not %d)", verdictName(), (int)slot()->water.alert, (int)started);

  for (int k = 0; k < 6 * 12; k++) step(false);
  toHourStart();
  w = 1.0;
  int until = 0;
  while (until < 12 && !(slot()->answer.ready && slot()->verdict == msv4_soil::OK)) { step(false); until++; }
  CHECK(until <= 4, "shows at once: OK %d min after the watering", until * 10);
  int lost = 0;
  for (int k = 0; k < 6 * 30; k++) { step(false); if (!(slot()->answer.ready && slot()->verdict == msv4_soil::OK)) lost++; }
  CHECK(lost == 0 && slot()->water.alert < 0 && slot()->timerHour > watered, "shows at once: and it stays (%d answers were not OK)", lost);
}

// Review 2026-12-08: 3 air hours at 13 pF then 7 at 15 pF. The rule's air reference is the median of
// all of them (15 pF); the receiver used to keep the first value it could form (13 pF) for good.
static void scenarioAirMedian()
{
  fresh();
  airCdCenti = 1300;
  for (int k = 0; k < 18; k++) step(true);
  airCdCenti = 1500;
  for (int k = 0; k < 42; k++) step(true);
  CHECK(!(slot()->storedCdAir > 0), "air median: nothing kept while the probe is still in air (%.3f)", slot()->storedCdAir);
  w = 0.95;
  for (int k = 0; k < 6 * 24; k++) step(false);
  const SlopeSlot* sl = slot();
  CHECK(std::fabs(sl->storedCdAir - 15.00) < 0.01 && sl->cdAirLearned, "air median: kept 15.00 pF at insertion, not %.3f", sl->storedCdAir);
  CHECK(std::fabs(sl->cdAirUsed - 15.00) < 0.01, "air median: the rule uses 15.00 pF, not %.3f", sl->cdAirUsed);
}

// Review 2026-12-08: the old save removed the good file before renaming the new one into place, and
// deleted the new one too if the rename failed. Either way a restart found no record.
static void scenarioInterruptedSave(bool powerCut)
{
  const char* what = powerCut ? "power cut at the rename" : "failed rename";
  fresh();
  plantAndRun(5);
  const uint16_t before = slot()->count;
  hostFaultTarget = "/slope-12.bin"; // the sensor's record, not the clock file
  const int renames = hostRenames;
  if (powerCut) hostPowerCutAtRename = true; else hostRenameFails = true;
  for (int k = 0; k < 12 && (powerCut ? !hostPoweredOff : hostRenames == renames); k++) step(false);
  CHECK(powerCut ? hostPoweredOff : hostRenames > renames, "%s: a save was attempted", what);
  restart(0.5);
  const SlopeSlot* sl = slot();
  CHECK(sl != nullptr && sl->count + 2 >= before, "%s: the record survives (%u hours, %u before)", what,
        sl ? (unsigned)sl->count : 0u, (unsigned)before);
  CHECK(sl != nullptr && std::fabs(sl->storedCdAir - 13.50) < 0.01, "%s: so does the air reference", what);
  // and the next saves put things right
  for (int k = 0; k < 12; k++) step(false);
  restart(0.2);
  CHECK(slot() != nullptr && slot()->count + 2 >= before, "%s: and a later save and restart keep it", what);
}

// Hardware 2026-12-08 (build two): set up, restarted before it had stored any probe. Its saved clock
// file made it wait the full 30 minutes for a probe to measure the time off, but only a STORED probe
// can do that, so every reading waited for nothing. With no stored probe the clock starts at once.
static void scenarioClockWithoutProbe()
{
  fresh();
  step(true, true, false); // on, nothing heard: the clock file is written, no probe slot
  CHECK(slot() == nullptr, "clock only: no probe stored before the restart");
  restart(0.2);
  CHECK(slopeClockResolved, "clock only: a saved clock with no stored probe starts at once");
  for (int k = 0; k < 3; k++) step(true);
  CHECK(slot() != nullptr && slot()->hasAnswer, "clock only: the rule answers within the first readings, not after 30 min");
}

// 2026-12-09 (maintainer): a probe that went into soil before this receiver saw it in air has no air
// reference of its own. It uses the global default instead of "no air reference", never keeps the
// default as its own, and takes the cloud's value when one arrives.
static void scenarioDefaultAir()
{
  fresh();
  w = 0.95;
  for (int k = 0; k < 6 * 6; k++) step(false); // 6 h, in soil from the first reading
  const SlopeSlot* sl = slot();
  CHECK(sl != nullptr && sl->hasAnswer, "default air: an answer without one of its own (%s)", verdictName());
  CHECK(sl != nullptr && sl->cdAirDefault && std::fabs(sl->cdAirUsed - msv4_soil::DEFAULT_AIR_CD_PF) < 1e-4,
        "default air: uses the global %.4f pF (used %.4f)", msv4_soil::DEFAULT_AIR_CD_PF, sl ? sl->cdAirUsed : NAN);
  CHECK(sl != nullptr && !(sl->storedCdAir > 0) && !sl->cdAirLearned, "default air: never kept as the probe's own");
  restart(0.2);
  for (int k = 0; k < 6; k++) step(false);
  sl = slot();
  CHECK(sl != nullptr && !(sl->storedCdAir > 0) && sl->cdAirDefault, "default air: still the default after a restart");
  slopeLocalSetStoredCdAir(SENSOR, 13.50f);
  for (int k = 0; k < 6; k++) step(false);
  sl = slot();
  CHECK(sl != nullptr && !sl->cdAirDefault && std::fabs(sl->cdAirUsed - 13.50) < 1e-4, "default air: the cloud's value replaces it");
}

// 2026-12-13 (maintainer: the quiet hours must work with the cloud and without it). A phone or the
// cloud tells the time once; every restart after that gets it back from a probe alone.
static const int64_t EPOCH_MS = 1797000000000LL; // true UTC at realHours = 0
static int64_t trueUtcMs() { return EPOCH_MS + (int64_t)std::llround(realHours * 3600000.0); }
static void tellTime(int64_t errorMs = 0)
{
  hostLiveClockOffsetMs = trueUtcMs() + errorMs - fakeUptimeUs / 1000;
  slopeLocalTick();
}
static bool keptTime(int64_t& errorMs)
{
  uint64_t utc = 0;
  bool pending = false;
  const bool known = slopeRestoredUtcMs(utc, pending);
  errorMs = known ? (int64_t)utc - trueUtcMs() : 0;
  return known;
}
static bool keptPending()
{
  uint64_t utc = 0;
  bool pending = false;
  return !slopeRestoredUtcMs(utc, pending) && pending;
}

static void scenarioKeptTime()
{
  int64_t err = 0;
  fresh();
  w = 0.95;
  for (int k = 0; k < 18; k++) step(false);
  CHECK(!keptTime(err) && !keptPending(), "kept time: unknown, and nothing pending, until someone tells it");
  tellTime();
  CHECK(keptTime(err) && std::llabs(err) < 1000, "kept time: right once told (%lld ms)", (long long)err);

  // Many restarts and nobody tells it again: 2 min to 3 days off, a day on in between.
  const double off[] = {1.0 / 6.0, 2.0, 9.0, 72.0, 0.5, 14.0};
  for (double hours : off)
  {
    for (int k = 0; k < 6 * 24; k++) step(false);
    restart(hours);
    CHECK(!keptTime(err) && keptPending(), "kept time: %.1f h off: waits for a probe first", hours);
    step(false);
    const bool known = keptTime(err);
    // step() counts the probe's whole wake after the boot's first 2 s, so a minute is the test's own error
    CHECK(known && std::llabs(err) < 60000, "kept time: %.1f h off: back from the first packet (known %d, %lld s out)",
          hours, known, (long long)(err / 1000));
  }
  // It runs true for a month without a restart.
  for (int k = 0; k < 6 * 24 * 60; k++) step(false);
  CHECK(keptTime(err) && std::llabs(err) < 60000, "kept time: right after 60 days (%lld s)", (long long)(err / 1000));

  // The flash is written when the time changes, not every time it is told.
  tellTime();
  const int renames = hostRenames;
  for (int k = 0; k < 5; k++) tellTime(20000);
  CHECK(hostRenames == renames, "kept time: 20 s of disagreement is not written (%d writes)", hostRenames - renames);
  tellTime(-3600000);
  CHECK(keptTime(err) && std::llabs(err + 3600000) < 1000, "kept time: an hour's correction is taken");
  tellTime();

  // No probe within 65 minutes: the time off is unknown, so the time is too, for good.
  restart(5.0);
  for (int k = 0; k < 6; k++) step(false, true, false);
  CHECK(!slopeClockResolved, "kept time: an hour without a probe is not given up yet");
  step(false, true, false);
  CHECK(slopeClockResolved && slopeClockFrom == SlopeClockFrom::Zero, "kept time: no probe heard, the time off counted as zero");
  CHECK(!keptTime(err) && !keptPending(), "kept time: then the time is unknown, not 5 h slow");
  for (int k = 0; k < 18; k++) step(false);
  restart(1.0);
  for (int k = 0; k < 3; k++) step(false);
  CHECK(slopeClockFrom == SlopeClockFrom::Probe && !keptTime(err), "kept time: and stays unknown after the next restart");
  tellTime();
  for (int k = 0; k < 18; k++) step(false);
  restart(1.0);
  step(false);
  CHECK(keptTime(err) && std::llabs(err) < 60000, "kept time: told again, it is kept again");

  // A phone's time arriving before the first probe says by itself how long the receiver was off.
  restart(3.0);
  tellTime();
  CHECK(slopeClockFrom == SlopeClockFrom::Time && keptTime(err) && std::llabs(err) < 1000 &&
        std::llabs(slopeClockOutageMs - 3 * 3600000LL) < 10 * 60000LL, "kept time: no probe needed once told");
  // Without a kept difference it cannot, and must not be combined with a clock that still misses the time off.
  hostFiles.erase("/utc-clock.bin");
  restart(3.0);
  tellTime();
  CHECK(!slopeClockResolved && !keptTime(err), "kept time: no kept difference, so it waits for a probe");
  step(false);
  CHECK(slopeClockFrom == SlopeClockFrom::Probe && keptTime(err) && std::llabs(err) < 60000, "kept time: taken after the first packet");

  // A power cut during the save keeps the old time or the new one, whole.
  hostFaultTarget = "/utc-clock.bin";
  hostPowerCutAtRename = true;
  tellTime(120000);
  CHECK(hostPoweredOff, "kept time: the cut hit the save");
  restart(1.0);
  step(false);
  CHECK(keptTime(err) && std::llabs(err) < 180000, "kept time: survives a power cut during the save (%lld s)", (long long)(err / 1000));
}

// 2026-12-17 (maintainer): the watering timer. A 5-day timer on the same simulated pot (waterings on
// days 3, 10 and 17): counts from the insertion (2026-12-23), then WATER NOW 5 days after each
// watering whatever the drying rate says, OVERDUE 48 h after that, and still OVERDUE on day 50, after
// the day-17 watering has left the 30-day record.
static void scenarioWaterTimer()
{
  fresh();
  cardWaterDays[SENSOR] = 5;
  plantAndRun(2.5);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK && slot()->answer.daysSinceLastWatering > 2.0f,
        "timer: counts from the insertion before the first watering, not %s (%.2f d)", verdictName(),
        slot()->answer.daysSinceLastWatering);
  plantAndRun(4);
  const SlopeSlot* sl = slot();
  CHECK(sl->answer.ready && sl->verdict == msv4_soil::OK, "timer: OK the day after the watering, not %s", verdictName());
  CHECK(std::fabs(sl->answer.daysSinceLastWatering - 1.0f) < 0.1f, "timer: watered %.2f days ago, not ~1", sl->answer.daysSinceLastWatering);
  CHECK(std::fabs(sl->percent - 80.0f) < 2.5f, "timer: 4 of 5 days left reads ~80 %%, not %.1f", sl->percent);
  plantAndRun(7.9);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK, "timer: still OK at 4.9 days, not %s", verdictName());
  plantAndRun(8.1);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::WATER_NOW, "timer: WATER NOW at 5.1 days, not %s", verdictName());
  plantAndRun(11);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK, "timer: the day-10 watering restarts it, not %s", verdictName());
  plantAndRun(23.9);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::WATER_NOW, "timer: WATER NOW 6.9 days after day 17, not %s", verdictName());
  plantAndRun(24.1);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OVERDUE, "timer: OVERDUE 7.1 days after day 17, not %s", verdictName());
  int notOverdue = 0;
  int soilAlert = -1;
  while (realHours < 50 * 24)
  {
    step(false);
    if (soilAlert < 0) soilAlert = slot()->water.alert;
    if (!(slot()->answer.ready && slot()->verdict == msv4_soil::OVERDUE)) notOverdue++;
  }
  CHECK(slot()->truncated, "timer: the record rolled past 30 days");
  CHECK(notOverdue == 0, "timer: OVERDUE through day 50 (%d ten-minute answers were not)", notOverdue);
  CHECK(std::fabs(slot()->answer.daysSinceLastWatering - 33.0f) < 0.2f, "timer: watered %.2f days ago on day 50, not ~33",
        slot()->answer.daysSinceLastWatering);
  // Off again: the soil rule's own alert for the day-17 watering, which has left the record, is still standing.
  cardWaterDays[SENSOR] = 0;
  for (int k = 0; k < 12; k++) step(false);
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OVERDUE, "timer off: the rule's standing alert, not %s", verdictName());
  CHECK(soilAlert > 17 * 24 && slot()->water.alert == soilAlert, "timer off: original soil alert hour was preserved");
  // Two delayed resets both predate the first retained row. Only the
  // second postdates the watering on day 17.
  tellTime(0);
  const int32_t origin = slot()->timerHour;
  slopeRequestReset(SENSOR, (uint32_t)(EPOCH_MS / 1000 + 16 * 86400));
  slopeLocalTick();
  CHECK(origin >= 17 * 24 && slot()->timerHour == origin, "older reset keeps the day-17 timer");
  slopeRequestReset(SENSOR, (uint32_t)(EPOCH_MS / 1000 + 19 * 86400));
  slopeLocalTick();
  CHECK(slot()->timerHour == slot()->firstHour, "newer reset drops the day-17 watering, which left the record: hour %d", (int)slot()->timerHour);
}

// One wake every `minutes`, as a probe in or out of battery saver: its counter counts reports, not time.
static void wakes(int minutes, double hours, bool receiverOn, bool told = false)
{
  for (int k = 0; k < (int)std::lround(hours * 60 / minutes); k++)
  {
    realHours += minutes / 60.0;
    w *= std::exp(-(minutes / 60.0) / tauH);
    wake++;
    if (!receiverOn) continue;
    fakeUptimeUs += (int64_t)minutes * 60000000LL;
    if (told) tellTime(0);
    slopeLocalIngest(SENSOR, reading(false));
    slopeLocalTick();
    checkAnswer();
  }
}

// Review 2026-12-25: a probe went from 30-minute to 10-minute reports while the receiver was off for 6 h, and the wake count
// made that 18 h. The other way round it made 48 h into 16. With the real time known, it says how long the receiver was off.
static void scenarioClockAfterOutage()
{
  struct Case { int before, after; double off; };
  for (const Case c : {Case{10, 10, 48}, Case{30, 10, 6}, Case{10, 30, 48}, Case{30, 30, 6}})
    for (const double toldAfterMin : {0.5, 8.0, -1.0})   // the cloud at once, after a slow router, or never
    {
      fresh();
      cardWaterDays[SENSOR] = 4;
      tellTime(0);
      wakes(c.before, 60, true, true);
      w = 1.0;
      wakes(c.before, 30, true, true);
      const double watered = realHours - 30;
      restart(0);
      wakes(c.after, c.off, false);
      fakeUptimeUs = 2000000;
      // A packet a minute after start-up, then the time.
      realHours += 1.0 / 60;
      fakeUptimeUs += 60000000LL;
      wake++;
      if (toldAfterMin >= 0 && toldAfterMin < 1) tellTime(0);
      slopeLocalIngest(SENSOR, reading(false));
      slopeLocalTick();
      if (toldAfterMin > 1)
      {
        CHECK(!slopeClockResolved, "clock %d->%d min: waits for the real time before it counts wakes", c.before, c.after);
        realHours += (toldAfterMin - 1) / 60;
        fakeUptimeUs += (int64_t)((toldAfterMin - 1) * 60000000);
        tellTime(0);
      }
      wakes(c.after, 2, true, toldAfterMin >= 0);
      const double offH = slopeClockOutageMs / 3600000.0, since = realHours - watered;
      const double thinks = slot()->answer.daysSinceLastWatering * 24;
      if (toldAfterMin < 0)
      {
        CHECK(slopeClockFrom == SlopeClockFrom::Probe, "clock %d->%d min: never told, so the wakes are counted", c.before, c.after);
        if (c.before != c.after) continue;   // the count is all there is, and it is wrong
      }
      else CHECK(slopeClockFrom == SlopeClockFrom::Time, "clock %d->%d min: told after %.1f min", c.before, c.after, toldAfterMin);
      CHECK(std::fabs(offH - c.off) < 0.75, "clock %d->%d min, told after %.1f: %.1f h off, not %.1f", c.before, c.after, toldAfterMin, c.off, offH);
      CHECK(slot()->answer.ready && std::fabs(thinks - since) < 3, "clock %d->%d min, told after %.1f: watered %.1f h ago, not %.1f",
            c.before, c.after, toldAfterMin, since, thinks);
      // The next restart starts from a clock and a wake count that agree again.
      restart(0);
      wakes(c.after, 3, false);
      fakeUptimeUs = 2000000;
      wakes(c.after, 1, true);
      CHECK(slopeClockFrom == SlopeClockFrom::Probe && std::fabs(slopeClockOutageMs / 3600000.0 - 3) < 0.75,
            "clock %d->%d min: the restart after it reads %.1f h, not 3", c.before, c.after, slopeClockOutageMs / 3600000.0);
    }

  // One packet, then the time, then no other packet before the power goes again: the second count starts from that packet, not
  // from before the first outage, in which the probe reported every 30 minutes instead of every 10.
  fresh();
  tellTime(0);
  wakes(10, 60, true, true);
  restart(0);
  wakes(30, 48, false);
  wake++;
  realHours += 1.0 / 60;
  fakeUptimeUs = 62000000;
  slopeLocalIngest(SENSOR, reading(false));
  slopeLocalTick();
  tellTime(0);
  CHECK(slopeClockFrom == SlopeClockFrom::Time, "clock: the time came after the packet");
  for (int k = 0; k < 9; k++)
  {
    realHours += 1.0 / 6;
    fakeUptimeUs += 600000000LL;
    slopeLocalTick();
  }
  wake += 9;
  restart(0);
  wakes(10, 3, false);
  fakeUptimeUs = 2000000;
  wakes(10, 1, true);
  CHECK(slopeClockFrom == SlopeClockFrom::Probe && std::fabs(slopeClockOutageMs / 3600000.0 - 3) < 0.75,
        "clock: the second of two power cuts in a row reads %.1f h, not 3", slopeClockOutageMs / 3600000.0);

  // The packet of a probe in battery saver can come half an hour after start-up. That used to be too late: zero hours off.
  fresh();
  wakes(30, 60, true);
  restart(0);
  wakes(30, 6, false);
  fakeUptimeUs = 2000000;
  wakes(30, 1, true);
  CHECK(slopeClockFrom == SlopeClockFrom::Probe && std::fabs(slopeClockOutageMs / 3600000.0 - 6) < 0.75,
        "clock: a report every 30 minutes still measures the time off (%.1f h)", slopeClockOutageMs / 3600000.0);
}

// Review 2026-12-25: a receiver that was offline for three days heard of a reset and threw away the three days since, with
// the new pot's watering in them. It then took soil that had dried for four days as 100 %.
static void scenarioLateReset()
{
  using msv4_soil::has;
  double left[2];
  int hours[2];
  for (const int lateH : {0, 72})
  {
    fresh();
    cardWaterDays[SENSOR] = 0;
    for (int k = 0; k < 36; k++) step(true);
    for (int k = 0; k < 40 * 6 + 2; k++) step(false);
    tellTime(0);
    const auto at = (uint32_t)(trueUtcMs() / 1000);  // moved to a freshly watered pot, and reset, a third into an hour
    w = 1.0;
    if (lateH == 0) slopeRequestReset(SENSOR, at);
    for (int k = 0; k < 72 * 6; k++) step(false);
    const int before = slot()->count;
    if (lateH != 0)
    {
      CHECK(before > 110 && slot()->water.wet >= 0, "late reset: until then the new pot is a watering of the old one");
      slopeRequestReset(SENSOR, at);
      sensorDataDirty = false;
      slopeLocalTick();
      CHECK(sensorDataDirty && slot()->savedResetAt == at && has(slot()->water.floor) && slot()->answer.ready,
            "late reset: taken at once, and the new pot is known");
    }
    const int k = lateH != 0;
    hours[k] = slot()->count;
    left[k] = slot()->waterLeft;
    const double floor = slot()->water.floor;
    cardWaterDays[SENSOR] = 30;
    slopeLocalTick();
    const double days = slot()->answer.daysSinceLastWatering;
    CHECK(slot()->water.wet < 0 && !slot()->truncated, "late reset: the old pot's hours are gone");
    CHECK(std::fabs(days - 3) < 0.15, "late reset: the days count from the reset, %.2f, not 3", days);
    restart(0);
    CHECK(slot()->count == hours[k] && slot()->water.floor == floor, "late reset: and it is all on flash");
  }
  // Not to the digit: the hour of the reset holds readings of both pots, so the late one starts at the next.
  CHECK(hours[0] - hours[1] == 1 && std::fabs(left[1] - left[0]) < 3, "late reset: as one heard at once (%d and %d hours, %.1f and %.1f %% left)", hours[1], hours[0], left[1], left[0]);

  // Packets that wait for their hour to end are sorted the same way.
  fresh();
  for (int k = 0; k < 60 * 6 + 3; k++) step(false);
  tellTime(0);
  const auto at = (uint32_t)(trueUtcMs() / 1000) - 60;
  const int waiting = slot()->sampleCount;
  slopeRequestReset(SENSOR, at);
  slopeLocalTick();
  CHECK(waiting > 1 && slot()->sampleCount == 1 && slot()->count == 0, "late reset: only the packet after it is left (%d of %d)",
        slot()->sampleCount, waiting);
}

// Review 2026-12-25: a new reminder setting showed at the next 10-minute run, after the page had said the display was up to
// date. The settings arrive as cacheCardSettings() leaves them: nothing tells SlopeLocal.h.
static void scenarioSettingsAtOnce()
{
  fresh();
  cardWaterDays[SENSOR] = 1;
  for (int k = 0; k < 36; k++) step(true);
  for (int k = 0; k < 96 * 6; k++) step(false);
  auto tick = [] { fakeUptimeUs += 5000000; sensorDataDirty = false; slopeLocalTick(); };
  auto midRun = [&] { while (millis() - slopeLastRunMs > 60000) tick(); tick(); };   // the next one is 9 minutes away
  midRun();
  CHECK(slot()->verdict == msv4_soil::OVERDUE, "settings: overdue on a 1-day timer, not %s", verdictName());
  tick();
  CHECK(!sensorDataDirty, "settings: nothing to do while nothing changed");
  cardWaterDays[SENSOR] = 10;
  tick();
  CHECK(slot()->verdict == msv4_soil::OK && sensorDataDirty, "settings: OK at once on 10 days, not %s", verdictName());
  tick();
  CHECK(!sensorDataDirty, "settings: worked out once");
  midRun();
  cardWaterDays[SENSOR] = 0;
  tick();
  const int left = (int)slot()->waterLeft;
  CHECK(slot()->answer.ready && slot()->verdict == msv4_soil::OK && left > 10 && left < 58, "settings: soil rule at once (%s, %d %%)", verdictName(), left);
  midRun();
  cardWaterLinePercent[SENSOR] = (uint8_t)(left + 2);
  tick();
  CHECK(slot()->verdict == msv4_soil::WATER_NOW, "settings: a higher line at once, not %s", verdictName());
  cardWaterLinePercent[SENSOR] = 0;
  tick();
  CHECK(slot()->verdict == msv4_soil::OK, "settings: and a lower one, not %s", verdictName());
}

// Review 2026-12-25: a repeated packet has a moisture number and none of the values behind it. An hour of those alone read as
// a probe in air, which ended the pot.
static void scenarioRepeatsOnly()
{
  fresh();
  cardWaterDays[SENSOR] = 0;
  auto repeats = [](int count) {
    for (int k = 0; k < count; k++)
    {
      realHours += 1.0 / 6;
      wake++;
      fakeUptimeUs += WAKE_US;
      SensorReading r = reading(false);
      r.tankPhase = 0;
      slopeLocalIngest(SENSOR, r);
      slopeLocalTick();
    }
  };
  for (int k = 0; k < 36; k++) step(true);
  repeats(12);
  CHECK(slot()->answer.outOfSoil, "repeats: a probe in air stays in air");
  for (int k = 0; k < 40 * 6; k++) step(false);
  w = 1.0;
  for (int k = 0; k < 72 * 6; k++) step(false);
  const auto before = slot()->water;
  const int origin = slot()->timerHour;
  CHECK(before.wet >= 0 && msv4_soil::has(before.floor), "repeats: a known pot first");
  repeats(3 * 6);
  CHECK(slot()->answer.ready && !slot()->answer.outOfSoil && slot()->verdict == msv4_soil::OK, "repeats: still its last answer, not %s", verdictName());
  for (int k = 0; k < 12; k++) step(false);
  CHECK(slot()->water.wet == before.wet && slot()->water.floor == before.floor && slot()->water.start == before.start &&
        slot()->timerHour == origin, "repeats: the pot, its watering and the days are all kept");
  for (int k = 0; k < 12; k++) step(true);
  CHECK(slot()->answer.outOfSoil, "repeats: a real removal still ends it");
}

// Review 2026-12-25: there were 8 places, taken for good by the first 8 probes ever heard.
static void scenarioEveryProbe()
{
  fresh();
  auto heard = [] {
    int n = 0;
    for (int id = 1; id <= MAX_SENSOR_ID; id++)
    {
      const int s = slopeFindSlot((uint8_t)id);
      if (s >= 0 && slopeSlots[s].hasAnswer && slopeSlots[s].count > 0) n++;
    }
    return n;
  };
  auto hour = [] {
    for (int k = 0; k < 6; k++)
    {
      realHours += 1.0 / 6;
      wake++;
      fakeUptimeUs += WAKE_US;
      for (int id = 1; id <= MAX_SENSOR_ID; id++) slopeLocalIngest((uint8_t)id, reading(false));
      slopeLocalTick();
    }
  };
  for (int k = 0; k < 3; k++) hour();
  CHECK(heard() == MAX_SENSOR_ID, "every probe: %d of %d have an answer", heard(), MAX_SENSOR_ID);
  restart(1);
  hour();
  CHECK(heard() == MAX_SENSOR_ID, "every probe: %d of %d after a restart", heard(), MAX_SENSOR_ID);
}
