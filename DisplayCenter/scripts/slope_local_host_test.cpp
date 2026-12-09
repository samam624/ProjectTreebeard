// SlopeLocal.h (the receiver's own MSV4 slope rule: hourly store, clock, persistence) run on the host
// against a simulated probe, with an in-memory LittleFS (slope_local_host_stubs.h). It checks what the
// parity test (verify_slope_rule_cpp.mjs) cannot: the receiver's own record over time.
//   - 6 h powered in air, then into soil; three weekly waterings, then none.
//   - The answer is never "no air reference", including after day 30, when the air hours the air
//     reference was learned from have rolled out of the 30-day window (found 2026-12-08).
//   - The pot goes WATER NOW then OVERDUE after the waterings stop, and stays OVERDUE past day 30.
//   - A restart (receiver off 2 h) keeps the record and the air reference, and the clock measures the
//     time off from the probe's wake counter.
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
    r.rawBareTankFdcCounts = ((uint32_t)1350 << 16) | 0;           // Cd 13.50 pF, Cm 0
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
static void step(bool inAir, bool receiverOn = true)
{
  realHours += 1.0 / 6.0;
  if (!inAir) w *= std::exp(-(1.0 / 6.0) / TAU_H);
  wake++;
  if (!receiverOn) return;
  fakeUptimeUs += WAKE_US;
  const SensorReading r = reading(inAir);
  slopeLocalIngest(SENSOR, r);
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
  // Everything in RAM is gone; LittleFS (hostFiles) stays.
  slopeSlots = nullptr;
  slopeLocalReady = false;
  slopeClockResolved = false;
  slopeClockFromProbe = false;
  slopeClockOutageMs = 0;
  slopeLastRunMs = 0;
  slopeLastClockSaveMs = 0;
  // The receiver is off: the probe keeps waking and the pot keeps drying.
  for (int k = 0; k < (int)std::lround(offHours * 6); k++) step(false, false);
  fakeUptimeUs = 2000000; // 2 s into the new boot
  slopeLocalBegin();
}

int main(int argc, char** argv)
{
  Serial.quiet = !(argc > 1 && strcmp(argv[1], "-v") == 0);
  fakeUptimeUs = 1000000;
  slopeLocalBegin();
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

  printf(failures ? "%d check(s) failed\n" : "SlopeLocal.h host test: all checks passed\n", failures);
  return failures ? 1 : 0;
}
