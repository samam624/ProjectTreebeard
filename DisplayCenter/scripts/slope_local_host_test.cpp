// SlopeLocal.h (the receiver's own MSV4 slope rule: hourly store, clock, persistence) run on the host
// against a simulated probe, with an in-memory LittleFS (slope_local_host_stubs.h). It checks what the
// parity test (verify_slope_rule_cpp.mjs) cannot: the receiver's own record over time.
//   - 6 h powered in air, then into soil; three weekly waterings, then none.
//   - The answer is never "no air reference", including after day 30, when the air hours the air
//     reference was learned from have rolled out of the 30-day window (found 2026-12-08).
//   - The pot goes WATER NOW then OVERDUE after the waterings stop, and stays OVERDUE past day 30.
//   - A restart (receiver off 2 h) keeps the record and the air reference, and the clock measures the
//     time off from the probe's wake counter.
// And three cases from a review the same day:
//   - the probe silent 100 h with the receiver on: the receiver says what the rule says (a long
//     absence starts a new period), not OVERDUE from a watering before the silence;
//   - the air reference is the median of ALL the air hours before insertion, not the first three;
//   - the real time, once told, comes back after a restart with no cloud and no phone (2026-12-13);
//   - a save cut short (power cut before the rename, or a failed rename) does not lose the record.
// Build and run: node DisplayCenter/scripts/verify_slope_local.mjs [-v]
#include "slope_local_host_stubs.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/SlopeLocal.h"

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
}

static const SlopeSlot* slot()
{
  const int s = slopeFindSlot(SENSOR);
  return s < 0 ? nullptr : &slopeSlots[s];
}

static const char* verdictName()
{
  const SlopeSlot* sl = slot();
  if (!sl || !sl->hasAnswer) return "none";
  if (sl->answer.ready) return slope_rule::stateText((slope_rule::State)sl->verdict);
  return slope_rule::reasonText((slope_rule::Reason)sl->reason);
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
  slopeClockFromProbe = false;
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
  using namespace slope_rule;
  const int defaultLine = water_left::threshold(0);
  CHECK(defaultLine == 10 && water_left::threshold(20) == 20 && water_left::threshold(2) == 5 &&
        water_left::threshold(70) == 60, "default and limits");
  water_left::Memory m;
  m.valid = true;
  m.hour = 12;
  m.floor = 1;
  m.left = 10.1;
  CHECK(water_left::status(m, 12, defaultLine).verdict == OK, "above the default threshold");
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
  CHECK(water_left::status(m, 79, 5).verdict == OK, "lowering the line clears a premature alert");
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
  using namespace slope_rule;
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
      CHECK(!s.water.outside && s.answer.ready && s.verdict == slope_rule::OVERDUE, "dry soil at %d keeps its alert", t);
    if (t == 125) {
      CHECK(slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s), "restart just before the six-hour boundary");
      s.latestDisplayValid = true;
    }
  }
  CHECK(s.answer.outOfSoil && !s.answer.ready && !slope_rule::has(s.water.floor), "real removal still clears the pot");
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
  CHECK(s.truncated && s.verdict == slope_rule::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "timer starts at insertion and outlives the hourly record");
  cardWaterDays[SENSOR] = 0;
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.water.wet < 0 && slopeSaveSlot(s) && slopeLoadSlot(SENSOR, s), "restart in soil mode before any watering");
  s.latestDisplayValid = true;
  s.latestDisplayMoisture = 20000;
  cardWaterDays[SENSOR] = 40;
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.verdict == slope_rule::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "switching back must keep 48 elapsed days, got %.2f", s.answer.daysSinceLastWatering);
  s.lastWateringHour = -1; // old file saved in soil mode without a timer origin
  slopeRunSlot(0, end, nullptr, 0);
  CHECK(s.verdict == slope_rule::OVERDUE && s.answer.daysSinceLastWatering == 48,
        "recover insertion from a soil checkpoint older than the record");
  cardWaterDays[SENSOR] = 0;
  p.rsoilDeci = SLOPE_LOCAL_RSOIL_OPEN_DECIOHM;
  p.cdCenti = 1500;
  p.cmDeci = 0;
  p.moisture = 0;
  slopeAppendHour(s, end, slopeAggregate(&p, 1));
  slopeRunSlot(0, end+1, nullptr, 0);
  CHECK(s.answer.outOfSoil && s.lastWateringHour < 0, "removal in soil mode clears the old timer");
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
  CHECK(slope_rule::has(before) && air > 0, "old pot learned");
  w = 1.0;
  step(false);  // moved with no reading in air
  CHECK(slot()->water.floor == before, "a move alone has no reliable signal");
  const auto at = (uint32_t)(trueUtcMs() / 1000);
  slopeRequestReset(SENSOR, at);
  slopeRequestReset(SENSOR, at - 1);
  sensorDataDirty = false;
  slopeLocalTick(); // same instant, deliberately before the next 10-minute evaluation
  CHECK(sensorDataDirty && slot()->savedResetAt == at && slot()->count == 0 && slot()->sampleCount == 0 &&
        !slot()->answer.ready && !slope_rule::has(slot()->water.floor), "save the latest reset immediately");
  restart(0);
  CHECK(slot()->savedResetAt == at && slot()->storedCdAir == air && slot()->count == 0 &&
        !slope_rule::has(slot()->water.floor), "reset survives reboot, preserving the air reference");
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

