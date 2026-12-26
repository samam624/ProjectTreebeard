// Turns a probe's raw numbers into the moisture and battery percent the receiver shows and stores.
#pragma once

const uint8_t BATTERY_UNKNOWN = 255;
// Soil conductivity rises about 2 %/C, the standard EC correction. The probe sends Rsoil
// uncorrected with the tip temperature beside it, so the correction lives here with every other
// calibration.
const float MSV4_EC_TEMPCO_PER_C = 0.02f;
const float MSV4_EC_REFERENCE_C = 25.0f;
// Presentation units per decade of resistance; see calibrateMsv4Moisture().
const float MSV4_MOISTURE_UNITS_PER_DECADE = 10000.0f;
// The BQ25504 stops charging this cell at VBAT_OV and switches the load off at VBAT_OK falling
// (nominal resistor values, MSV4/docs/MSV4_PROBE_BOM_2026-09-16.md), so an MSV4 battery only ever
// moves through that slice of the LiPo curve.
const float MSV4_BATTERY_EMPTY_MV = 3369.0f;
// 2026-12-04: R13 reworked 4.99M -> 4.42M on all five MSV4 boards (VBAT_OV nominal ~4.15 V); the
// final power config (maintainer 2026-12-07) is two 60 mAh cells in parallel with that R13. Board 5
// (sensor 14) holds 4108-4124 mV at the cap for days; board 1's chip, calibrated from its old
// 3825-3839 mV cap, predicts 4080-4095 mV. 4080 mV is the lowest measured-chip cap, so a charged
// cell on either reads 100 %. (Before the rework: 3820 mV, board 1's plateau under the 4.99M R13.)
const float MSV4_BATTERY_FULL_MV = 4080.0f;
// MSV3 (scale 2/3) probes with the 2026-09-14 VBAT_OV rework: nominal ceiling 3897 mV, but probe 4
// (the one with a panel) plateaus at p95 3866-3869 / max 3879 mV for days. The curve is scaled so
// that plateau is 100 %; the bottom of the curve is untouched so the low-battery flag still fires
// where it did.
const float MSV3_BATTERY_FULL_MV = 3870.0f;
// Probe 7 was NOT reworked (R11 5.62M / R14 4.42M, ceiling ~4.26 V) and floats near 4.2 V, so it
// keeps the plain curve. Mirrored in the phone page (history_values.js).
const uint8_t MSV3_UNREWORKED_SENSOR_ID = 7;

// 2026-07-28 raw-values rework: probes now send raw oscillator kHz, raw battery mV, and a
// raw charging flag instead of interpreting them on-device (see MSV2_Moisture_BLE_Sleep.ino
// and MSV2_RAW_PACKET_MIN_LEN in ProbePacket.h). All calibration - moisture inversion, the
// LiPo mV->percent curve, charge-current IR-drop compensation, and smoothing across wakes -
// lives here now instead, where it can be revised without reflashing a physically-installed
// probe, and the raw sensed values stay visible for debugging instead of only ever being
// seen through whatever transform happened to be baked into probe firmware at the time.

// Bench-observed raw range differs per hardware revision - roughly 10-90kHz on the original
// single-plate/100k probes, 220-360kHz on the reworked dual-plate/10k Scindapsus probe (see
// MSV2_Moisture_BLE_Sleep.ino's git history). Only sensor 1 (Scindapsus) has the rework as
// of this writing; add an entry here whenever another probe gets it too. PROVISIONAL, same
// as every other calibration constant in this project so far - bench-verified (touch/multi-
// finger contact as a moisture stimulus), not yet against real soil.
const uint16_t DEFAULT_MOISTURE_INVERT_CEILING = 200;
const uint16_t MOISTURE_INVERT_CEILING_BY_SENSOR[MAX_SENSOR_ID + 1] = {
    0,   // sensor 0 unused
    500, // sensor 1: Scindapsus, dual-plate/10k rework
    0,   // sensor 2: Alocasia, legacy pre-calibrated packet - never reaches this raw path
    3300, // sensor 3: AFE bench-test board (Capacitive Soil Moisture Sensor v1.2,
          // MSV2_Moisture_AFE_Test.ino) - raw is millivolts, not kHz. Provisional ceiling
          // (ESP32 ADC's practical max) - tighten once a real dry-air baseline is logged.
    0,    // sensor 4: MSV3 probe - FDC counts, calibrated by calibrateMsv3Moisture, not this path
    0,    // sensor 5: MSV3 probe - as sensor 4
    0,    // sensor 6: MSV3 probe - as sensor 4
    0,    // sensor 7: MSV3 probe - as sensor 4
    0,    // sensor 8: MSV3 probe - as sensor 4
    3300, // sensor 9: hybrid AFE rig - the same v1.2 front end as sensor 3 but with an MSV3 probe
          // end in place of the module's own pad (2026-09-14). Raw is millivolts on the identical
          // ESP32 ADC, so it takes sensor 3's ceiling: the two rigs are being compared directly,
          // and giving them different ceilings would bake a presentation difference into an A/B
          // whose entire point is that only the probe end differs. Without an entry here it would
          // fall through to DEFAULT_MOISTURE_INVERT_CEILING (200) and every reading would clamp.
};

