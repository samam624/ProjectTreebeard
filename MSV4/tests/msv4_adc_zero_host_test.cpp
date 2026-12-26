// Host test of AdcZero.h, the exact header the probe compiles. Run by test_msv4_adc_zero.py.
// The boards here are synthetic: two calibration levels 9 LSB apart with a chosen share on the
// low one, read with a chosen noise. The old rule is simulated beside the new one, so the test
// also says that it reproduces the fault it is meant to end.
#include "../arduino/MSV4_Moisture_BLE_Sleep/AdcZero.h"

#include <cmath>
#include <cstdio>
#include <random>

static int failures = 0;
static long checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { failures++; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

struct Board
{
  const char* name;
  double high;       // where the upper level sits, LSB
  double lowShare;   // chance a calibration lands on the lower one
  double zeroNoise;  // sd of one zero reading, LSB
  double driftPerWake;
  double step = 9.0;
};

struct Result { double sdMv, worstMv, spikes, offWakes, calsPerWake; int relearned; };

static std::mt19937 rng(20261212);

static Result run(const Board& b, bool learned, int wakes)
{
  std::normal_distribution<double> gauss(0.0, 1.0);
  std::uniform_real_distribution<double> uniform(0.0, 1.0);
  adc_zero::Level level;
  const double usual = b.high - (b.lowShare > 0.5 ? b.step : 0.0);   // what the old rule is judged from
  double offset = 0, sum = 0, sum2 = 0, worst = 0;
  long cals = 0, off = 0, spikes = 0;
  int relearned = -1;
  for (int w = 0; w < wakes; w++)
  {
    const double drift = b.driftPerWake * w;
    auto calibrate = [&]() -> int32_t {
      offset = b.high + drift - (uniform(rng) < b.lowShare ? b.step : 0.0);
      cals++;
      return (int32_t)std::lround(offset + b.zeroNoise * gauss(rng));
    };
    int32_t zero = 0;
    double take = 0;
    if (learned)
    {
      if (!level.known)
      {
        int32_t z[adc_zero::LEARN_CALS];
        for (auto& v : z) v = calibrate();
        adc_zero::learn(level, z, adc_zero::LEARN_CALS);
        CHECK(level.known);
        relearned++;
      }
      for (int t = 0; t < adc_zero::TRIES; t++)
      {
        zero = calibrate();
        if (adc_zero::onLevel(level, zero)) break;
      }
      if (!adc_zero::onLevel(level, zero)) off++;
      take = adc_zero::offsetLsb(level, true, zero);
      adc_zero::follow(level, zero);
    }
    else
    {
      for (int t = 0; t < 3; t++)   // 262169 to 262195: accept -15..-1, the last one stands
      {
        zero = calibrate();
        if (zero >= -15 && zero <= -1) break;
      }
    }
    // The battery's error from the offset alone, and the read's own noise of about 1 LSB.
    const double error = (offset - take) * 2 * 3600.0 / 4096.0;
    const double centred = learned ? error : error - (usual + drift) * 2 * 3600.0 / 4096.0;
    sum += centred; sum2 += centred * centred;
    worst = std::fmax(worst, std::fabs(centred));
    if (std::fabs(centred) >= 10.0) spikes++;
  }
  const double mean = sum / wakes;
  return {std::sqrt(sum2 / wakes - mean * mean), worst, 100.0 * spikes / wakes, 100.0 * off / wakes,
          (double)cals / wakes, relearned};
}

int main()
{
  using namespace adc_zero;
  // learn(): the majority level, its mean, and what it does with nonsense.
  {
    Level l;
    const int32_t z[12] = {-1, 0, -10, -1, -2, -9, -1, -11, 0, -1, -10, -1};
    learn(l, z, 12);
    CHECK(l.known && l.sixteenths < 0 && l.sixteenths > -2 * 16);
    const int32_t low[12] = {-10, -10, -1, -11, -9, -10, 0, -10, -1, -10, -10, -11};
    learn(l, low, 12);
    CHECK(l.known && l.sixteenths < -9 * 16 && l.sixteenths > -11 * 16);
    const int32_t bad[3] = {400, -300, 99};
    learn(l, bad, 3);
    CHECK(!l.known);
    learn(l, bad, 0);
    CHECK(!l.known);
    const int32_t one[2] = {5, 4000};
    learn(l, one, 2);
    CHECK(l.known && l.sixteenths == 5 * 16);
  }
  // offsetLsb(): every way a wake can end.
  {
    Level l;
    CHECK(offsetLsb(l, false, 0) == 0.0f);
    CHECK(offsetLsb(l, true, -7) == -7.0f);
    CHECK(offsetLsb(l, true, 500) == 0.0f);
    l.known = true; l.sixteenths = -20;
    CHECK(offsetLsb(l, true, -3) == -1.25f);
    CHECK(offsetLsb(l, true, -10) == -10.0f);
    CHECK(offsetLsb(l, true, 500) == -1.25f);
    CHECK(offsetLsb(l, false, 0) == -1.25f);
  }
  // follow(): stays on target, and forgets a level that has gone.
  {
    Level l; l.known = true; l.sixteenths = 0;
    for (int i = 0; i < 60; i++) follow(l, 3);
    CHECK(l.known && l.sixteenths > 2 * 16 && l.sixteenths <= 3 * 16);
    for (int i = 0; i < LOST_WAKES - 1; i++) follow(l, 20);
    CHECK(l.known);
    follow(l, 2); CHECK(l.known && l.misses == 0);
    for (int i = 0; i < LOST_WAKES; i++) follow(l, 20);
    CHECK(!l.known);
    follow(l, 20); CHECK(!l.known);
  }
  // The offset never exceeds what SANE_LSB allows, whatever the zeros are.
  {
    std::uniform_int_distribution<int32_t> any(-4096, 4095);
    Level l;
    for (int i = 0; i < 200000; i++)
    {
      int32_t z[LEARN_CALS];
      for (auto& v : z) v = any(rng) / (i % 3 ? 100 : 1);
      if (!l.known) learn(l, z, LEARN_CALS);
      const float o = offsetLsb(l, i % 7 != 0, z[0]);
      CHECK(o >= -SANE_LSB && o <= SANE_LSB);
      follow(l, z[0]);
    }
  }

  const Board boards[] = {
      {"board 3, outdoors", -1.0, 0.20, 0.7, 0.0},
      {"board 3, indoors", -1.0, 0.67, 0.7, 0.0},
      {"board 1 (new module)", 0.0, 0.10, 0.7, 0.0},
      {"board 1 (old module)", 4.5, 0.98, 0.7, 0.0, 9.5},
      {"board 2", 0.0, 0.92, 0.7, 0.0, 11.0},
      {"levels only 7 apart", -1.0, 0.40, 0.7, 0.0, 7.0},
      {"one level only", -7.0, 0.0, 0.7, 0.0},
      {"even split, noisy zero", -1.0, 0.50, 1.5, 0.0},
      {"drifting 1 LSB an hour", -8.0, 0.30, 0.7, 1.0 / 6.0},
  };
  std::printf("%-24s %28s   %s\n", "", "262169 rule", "learned zero");
  std::printf("%-24s %8s %8s %9s   %8s %8s %9s %9s %9s\n", "synthetic board", "sd mV", "worst", ">=10 mV",
              "sd mV", "worst", ">=10 mV", "off level", "cals/wake");
  for (const Board& b : boards)
  {
    const int wakes = b.driftPerWake ? 144 : 20000;
    const Result was = run(b, false, wakes);
    const Result now = run(b, true, wakes);
    std::printf("%-24s %8.1f %8.1f %8.1f%%   %8.1f %8.1f %8.1f%% %8.1f%% %9.1f\n", b.name, was.sdMv,
                was.worstMv, was.spikes, now.sdMv, now.worstMv, now.spikes, now.offWakes, now.calsPerWake);
    CHECK(now.spikes < 0.2);
    CHECK(now.sdMv < 2.0);
  }
  // It must reproduce the fault, or passing means nothing.
  CHECK(run(boards[0], false, 20000).spikes > 10.0);
  // A level that jumps out of reach is learned again instead of chased for ever.
  CHECK(run({"fast drift", 0.0, 0.0, 0.5, 0.9}, true, 25).worstMv < 10.0);

  std::printf("%ld checks, %d failure(s)\n", checks, failures);
  return failures ? 1 : 0;
}
