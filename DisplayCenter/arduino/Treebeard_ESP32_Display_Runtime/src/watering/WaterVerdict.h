// Does this plant need water? The answer's type, the thresholds behind it for older probes, and each card's own
// reminder settings, which cacheCardSettings() (UiConfig.h) reads from /ui.json. Everything that shows or acts on an answer
// goes through waterVerdict().
//
// Part of the sketch, not a separate translation unit: included where the shared types are known.
#pragma once

// Cached result of the periodic /autocal cloud pull (see runCloudAutoCalPull) - a
// self-learned moisture range per sensor, replacing manually-guessed dry/wet
// thresholds. "ready" gates whether there's enough history (min sample count + min
// elapsed days, enforced server-side in receiver-snapshot's autocal=1 branch) to trust
// the learned bounds yet; until then, callers should fall back to the manual/default
// thresholds instead of using dryBound/wetBound.
//
// An MSV4 probe's answer comes from the receiver itself (SlopeLocal.h) as `verdict` and `waterLeft`. dryBound and
// wetBound then only repeat the verdict for a hosted page or cloud function that does not know those two fields.
enum class WaterVerdict : uint8_t { None, Ok, WaterNow, Overdue };  // None: work it out from the learned range

struct AutoCalState
{
  bool ready = false;
  WaterVerdict verdict = WaterVerdict::None;
  int16_t waterLeft = -1; // the soil rule's whole percent, also while the days timer decides; -1 when it has none
  int dryBound = 0;
  int wetBound = 0;
  float daysSinceLastWatering = -1.0f; // informational only - no longer drives any alert
  // Epoch ms of the last detected watering event, -1 if none observed yet. Kept alongside
  // daysSinceLastWatering (a rolling float, blind to calendar-day boundaries) because only
  // a real timestamp lets a client render a correct "today"/"yesterday"/"Nd ago" label in
  // its own local timezone - see the phone page's wateredAgoText(). Not consumed by
  // firmware itself, just piped through to the local /data endpoint.
  double lastWateredAtMs = -1.0;
  // 2026-11-19: millis() when this state arrived from a cloud pull, 0 if it came from the
  // LittleFS cache (which does not keep daysSinceLastWatering). The receiver has no wall
  // clock, so a card's "Watered Nd ago" is daysSinceLastWatering plus the time since this.
  uint32_t pulledAtMillis = 0;
  // Retained for compatibility with older cloud responses. Watering-cycle calibration
  // no longer uses the rolling-percentile floor clamp, so new responses leave this false.
  bool dryBoundTrendingLower = false;
  // 2026-12-07: the cloud saw the probe disturbed after it had learned (region.ts rule 6). Not
  // ready either way; the card says UNCERTAIN instead of LEARNING until the next watering.
  bool uncertain = false;
  // 2026-12-14: an MSV4 probe's latest readings are in air. Not ready; the card says NOT IN SOIL.
  bool outOfSoil = false;
  // 2026-12-07 (MSV4 water-balance model): the cloud's WATER NOW came within a third of the usual
  // interval since the last watering. A note and no blink or buzzer; the advice is unchanged.
  bool soonerThanUsual = false;
  // 2026-10-11: dryBound/wetBound are the cloud's "water now" region (receiver-snapshot's
  // region.ts, asked for with region=1): wetBound is the level the pot settled at after its
  // last watering and dryBound the top of the region the user waters in. Only then does a card
  // say WATER NOW below 0 %. On the older learned range 0 % was wherever the last waterings
  // happened, and saying so there would be a guess.
  bool region = false;
};

// One answer per sensor from the cloud, for every probe that is not an MSV4.
AutoCalState autoCal[MAX_SENSOR_ID + 1];

// runCloudAutoCalPull() writes on the cloud task while rendering, /data serialization,
// and BLE packet handling read on other tasks/cores. Treat each state as one
// record for the same reason as sensors[].
portMUX_TYPE autoCalMux = portMUX_INITIALIZER_UNLOCKED;