// Map the useful MSV3 FDC window into uint16 without first compressing the absolute
// ~20-million-count reading. Bench/nail-polish tests show roughly 20M dry -> 19M wet:
// this mapping produces 40,000 -> 50,000, retaining 10,000 steps across that real 1M
// signal span. The observed ~3,000-count noise becomes ~30 derived steps (shown as is since
// the display filter was removed on 2026-12-11), while rawFdcCounts itself is preserved unchanged
// in /data, cloud snapshots, and Supabase history.
//
// The 24M reference and 100-count divisor cover raw inputs from 24M (derived 0) down to
// 17,446,500 (derived 65,535), comfortably enclosing the observed ~18-22M operating
// window. Out-of-window readings clamp instead of wrapping.
const uint32_t MSV3_FDC_MOISTURE_REFERENCE_COUNTS = 24000000UL;
const uint32_t MSV3_FDC_COUNTS_PER_MOISTURE_UNIT = 100UL;

// C17-free tanks run at much higher counts: Probe 8 measured ~39.4M dry and ~27M under a
// repeatable two-hand load. Map the FDC's useful connected-tank range into approximately the same
// uint16 presentation neighborhood as scale 2 while preserving a ~12,000-unit span for that test.
// Raw counts remain untouched in local/cloud history; this is only the receiver presentation
// transform. 80M also stays above the largest valid count expected from the configured 8.75MHz
// input band across the internal-reference tolerance, avoiding a dry-end clamp.
const uint32_t MSV3_CAPLESS_FDC_MOISTURE_REFERENCE_COUNTS = 80000000UL;
const uint32_t MSV3_CAPLESS_FDC_COUNTS_PER_MOISTURE_UNIT = 1000UL;

uint16_t calibrateMsv3Moisture(uint32_t rawFdcCounts)
{
  if (rawFdcCounts >= MSV3_FDC_MOISTURE_REFERENCE_COUNTS)
  {
    return 0;
  }
  uint32_t moisture = (MSV3_FDC_MOISTURE_REFERENCE_COUNTS - rawFdcCounts) /
      MSV3_FDC_COUNTS_PER_MOISTURE_UNIT;
  return moisture > 0xFFFF ? 0xFFFF : (uint16_t)moisture;
}

uint16_t calibrateMsv3CaplessMoisture(uint32_t rawFdcCounts)
{
  if (rawFdcCounts >= MSV3_CAPLESS_FDC_MOISTURE_REFERENCE_COUNTS)
  {
    return 0;
  }
  uint32_t moisture = (MSV3_CAPLESS_FDC_MOISTURE_REFERENCE_COUNTS - rawFdcCounts) /
      MSV3_CAPLESS_FDC_COUNTS_PER_MOISTURE_UNIT;
  return moisture > 0xFFFF ? 0xFFFF : (uint16_t)moisture;
}

