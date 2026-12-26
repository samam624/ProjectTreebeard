// What the numbers in a History row mean. The hosted History page uses this file as it is.
// Battery voltage -> percent curve, ported verbatim from BATTERY_CURVE/batteryMvToPercent()
// in the receiver's src/ble/ReadingCalibration.h. Percentage uses measured voltage directly; charging
// remains visible as a diagnostic but does not apply a cross-probe voltage offset.
const BATTERY_CURVE = [
  { mv: 4200, pct: 100 }, { mv: 4150, pct: 95 }, { mv: 4110, pct: 90 }, { mv: 4080, pct: 85 }, { mv: 4020, pct: 80 },
  { mv: 3980, pct: 75 }, { mv: 3950, pct: 70 }, { mv: 3910, pct: 65 }, { mv: 3870, pct: 60 }, { mv: 3850, pct: 55 },
  { mv: 3840, pct: 50 }, { mv: 3820, pct: 45 }, { mv: 3800, pct: 40 }, { mv: 3790, pct: 35 }, { mv: 3770, pct: 30 },
  { mv: 3750, pct: 25 }, { mv: 3730, pct: 20 }, { mv: 3710, pct: 15 }, { mv: 3690, pct: 10 }, { mv: 3610, pct: 5 },
  { mv: 3270, pct: 0 },
];
function interpolateBatteryPercent(mv) {
  if (mv >= BATTERY_CURVE[0].mv) return BATTERY_CURVE[0].pct;
  const last = BATTERY_CURVE[BATTERY_CURVE.length - 1];
  if (mv <= last.mv) return last.pct;
  for (let i = 0; i < BATTERY_CURVE.length - 1; i++) {
    const a = BATTERY_CURVE[i], b = BATTERY_CURVE[i + 1];
    if (mv <= a.mv && mv >= b.mv) {
      const frac = (mv - b.mv) / (a.mv - b.mv);
      return b.pct + frac * (a.pct - b.pct);
    }
  }
  return 0;
}

function batteryMvToPercent(mv) {
  // A whole percent, as the firmware's uint8_t version returns.
  return Math.round(interpolateBatteryPercent(mv));
}

// ---- MSV4 (moisture_scale 4) ----
// Ports of the receiver's MSV4_* constants and msv4BatteryMvToPercent() /
// msv4CmDeciPf() / msv4CpDeciPf() / msv4FitRmsE4(). verify_msv4_packet_abi.mjs fails the
// build if these drift from the firmware.
const MSV4_MOISTURE_SCALE = 4;
const MSV4_RSOIL_DECIOHM_MAX = 4000000;
const MSV4_EC_TEMPCO_PER_C = 0.02;
const MSV4_EC_REFERENCE_C = 25;
const MSV4_BATTERY_EMPTY_MV = 3369;
const MSV4_BATTERY_FULL_MV = 4080;
const MSV3_BATTERY_FULL_MV = 3870;
const MSV3_UNREWORKED_SENSOR_ID = 7;

function isMsv4Row(row) {
  return row != null && Number(row.moisture_scale) === MSV4_MOISTURE_SCALE;
}

// MSV3 (scale 2/3) with the lowered harvester ceiling: the plain curve scaled so
// MSV3_BATTERY_FULL_MV is 100 %. Port of msv3BatteryMvToPercent() in the firmware.
function msv3BatteryMvToPercent(mv) {
  const percent = interpolateBatteryPercent(mv) * 100 / interpolateBatteryPercent(MSV3_BATTERY_FULL_MV);
  return Math.round(Math.min(100, percent));
}

// Share of the cell's usable charge: the standard curve rescaled between the harvester's
// load cut-off and its charge limit.
function msv4BatteryMvToPercent(mv) {
  const empty = interpolateBatteryPercent(MSV4_BATTERY_EMPTY_MV);
  const full = interpolateBatteryPercent(MSV4_BATTERY_FULL_MV);
  const percent = (interpolateBatteryPercent(mv) - empty) * 100 / (full - empty);
  return Math.round(Math.min(100, Math.max(0, percent)));
}

