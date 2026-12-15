// This board's own ADC zero, learned at boot and followed from then on (2026-12-12).
//
// The SAADC's offset calibration can land on either of two levels about 9 LSB apart, and where
// they sit differs by board. Every fixed window tried so far (262163, 262165, 262169) was set from
// some boards and wrong for the next: on board 3 both levels fitted inside -15..-1, and 39 % of its
// battery readings came out about 16 mV low. So nothing here is a board's number. A boot takes
// LEARN_CALS calibrations, reads a grounded input after each, and keeps the level most of them
// landed on. A wake calibrates again while it is off that level, TRIES in all, and the zero is
// then subtracted: the level's running average when the wake is on it (one zero is noisier than
// the battery reading it would correct), this wake's own zero when it is not.
//
// Because the zero is subtracted, it does not matter which of the two levels a boot learns.
//
// Plain C++ with no Arduino dependency: MSV4/scripts/test_msv4_adc_zero.py compiles exactly this
// file on the host. Zeros are in LSB at gain 1/6, 12 bits: one is 0.88 mV at the pin and 1.76 mV
// on the battery.
#pragma once

#include <stdint.h>

namespace adc_zero
{
constexpr uint8_t LEARN_CALS = 12;
constexpr uint8_t TRIES = 5;
// On the level. The two sit about 9 LSB apart on the battery, but two single zeros of board 3 were
// 7 apart (2026-12-12), so this stays under half of that. A good zero turned away costs one more
// calibration; a wrong one let in costs 16 mV.
constexpr int32_t RADIUS = 3;
constexpr int32_t SANE_LSB = 30;     // a zero beyond this is not an offset; it corrects nothing
constexpr int32_t FOLLOW_SHIFT = 3;  // the level moves 1/8 of the way to each zero that is on it
constexpr uint8_t LOST_WAKES = 6;    // this many wakes in a row off the level: it has moved, learn again

struct Level
{
  bool known = false;
  int32_t sixteenths = 0;
  uint8_t misses = 0;   // wakes in a row that ended off it
};

inline int32_t distance(int32_t a, int32_t b) { return a > b ? a - b : b - a; }

inline bool sane(int32_t zero) { return zero >= -SANE_LSB && zero <= SANE_LSB; }

inline bool onLevel(const Level& level, int32_t zero)
{
  return level.known && distance(zero * 16, level.sixteenths) <= RADIUS * 16;
}

// Keeps the level with the most zeros on it; on a tie the first found. No sane zero at all leaves
// the level unknown.
inline void learn(Level& level, const int32_t* zeros, uint8_t count)
{
  level = Level();
  uint8_t most = 0;
  for (uint8_t i = 0; i < count; i++)
  {
    if (!sane(zeros[i])) continue;
    uint8_t near = 0;
    int32_t sum = 0;
    for (uint8_t j = 0; j < count; j++)
    {
      if (!sane(zeros[j]) || distance(zeros[i], zeros[j]) > RADIUS) continue;
      near++;
      sum += zeros[j];
    }
    if (near <= most) continue;
    most = near;
    level.known = true;
    level.sixteenths = sum * 16 / near;
  }
}

// Once per wake, with the zero it ended on. Temperature moves the offset, so the level follows the
// zeros that are on it. If it moved too fast to follow, this wake and the few before it were
// corrected by their own zeros, and forgetting the level makes the next wake learn it again.
inline void follow(Level& level, int32_t zero)
{
  if (!level.known) return;
  if (sane(zero) && onLevel(level, zero))
  {
    level.misses = 0;
    level.sixteenths += (zero * 16 - level.sixteenths) / (1 << FOLLOW_SHIFT);
  }
  else if (++level.misses >= LOST_WAKES)
  {
    level = Level();
  }
}

// What to subtract from this wake's readings, in LSB. With no usable zero: the level if there is
// one, otherwise nothing, which is what every image before this one did.
inline float offsetLsb(const Level& level, bool zeroRead, int32_t zero)
{
  if (zeroRead && sane(zero) && !onLevel(level, zero)) return static_cast<float>(zero);
  return level.known ? level.sixteenths / 16.0f : 0.0f;
}
}  // namespace adc_zero