// MSV4 measures soil RESISTANCE, which falls as the soil gets wetter and spans decades, so the
// presentation number is the log of how far below "open" it is:
//     moisture = 10000 * log10(400 kohm / Rsoil@25C)
// 0 with nothing conducting, about 30500 at 355 ohm, capped at 65535. Equal ratios of resistance
// are equal steps, and like every other scale this is only an ordering: the per-plant dry/wet
// bounds turn it into a percentage. The 25 C correction uses the blade-tip NTC when the probe
// sent a valid one and is skipped otherwise.
uint16_t calibrateMsv4Moisture(uint32_t rsoilDeciOhm, bool tipTempValid, int16_t tipTempQuarterC)
{
  if (rsoilDeciOhm < MSV4_RSOIL_DECIOHM_MIN || rsoilDeciOhm >= MSV4_RSOIL_DECIOHM_MAX)
  {
    return 0;
  }
  float rsoilDeci = (float)rsoilDeciOhm;
  if (tipTempValid)
  {
    float factor = 1.0f + MSV4_EC_TEMPCO_PER_C * ((float)tipTempQuarterC * 0.25f - MSV4_EC_REFERENCE_C);
    // -40 C would otherwise drive the linear correction through zero.
    if (factor < 0.25f) factor = 0.25f;
    rsoilDeci *= factor;
  }
  if (rsoilDeci >= (float)MSV4_RSOIL_DECIOHM_MAX)
  {
    return 0;
  }
  float moisture = MSV4_MOISTURE_UNITS_PER_DECADE * log10f((float)MSV4_RSOIL_DECIOHM_MAX / rsoilDeci);
  if (moisture <= 0.0f) return 0;
  return moisture >= 65535.0f ? 0xFFFF : (uint16_t)lroundf(moisture);
}

uint16_t moistureCeilingForSensor(uint8_t sensorId)
{
  if (sensorId <= MAX_SENSOR_ID && MOISTURE_INVERT_CEILING_BY_SENSOR[sensorId] != 0)
  {
    return MOISTURE_INVERT_CEILING_BY_SENSOR[sensorId];
  }
  return DEFAULT_MOISTURE_INVERT_CEILING;
}

// Raw oscillator frequency runs the "wrong" way for a value called moisture - drier soil
// oscillates faster - so invert here (ceiling - freq), same transform the probe itself used
// to apply before 2026-07-28, just centralized and per-sensor instead of baked into one
// probe's firmware. Clamped to 0 rather than underflowing if a raw reading ever exceeds its
// sensor's ceiling.
uint16_t calibrateRawMoisture(uint8_t sensorId, uint16_t rawKHz)
{
  uint16_t ceiling = moistureCeilingForSensor(sensorId);
  return rawKHz >= ceiling ? 0 : (ceiling - rawKHz);
}

// Generic 1S LiPo open-circuit-voltage -> percent curve (a commonly cited hobbyist
// reference shape, e.g. https://blog.ampow.com/lipo-voltage-chart/ - NOT derived from this
// specific 150mAh cell's own discharge data, just a far better-shaped approximation than a
// straight line). Real LiPo terminal voltage stays close to full for a large fraction of
// actual usable capacity, then falls off a cliff near empty - piecewise-linear interpolation
// between real reference points tracks that shape much better than any single-slope formula
// can, without needing a coulomb counter or dedicated fuel-gauge IC. Moved here verbatim
// from the probe as part of the 2026-07-28 raw-values rework - see that file's git history
// for the original derivation/revision notes (2026-07-24 divider cal, 2026-07-25 taper fix).
struct BatteryCurvePoint
{
  float mv;
  float percent;
};

const BatteryCurvePoint BATTERY_CURVE[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80},
    {3980, 75}, {3950, 70}, {3910, 65}, {3870, 60}, {3850, 55},
    {3840, 50}, {3820, 45}, {3800, 40}, {3790, 35}, {3770, 30},
    {3750, 25}, {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},
    {3270, 0},
};
const uint8_t BATTERY_CURVE_POINTS = sizeof(BATTERY_CURVE) / sizeof(BATTERY_CURVE[0]);

