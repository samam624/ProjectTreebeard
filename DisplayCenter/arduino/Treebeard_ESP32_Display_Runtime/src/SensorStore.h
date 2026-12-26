// The latest reading from every probe, and whether it is still fresh enough to show.
#pragma once

// Which numeric scale a stored moisture is on; see MSV2_MOISTURE_SCALE_VERSION in ProbePacket.h.
static inline uint8_t moistureScaleVersion(bool wideRaw, bool caplessTank, bool msv4)
{
  if (!wideRaw) return MSV2_MOISTURE_SCALE_VERSION;
  if (msv4) return MSV4_MOISTURE_SCALE_VERSION;
  return caplessTank ? MSV3_CAPLESS_MOISTURE_SCALE_VERSION : MSV3_MOISTURE_SCALE_VERSION;
}

// The stored form of an MSV4 reading's diagnostics (see MSV4_ADV_FLAG2_LAYOUT_B): Cm in 0.1 pF
// in the low half of rawBareTankFdcCounts, Cd in 0.01 pF in the high half. bareTankValid stays
// false so nothing mistakes the word for a tank reference.
static inline uint16_t msv4CmDeciPf(uint32_t packed) { return (uint16_t)(packed & 0xFFFFUL); }
static inline uint16_t msv4CdCentiPf(uint32_t packed) { return (uint16_t)(packed >> 16); }

// The MSV4-only raw fields for the hand-built JSON paths. Rsoil itself is already out as
// raw.fdcCounts and the tip temperature as raw.boardTempQuarterC, which is how they reach the
// existing cloud columns.
static inline uint32_t historyFdcCountsField(uint32_t rawFdcCounts, uint8_t moistureScale)
{
  return moistureScale == MSV4_MOISTURE_SCALE_VERSION ? (rawFdcCounts & MSV4_RSOIL_MASK) : rawFdcCounts;
}

static inline uint16_t msv4EncodeDieTemp(bool valid, int16_t quarterC)
{
  return valid ? (uint16_t)(quarterC + MSV4_DIE_TEMP_HISTORY_OFFSET) : 0;
}

static inline bool msv4DecodeDieTemp(uint16_t encoded, int16_t& quarterC)
{
  if (encoded == 0) return false;
  quarterC = (int16_t)((int32_t)encoded - MSV4_DIE_TEMP_HISTORY_OFFSET);
  return true;
}