static void scenarioFiftyDays()
{
  fresh();
  CHECK(slopeClockResolved, "a fresh receiver starts its clock at once");

  // 6 h powered in air, then into the soil just watered.
  for (int k = 0; k < 36; k++) step(true);
  w = 0.95;
  bool sawWaterNow = false, sawOverdue = false, sawNoAir = false;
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
      if (sl->reason == slope_rule::REASON_NO_AIR) sawNoAir = true;
      if (sl->answer.ready && sl->verdict == slope_rule::WATER_NOW) sawWaterNow = true;
      const bool overdue = sl->answer.ready && sl->verdict == slope_rule::OVERDUE;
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
  CHECK(!sawNoAir, "never 'no air reference' (the air hours rolled out of the window on day ~30)");
  CHECK(sawWaterNow, "WATER NOW after the waterings stopped");
  CHECK(sawOverdue, "OVERDUE 48 h later");
  CHECK(notOverdueAfter == 0, "OVERDUE throughout once reached (%d ten-minute answers were not; the last "
        "watering's lead-in hours leave the record on day 47)", notOverdueAfter);
  CHECK(sl->answer.ready && sl->verdict == slope_rule::OVERDUE, "still OVERDUE on day 50 (last watering day 17 left the record on day 47), not %s", verdictName());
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
  CHECK(slopeClockResolved && slopeClockFromProbe, "a probe packet measured the time off");
  CHECK(std::llabs(slopeClockOutageMs - 2LL * 3600000LL) < 15LL * 60000LL,
        "time off measured as %lld min, not ~120", (long long)(slopeClockOutageMs / 60000));
  CHECK(sl->firstHour + sl->count - 1 >= lastHourBefore + 3, "hours continue after the time off");
  CHECK(sl->answer.ready && sl->verdict == slope_rule::OVERDUE, "OVERDUE again after the restart, not %s", verdictName());

  // Watering after the restart starts a new cycle (100 %, not an alert).
  w = 1.0;
  for (int k = 0; k < 6 * 30; k++) step(false);
  sl = slot();
  CHECK(sl->answer.ready && sl->verdict == slope_rule::OK, "a watering after the restart reads OK, not %s", verdictName());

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
  {"wet-pot", scenarioWetPot},
  {"alert-outlives-record", scenarioAlertOutlivesRecord},
  {"restart-after-watering", scenarioRestartAfterWatering},
  {"watering-shows-at-once", scenarioWateringShowsAtOnce},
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

// The rule's own answer on the receiver's record right now (what slopeRunSlot() feeds it), with none
// of the receiver's overrides.
static slope_rule::Status ruleOwn()
{
  const SlopeSlot& sl = *slot();
  slope_rule::Vec<slope_rule::Row> rows;
  for (uint16_t k = 0; k < sl.count; k++)
    if (sl.rows[k].n) rows.push_back(slopeRowOf(sl.firstHour + k, sl.rows[k]));
  const int32_t nowHour = slopeHourOf(slopeLocalMsAt(slopeUptimeMs()));
  if (sl.sampleCount) rows.push_back(slopeRowOf(nowHour, slopeAggregate(sl.samples, sl.sampleCount)));
  return slope_rule::slopeStatus(rows, sl.storedCdAir > 0 ? (double)sl.storedCdAir : slope_rule::NA, (double)nowHour);
}

static bool sameAsRule()
{
  const slope_rule::Status st = ruleOwn();
  const SlopeSlot& sl = *slot();
  return sl.reason == st.reason && (!st.ready || sl.verdict == st.verdict);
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

// Review 2026-12-08: 35 days, the probe silent 100 h (receiver on), then 12 h back. The rule starts a
// new period after a long absence and says "waiting for a watering" (the cloud says the same); the
// receiver's OVERDUE override used to reach back to the watering before the silence.
static void scenarioSilence()
{
  fresh();
  plantAndRun(35);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OVERDUE, "silence: OVERDUE on day 35 before it, not %s", verdictName());
  for (int k = 0; k < 600; k++) step(false, true, false); // 100 h unheard
  for (int k = 0; k < 72; k++) step(false);               // 12 h heard again
  const SlopeSlot* sl = slot();
  CHECK(!(sl->answer.ready && sl->verdict == slope_rule::OVERDUE),
        "silence: no OVERDUE from a watering before a 100 h silence (got %s)", verdictName());
  CHECK(sl->reason == slope_rule::REASON_WAITING, "silence: the rule's own 'waiting for a watering', not %s", verdictName());
  // From here to two weeks on, with waterings, the receiver says exactly what the rule says.
  int differ = 0;
  for (int k = 0; k < 6 * 24 * 14; k++)
  {
    if (k % (6 * 24 * 4) == 6 * 24) w = 1.0; // a watering every 4 days
    step(false);
    if (k % 6 == 5 && !sameAsRule()) differ++;
  }
  CHECK(differ == 0, "silence: the receiver's answer is the rule's own for 2 weeks after (%d hours differ)", differ);
  CHECK(slot()->answer.ready, "silence: and the rule is answering again by then (%s)", verdictName());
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
    if (slot()->answer.ready && slot()->verdict != slope_rule::OK) alerts++;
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
  CHECK(slot()->verdict == slope_rule::OVERDUE && slot()->lastWateringHour < 0, "alert kept: OVERDUE on day 25 with no watering seen, not %s", verdictName());
  const int32_t started = slot()->alertHour;
  CHECK(started > 0, "alert kept: its first hour is known");
  int lost = 0, paused = 0;
  for (int k = 0; k < 6 * 24 * 20; k++)
  {
    step(false);
    // The rule itself pauses for a few readings after the restart's hour away; the alert must come back unchanged.
    const bool pausedAfterRestart = ruleOwn().reason == slope_rule::REASON_PAUSED_RETURN && k - 6 * 24 * 14 <= 12;
    if (pausedAfterRestart) paused++;
    else if (!(slot()->answer.ready && slot()->verdict == slope_rule::OVERDUE)) lost++;
    if (k == 6 * 24 * 14) { restart(1.0); for (int j = 0; j < 12; j++) step(false); }
  }
  CHECK(slot()->truncated && lost == 0, "alert kept: OVERDUE to day 45 (%d answers were not)", lost);
  CHECK(paused <= 6, "alert kept: the pause after the restart is under an hour more (%d answers)", paused);
  CHECK(slot()->alertHour == started, "alert kept: from hour %d, now %d", (int)started, (int)slot()->alertHour);
  w = 1.0;
  for (int k = 0; k < 6 * 30; k++) step(false);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OK && slot()->alertHour < 0, "alert kept: a watering ends it (%s)", verdictName());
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
    CHECK(slot()->answer.ready && slot()->verdict != slope_rule::OK, "restart after watering: dry on day 14, not %s", verdictName());
    w = 1.0;
    for (int k = 0; k < minutes / 10; k++) step(false);
    restart(0.05);
    for (int k = 0; k < 6 * 12; k++) step(false);
    CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OK, "restart %d min after the watering: OK 12 h later, not %s",
          minutes, verdictName());
  }
}