// bare_tank_fdc_counts on an MSV4 row: bits 0-15 Cm in 0.1 pF, bits 16-23 Cp in 0.1 pF,
// bits 24-31 fit RMS residual in 1e-4 of drive, bits 32-47 Cd in 0.01 pF (0 when the probe's firmware did not
// send it, before application 262152). Division, not bit operators: the word exceeds JavaScript's 32-bit range.
function msv4Diagnostics(row) {
  if (!isMsv4Row(row) || row.bare_tank_fdc_counts == null) return null;
  const word = Number(row.bare_tank_fdc_counts);
  if (!Number.isInteger(word) || word < 0 || word > 0xFFFFFFFFFFFF) return null;
  const cdCentiPf = Math.floor(word / 4294967296) % 65536;
  return { cmPf: (word % 65536) / 10, cdPf: cdCentiPf ? cdCentiPf / 100 : null };
}

// True when the probe reported its ceiling: nothing was conducting between the plates
// (blade in air, or no soil contact). That is a state, not a 400 kohm measurement.
function msv4IsOpen(row) {
  return isMsv4Row(row) && Number(row.raw_fdc_counts) >= MSV4_RSOIL_DECIOHM_MAX;
}

// Soil resistance in ohms as the probe sent it, or null when the row is not a valid MSV4
// reading. The saturated value is returned as-is: it means nothing was conducting.
function msv4RsoilOhm(row) {
  if (!isMsv4Row(row) || row.raw_fdc_counts == null) return null;
  const deci = Number(row.raw_fdc_counts);
  return Number.isInteger(deci) && deci > 0 && deci <= MSV4_RSOIL_DECIOHM_MAX ? deci / 10 : null;
}

// nRF52840 die temperature in C. On an MSV4 row raw_moisture_khz holds it in quarter-degrees;
// rows from probe application 262148 have none.
function msv4DieTempC(row) {
  if (!isMsv4Row(row) || row.raw_moisture_khz == null) return null;
  const quarterC = Number(row.raw_moisture_khz);
  return Number.isInteger(quarterC) && quarterC >= -160 && quarterC <= 340 ? quarterC / 4 : null;
}

// The same correction calibrateMsv4Moisture() applies. Null when the reading is saturated
// (there is no resistance to correct) or the row carries no tip temperature.
function msv4Rsoil25Ohm(row) {
  const rsoil = msv4RsoilOhm(row);
  if (rsoil == null || rsoil * 10 >= MSV4_RSOIL_DECIOHM_MAX || row.board_temp_quarter_c == null) return null;
  const factor = Math.max(0.25, 1 + MSV4_EC_TEMPCO_PER_C * (row.board_temp_quarter_c / 4 - MSV4_EC_REFERENCE_C));
  return rsoil * factor;
}

// Battery percent, one point per reading, from that reading's own voltage. 2026-12-24 (maintainer: "remove the
// smoothed curves in the history tab"): nothing in History is averaged across readings. Rows with no stored voltage
// (before migration 032, or a probe on the old packet format) show the percent the receiver stored.
function batteryPercentSeries(rows) {
  return rows.flatMap((row) => {
    if (row.rawBatteryMv == null || row.rawCharging == null) {
      return row.batteryPercent == null ? [] : [{ t: row.t, v: row.batteryPercent }];
    }
    return [{ t: row.t, v: row.msv4 ? msv4BatteryMvToPercent(row.rawBatteryMv)
      : row.msv3Ceiling ? msv3BatteryMvToPercent(row.rawBatteryMv)
      : batteryMvToPercent(row.rawBatteryMv) }];
  });
}

// Exact stored ADC values for charger/harvester diagnostics. Deliberately no
// voltage-to-percent conversion: each point must remain the millivolts the probe reported.
function rawBatteryMillivoltSeries(rows) {
  return rows.flatMap((row) => {
    const mv = Number(row.rawBatteryMv);
    return row.rawBatteryMv != null && Number.isInteger(mv) && mv >= 0 && mv <= 0xffff
      ? [{ t: row.t, v: mv }]
      : [];
  });
}