struct SensorReading
{
  bool seen = false;
  uint32_t wake = 0;
  // `moisture` is what every display/web surface shows and what the cloud stores as
  // display_moisture; `measuredMoisture` is the derived reading, stored in the original history
  // column. 2026-12-11: the display smoothing filter was removed at the maintainer's request (on a
  // 10-minute MSV4 cadence it held a watering back for 30-40 minutes), so the two are now equal
  // except on an MSV3 probe whose temperature compensation is Active, where `moisture` is the
  // compensated equivalent. See DisplayCenter/docs/DISPLAY_MOISTURE_UNSMOOTHED_2026-12-11.md.
  uint16_t moisture = 0;
  uint16_t measuredMoisture = 0;
  uint8_t batteryPercent = BATTERY_UNKNOWN;
  int rssi = 0;
  uint32_t lastSeenMs = 0;
  // When the probe last delivered a MEASUREMENT. lastSeenMs also moves on a failed measurement
  // (the probe is reachable, its battery still updates), so it cannot say the moisture is fresh.
  bool moistureSeen = false;
  uint32_t lastMoistureMs = 0;
  // MSV4 only: when the blade was really measured. The probe sends every minute but measures every
  // 10th wake (production build) and repeats that result in between, so lastMoistureMs, which times
  // the packet, called a 9-minute-old number new: on 2026-12-12 a probe already out of the water
  // still read as in it. Display only. moistureStale() and the cloud stay on lastMoistureMs.
  uint32_t msv4MeasuredMs = 0;
  bool msv4MeasuredAtLeast = false;  // only repeats heard since boot: the true age is larger
  uint32_t missed = 0;
  uint32_t received = 0;
  uint32_t missedTotal = 0;
  // Raw, uncalibrated values as transmitted by 2026-07-28-rework probes (see
  // calibrateRawMoisture()/calibrateRawBattery()) - kept alongside the calibrated fields
  // above instead of being discarded after use, specifically so the raw sensed signal
  // stays visible for troubleshooting instead of only ever being seen through whatever
  // calibration transform happened to apply. hasRaw is false for probes still on
  // pre-rework firmware (legacy packet, no raw fields to show).
  bool hasRaw = false;
  uint16_t rawMoistureKHz = 0;
  uint16_t rawBatteryMv = 0;
  bool rawCharging = false;
  // 2026-08-22: MSV3's FDC2214 raw reading (~18-22 million on this board) -
  // does not fit in rawMoistureKHz (uint16_t, and that field's own display
  // formatting hardcodes a "kHz" suffix that would be actively wrong for an
  // LC-tank frequency-counter value). wideRaw distinguishes which of the two
  // raw fields is populated; moisture/batteryPercent above are always the
  // calibrated values regardless of which wire format produced them.
  bool wideRaw = false;
  uint32_t rawFdcCounts = 0;
  // 2026-08-25: present only on a >=23-byte MSV3 diagnostic packet (see
  // MSV3_DIAGNOSTIC_PACKET_LEN). Board (die) temperature and bare-tank FDC reference are
  // separate raw observables, NOT a computed/compensated moisture value - never derive or
  // display a "soil temperature" from these here; that interpretation is deliberately deferred
  // to the receiver/cloud side later. validity booleans, not zero, represent an invalid/absent
  // reading, since 0 is itself a plausible raw value for either field.
  bool hasMsv3Diagnostics = false;
  bool boardTempValid = false;
  int16_t rawBoardTempQuarterC = 0;
  bool bareTankValid = false;
  uint32_t rawBareTankFdcCounts = 0;
  // Probe flag bit6. C17 is physically absent and firmware never selects mux code 2/3, so the
  // bare field must be invalid and the capless presentation scale/calibration epoch must be used.
  bool caplessTank = false;
  uint8_t tankPhase = 0;
  // Probe flag bit7: an MSV4 conductance packet. rawFdcCounts is then Rsoil in 0.1 ohm,
  // rawBoardTempQuarterC is the blade-tip NTC, rawBareTankFdcCounts is Cm | Cd << 16
  // (see msv4CmDeciPf()), and tankPhase is 1 on the wake the probe actually measured and 0 on
  // the wakes that repeat that measurement. See MSV4_MOISTURE_SCALE_VERSION.
  bool msv4 = false;
  // MSV4 26-byte packets only: nRF52840 die temperature. Kept apart from rawBoardTempQuarterC,
  // which on an MSV4 is the tip thermistor.
  bool msv4DieTempValid = false;
  int16_t msv4DieTempQuarterC = 0;
  // MSV4 fit RMS residual in 1e-4 of drive, and Cp in 0.1 pF when the packet still carried it
  // (layout A; 0 = not sent). rawFdcCounts above is the resistance alone.
  uint8_t msv4FitRmsE4 = 0;
  uint8_t msv4CpDeciPf = 0;
  // MSV4 raw sweep from the probe's scan response (probe 262172 onward), kept as the 24 packed
  // bytes it arrived as, with the full wake it belongs to and when it arrived. Forwarded to the
  // cloud as raw.msv4.sweep; see handleMsv4SweepScanResponse().
  bool msv4SweepValid = false;
  uint32_t msv4SweepWake = 0;
  uint32_t msv4SweepAtMs = 0;
  uint8_t msv4Sweep[MSV4_SWEEP_POINT_BYTES] = {};
  // Receiver-derived shadow channel. This never overwrites rawFdcCounts or the original
  // measuredMoisture. In Active mode (and only after two accepted daily fits), the equivalent
  // corrected count is what the display shows; cloud history still receives both.
  bool temperatureCompensationValid = false;
  int32_t temperatureCompensatedLogRatioPpm = 0;
  uint16_t temperatureCompensatedEquivalentMoisture = 0;
  uint8_t temperatureCompensationModelVersion = 0;
  uint8_t temperatureCompensationConfiguredMode = TEMPERATURE_COMPENSATION_LEARNING;
  uint8_t temperatureCompensationEffectiveMode = TEMPERATURE_COMPENSATION_LEARNING;
  uint8_t temperatureCompensationConfidencePercent = 0;
  float temperatureCompensationGainPerC = TEMPERATURE_COMPENSATION_DEFAULT_SEED_GAIN_PER_C;
  float temperatureCompensationReferenceC = TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C;
  uint32_t temperatureCompensationEpoch = 0;
  // Set when the probe advertised but reported its FDC read as failed (flag bit5), or when
  // the count it sent is implausible. The probe is reachable; the number is not a measurement.
  bool sensorFault = false;
};

SensorReading sensors[MAX_SENSOR_ID + 1];

// Guards every sensors[] read/write. Readers take a short value copy and release the
// lock before rendering or JSON allocation; the BLE callback publishes one complete
// record while holding the same lock. This prevents logical packet tearing without
// keeping interrupts disabled around slow display/network operations.
portMUX_TYPE sensorsMux = portMUX_INITIALIZER_UNLOCKED;

bool copySensorReading(uint8_t sensorId, SensorReading& destination)
{
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
  {
    return false;
  }
  portENTER_CRITICAL(&sensorsMux);
  destination = sensors[sensorId];
  portEXIT_CRITICAL(&sensorsMux);
  return true;
}

// 2026-08-13: back down from 3900s (65 min). That value was sized for a 30-minute
// probe wake/advertise cadence that's since been superseded (see 2026-08-09 in
// docs/STATUS_HANDOFF.md) - probes are back on the same ~10s-measure/60s-advertise
// bench cadence 90s was originally tuned for, with immediate advertises on a big
// moisture swing making steady-state gaps typically shorter than 60s, not longer.
// 180s tolerates two fully missed 60s advertises (packet loss or a bad scan window)
// plus margin before a card actually goes stale, while still flagging a truly
// dead/dead-battery probe within a few minutes instead of over an hour.
const uint32_t DEFAULT_STALE_SECONDS = 180;
volatile uint32_t staleSeconds = DEFAULT_STALE_SECONDS;  // from /ui.json

// Whether a card's moisture (its number, its colour and its blink) is too old to show. A probe that
// keeps advertising only FAILED measurements is reachable, but its last moisture ages out exactly
// like a silent probe's: until 2026-12-07 every fault packet refreshed lastSeenMs, so a probe whose last good reading was overdue kept its card blinking while it
// reported nothing but faults.
bool moistureStale(const SensorReading* reading)
{
  return reading == nullptr || !reading->moistureSeen || (millis() - reading->lastMoistureMs > staleSeconds * 1000UL);
}