// 2026-12-24 (maintainer: "i watered and it went up to yellow and then back down to red instead of up to 100%"): a
// watering of an OVERDUE pot reads OK within the hour. If those readings do not make up most of the hour (a glitch), the
// alert comes back with the hour it started and the last watering untouched: only finished hours are stored.
static void scenarioWateringShowsAtOnce()
{
  fresh();
  for (int k = 0; k < 36; k++) step(true);
  w = 1.0;
  while (realHours < 25 * 24) step(false);
  const int32_t started = slot()->alertHour;
  const int32_t watered = slot()->lastWateringHour;
  CHECK(slot()->verdict == slope_rule::OVERDUE && started > 0, "shows at once: OVERDUE first, not %s", verdictName());
  auto toHourStart = [] { do step(false); while (slot()->sampleCount != 1); };

  toHourStart();
  const double dry = w;
  w = 1.0;
  bool shown = false;
  for (int k = 0; k < 2; k++) { step(false); if (slot()->answer.ready && slot()->verdict == slope_rule::OK) shown = true; }
  CHECK(shown, "shows at once: wet readings read OK within 20 min, not %s", verdictName());
  CHECK(slot()->alertHour == started && slot()->lastWateringHour == watered, "shows at once: nothing stored before the hour ends");
  w = dry;
  for (int k = 0; k < 18; k++) step(false);
  CHECK(slot()->verdict == slope_rule::OVERDUE && slot()->alertHour == started && slot()->lastWateringHour == watered,
        "shows at once: a glitch leaves the alert as it was (%s, from hour %d not %d)", verdictName(), (int)slot()->alertHour, (int)started);

  for (int k = 0; k < 6 * 12; k++) step(false);
  toHourStart();
  w = 1.0;
  int until = 0;
  while (until < 12 && !(slot()->answer.ready && slot()->verdict == slope_rule::OK)) { step(false); until++; }
  CHECK(until <= 4, "shows at once: OK %d min after the watering", until * 10);
  int lost = 0;
  for (int k = 0; k < 6 * 30; k++) { step(false); if (!(slot()->answer.ready && slot()->verdict == slope_rule::OK)) lost++; }
  CHECK(lost == 0 && slot()->alertHour < 0 && slot()->lastWateringHour > watered, "shows at once: and it stays (%d answers were not OK)", lost);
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
  CHECK(sl != nullptr && sl->hasAnswer && sl->reason != slope_rule::REASON_NO_AIR, "default air: not 'no air reference' (%s)", verdictName());
  CHECK(sl != nullptr && sl->cdAirDefault && std::fabs(sl->cdAirUsed - slope_rule::DEFAULT_AIR_CD_PF) < 1e-4,
        "default air: uses the global %.4f pF (used %.4f)", slope_rule::DEFAULT_AIR_CD_PF, sl ? sl->cdAirUsed : NAN);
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

  // No probe within 30 minutes: the time off is unknown, so the time is too, for good.
  restart(5.0);
  for (int k = 0; k < 5; k++) step(false, true, false);
  CHECK(slopeClockResolved && !slopeClockFromProbe, "kept time: no probe heard, the time off counted as zero");
  CHECK(!keptTime(err) && !keptPending(), "kept time: then the time is unknown, not 5 h slow");
  for (int k = 0; k < 18; k++) step(false);
  restart(1.0);
  for (int k = 0; k < 3; k++) step(false);
  CHECK(slopeClockFromProbe && !keptTime(err), "kept time: and stays unknown after the next restart");
  tellTime();
  for (int k = 0; k < 18; k++) step(false);
  restart(1.0);
  step(false);
  CHECK(keptTime(err) && std::llabs(err) < 60000, "kept time: told again, it is kept again");

  // A phone's time arriving before the first probe is kept once the probe reports.
  restart(3.0);
  tellTime();
  CHECK(!keptTime(err), "kept time: not combined with a clock that still misses the time off");
  step(false);
  CHECK(keptTime(err) && std::llabs(err) < 60000, "kept time: taken after the first packet");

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
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OK && slot()->answer.daysSinceLastWatering > 2.0f,
        "timer: counts from the insertion before the first watering, not %s (%.2f d)", verdictName(),
        slot()->answer.daysSinceLastWatering);
  plantAndRun(4);
  const SlopeSlot* sl = slot();
  CHECK(sl->answer.ready && sl->verdict == slope_rule::OK, "timer: OK the day after the watering, not %s", verdictName());
  CHECK(std::fabs(sl->answer.daysSinceLastWatering - 1.0f) < 0.1f, "timer: watered %.2f days ago, not ~1", sl->answer.daysSinceLastWatering);
  CHECK(std::fabs(sl->percent - 80.0f) < 2.5f, "timer: 4 of 5 days left reads ~80 %%, not %.1f", sl->percent);
  plantAndRun(7.9);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OK, "timer: still OK at 4.9 days, not %s", verdictName());
  plantAndRun(8.1);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::WATER_NOW, "timer: WATER NOW at 5.1 days, not %s", verdictName());
  plantAndRun(11);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OK, "timer: the day-10 watering restarts it, not %s", verdictName());
  plantAndRun(23.9);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::WATER_NOW, "timer: WATER NOW 6.9 days after day 17, not %s", verdictName());
  plantAndRun(24.1);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OVERDUE, "timer: OVERDUE 7.1 days after day 17, not %s", verdictName());
  int notOverdue = 0;
  int soilAlert = -1;
  while (realHours < 50 * 24)
  {
    step(false);
    if (soilAlert < 0) soilAlert = slot()->water.alert;
    if (!(slot()->answer.ready && slot()->verdict == slope_rule::OVERDUE)) notOverdue++;
  }
  CHECK(slot()->truncated, "timer: the record rolled past 30 days");
  CHECK(notOverdue == 0, "timer: OVERDUE through day 50 (%d ten-minute answers were not)", notOverdue);
  CHECK(std::fabs(slot()->answer.daysSinceLastWatering - 33.0f) < 0.2f, "timer: watered %.2f days ago on day 50, not ~33",
        slot()->answer.daysSinceLastWatering);
  // Off again: the slope rule's own alert for the day-17 watering, which has left the record, is still standing.
  cardWaterDays[SENSOR] = 0;
  for (int k = 0; k < 12; k++) step(false);
  CHECK(slot()->answer.ready && slot()->verdict == slope_rule::OVERDUE, "timer off: the rule's standing alert, not %s", verdictName());
  CHECK(soilAlert > 17 * 24 && slot()->water.alert == soilAlert, "timer off: original soil alert hour was preserved");
  // Two delayed resets both predate the first retained row. Only the
  // second postdates the watering on day 17.
  tellTime(0);
  const int32_t origin = slot()->lastWateringHour;
  slopeRequestReset(SENSOR, (uint32_t)(EPOCH_MS / 1000 + 16 * 86400));
  slopeLocalTick();
  CHECK(origin >= 17 * 24 && slot()->lastWateringHour == origin, "older reset keeps the day-17 timer");
  slopeRequestReset(SENSOR, (uint32_t)(EPOCH_MS / 1000 + 19 * 86400));
  slopeLocalTick();
  CHECK(slot()->lastWateringHour < 0, "newer reset clears the timer even after the watering left the record");
}