portMUX_TYPE cardSettingsMux = portMUX_INITIALIZER_UNLOCKED;  // for the three settings below
enum class BeaconCardMode : uint8_t { Absent, Manual, Auto };
BeaconCardMode beaconCardModes[MAX_SENSOR_ID + 1] = {};
// Per-card MSV4 percentage of estimated water left. Zero selects the default.
uint8_t cardWaterLinePercent[MAX_SENSOR_ID + 1] = {};
const uint8_t WATER_LINE_MIN_PERCENT = 5;
const uint8_t WATER_LINE_MAX_PERCENT = 60;
// A timer overrides soil reminders for this plant.
uint8_t cardWaterDays[MAX_SENSOR_ID + 1] = {};
const uint8_t WATER_DAYS_MIN = 1;
const uint8_t WATER_DAYS_MAX = 60;

// 0-100 is exactly the historical dry-to-wet range, same as it has always been - 0 at the
// driest ever learned, 100 at the wettest. Unlike the old version, this does NOT clamp
// below zero: a reading drier than anything on record keeps counting down as a negative
// number instead of pinning at 0 forever, so "how much drier than ever before" stays
// visible. Still clamped at 100 on top - "more than fully watered" isn't meaningful. Signed
// return type reflects this; BATTERY_UNKNOWN (255) remains a safe stale-data sentinel since
// it's far outside any real percent this can produce.
int16_t moisturePercent(uint16_t moisture, int dry, int wet)
{
  if (wet <= dry)
  {
    wet = dry + 1;
  }
  const long range = wet - dry;
  const long numerator = ((long)moisture - dry) * 100L;
  // Match the web clients' rounded percentage instead of truncating toward zero. This
  // keeps the exact alert boundaries consistent on every display.
  const long percent = numerator >= 0
    ? (numerator + range / 2) / range
    : (numerator - range / 2) / range;
  return (int16_t)min(100L, percent);
}

// 0 is the watering-line inflection point - literally the driest this sensor has ever
// recorded (moisturePercent()'s own zero), not a padded-above-dry cue. 0-100 (this sensor's
// entire learned dry-to-wet range) is normal, unchanged from how it has always displayed.
// Crossing below 0 means "drier than ever observed" and is genuinely new information, which
// is why color/alerts only escalate there: MOISTURE_DANGER_PERCENT is the overdue boundary -
// red and actually blinking/buzzing (slotNeedsBlink()), not just a warning. Between 0 and
// the danger threshold is a quiet yellow warning. MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT is a
// display-layout constant, not an alert threshold: the bar's marker (moistureBarPercent()) and
// the boundary between its "0-100" region and its open-ended negative region both sit at
// this fraction of the bar's width, so the unbounded negative range has a fixed, finite
// strip of the bar to render into before the bar goes fully empty. All of this is shared by
// the moisture color, the blink/buzzer trigger, and the bar so every alert on this display -
// and both web clients, see tests/verify_moisture_alert_thresholds.mjs - fires at exactly
// the same points and renders the same layout.
//
// 2026-10-11, the water-now region: on a region-calibrated sensor 100 % is the level the pot
// settled at after its last watering, 0 % is the top of the region the user waters in, and the
// bottom of that region always lands on -21 % (100 * (0.925 - 1.12) / 0.925, REGION_OVERDUE_PERCENT
// in receiver-snapshot's region.ts). So the danger threshold moved from -10 to -21: at -10 the
// display blinked and buzzed through waterings the maintainer called right on time
// (cloud/docs/MOISTURE_PERCENT_RANGE_AND_FERTILIZER_2026-10-11.md).
const int16_t MOISTURE_WATER_LINE_PERCENT = 0;
const int16_t MOISTURE_DANGER_PERCENT = -21;
const uint8_t MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT = 30;

// Does this plant need water? The one place that decides it for the card, the blink, the buzzer and the probe's LED:
// the receiver's own answer for an MSV4 probe, else where the reading lies against its range. 0-100 (the full learned
// dry-to-wet range) is fine, below 0 is drier than ever recorded, and overdue starts at the danger threshold.
WaterVerdict waterVerdict(WaterVerdict own, uint16_t moisture, int dry, int wet)
{
  if (own != WaterVerdict::None)
  {
    return own;
  }
  const int16_t percent = moisturePercent(moisture, dry, wet);
  return percent <= MOISTURE_DANGER_PERCENT ? WaterVerdict::Overdue
    : percent < MOISTURE_WATER_LINE_PERCENT ? WaterVerdict::WaterNow : WaterVerdict::Ok;
}