float interpolateBatteryPercent(float mvolts)
{
  if (mvolts >= BATTERY_CURVE[0].mv)
  {
    return BATTERY_CURVE[0].percent;
  }

  if (mvolts <= BATTERY_CURVE[BATTERY_CURVE_POINTS - 1].mv)
  {
    return BATTERY_CURVE[BATTERY_CURVE_POINTS - 1].percent;
  }

  for (uint8_t i = 0; i < BATTERY_CURVE_POINTS - 1; i++)
  {
    if (mvolts <= BATTERY_CURVE[i].mv && mvolts >= BATTERY_CURVE[i + 1].mv)
    {
      float span = BATTERY_CURVE[i].mv - BATTERY_CURVE[i + 1].mv;
      float frac = (mvolts - BATTERY_CURVE[i + 1].mv) / span;
      return BATTERY_CURVE[i + 1].percent + frac * (BATTERY_CURVE[i].percent - BATTERY_CURVE[i + 1].percent);
    }
  }

  return 0; // unreachable - the two bounds checks above cover the full range
}

// Use the measured cell voltage directly. The former global 400mV charging offset was
// inferred from one older probe and made a measured 3.74V MSV3 cell display as 1-3% while
// USB was connected. Charge-path voltage effects are hardware/current dependent and cannot
// be corrected by one cross-probe constant; preserve rawCharging as a diagnostic instead.
uint8_t batteryMvToPercent(float mvolts)
{
  return (uint8_t)(interpolateBatteryPercent(mvolts) + 0.5f);
}

// Per-sensor EMA smoothing state - was a single global on the probe (one probe, one
// battery); now one slot per sensor here, since a single receiver interprets every probe's
// raw readings. Smooths out per-sample ADC noise on the History chart's charging curve
// (0.2 factor, same as the moisture oscillator's own outlier handling). File-scope arrays
// zero-initialize, so smoothedBatteryReady[] starts all-false as intended.
float smoothedBatteryPercent[MAX_SENSOR_ID + 1];
bool smoothedBatteryReady[MAX_SENSOR_ID + 1];

// MSV4 only: the share of the cell's USABLE charge, i.e. the standard curve rescaled between the
// harvester's load cut-off and its charge limit. On the plain curve a full MSV4 cell reads about
// 62 % and an about-to-shut-down one about 1 %.
uint8_t msv4BatteryMvToPercent(float mvolts)
{
  const float empty = interpolateBatteryPercent(MSV4_BATTERY_EMPTY_MV);
  const float full = interpolateBatteryPercent(MSV4_BATTERY_FULL_MV);
  float percent = (interpolateBatteryPercent(mvolts) - empty) * 100.0f / (full - empty);
  if (percent < 0.0f) percent = 0.0f;
  if (percent > 100.0f) percent = 100.0f;
  return (uint8_t)(percent + 0.5f);
}

// MSV3 with the lowered harvester ceiling: the plain curve scaled so MSV3_BATTERY_FULL_MV is 100 %.
uint8_t msv3BatteryMvToPercent(float mvolts)
{
  float percent = interpolateBatteryPercent(mvolts) * 100.0f / interpolateBatteryPercent(MSV3_BATTERY_FULL_MV);
  if (percent > 100.0f) percent = 100.0f;
  return (uint8_t)(percent + 0.5f);
}

static uint8_t batteryMvToPercentFor(uint8_t sensorId, float rawMv, bool msv4, bool wideRaw)
{
  if (msv4) return msv4BatteryMvToPercent(rawMv);
  if (wideRaw && sensorId != MSV3_UNREWORKED_SENSOR_ID) return msv3BatteryMvToPercent(rawMv);
  return batteryMvToPercent(rawMv);
}

uint8_t calibrateRawBattery(uint8_t sensorId, float rawMv, bool msv4, bool wideRaw)
{
  if (sensorId > MAX_SENSOR_ID)
  {
    return batteryMvToPercentFor(sensorId, rawMv, msv4, wideRaw);
  }

  float raw = batteryMvToPercentFor(sensorId, rawMv, msv4, wideRaw);

  if (!smoothedBatteryReady[sensorId])
  {
    smoothedBatteryPercent[sensorId] = raw;
    smoothedBatteryReady[sensorId] = true;
  }
  else
  {
    smoothedBatteryPercent[sensorId] += 0.2f * (raw - smoothedBatteryPercent[sensorId]);
  }

  return (uint8_t)(smoothedBatteryPercent[sensorId] + 0.5f);
}
