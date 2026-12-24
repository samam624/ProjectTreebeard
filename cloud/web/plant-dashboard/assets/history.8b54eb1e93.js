// History page of the hosted Display Center app (cloud/web/plant-dashboard/history.html).
//
// The History tab itself is NOT written here. cloud/scripts/build_dashboard_history.mjs copies it,
// markup, styles and script, out of the receiver's own page
// (DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/MobileAppPage.h) and inserts the script at
// the @@RECEIVER_HISTORY@@ line below, so the phone app and the receiver can never draw a chart
// differently. Change a chart in MobileAppPage.h, then re-run the generator.
//
// This file supplies the seven names that code takes from the rest of the receiver page:
//   $, escapeHtml          - DOM helpers
//   SHARE_API_BASE          - the same plant-dashboard edge function
//   claimInfo.receiverId    - which receiver's history to read
//   config, readings        - card names and reminder settings, and which probes report,
//                             from the household's latest cloud snapshot instead of /ui and /data
//   getOrMintShareToken()   - the household share token the Plants page saved when it connected
//                             (the receiver mints its own from its claim code; this page has none)

const SHARE_API_BASE = "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/plant-dashboard";
// Same storage as the Plants page (assets/app.vNN.js), so connecting there is enough.
const HOUSEHOLD_TOKEN_KEY = "msv2.householdShareToken";
const HOUSEHOLD_TOKEN_COOKIE = "msv2_share_token";
const HISTORY_RECEIVER_KEY = "msv2.historyReceiverId";

const $ = (id) => document.getElementById(id);
function escapeHtml(value) {
  return String(value ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#39;");
}

let config = null;
let readings = {};
let claimInfo = null;
let householdSnapshots = [];

function householdToken() {
  let token = "";
  try { token = localStorage.getItem(HOUSEHOLD_TOKEN_KEY) || ""; } catch (err) { /* private browsing */ }
  if (token) return token;
  const prefix = encodeURIComponent(HOUSEHOLD_TOKEN_COOKIE) + "=";
  for (const part of document.cookie.split(";")) {
    const value = part.trim();
    if (value.startsWith(prefix)) return decodeURIComponent(value.slice(prefix.length));
  }
  return "";
}

// loadHistory() calls this with forceRefresh after a 401. This page cannot mint a new token (it
// holds no claim code), so a refused token sends the user back to Plants to reconnect.
async function getOrMintShareToken(forceRefresh = false) {
  const token = householdToken();
  if (!token || forceRefresh) {
    throw new Error("the household link was refused. Open Plants and connect again with the receiver QR code.");
  }
  return token;
}

// ---- BEGIN copied from MobileAppPage.h by cloud/scripts/build_dashboard_history.mjs (edit it there) ----
    function niceHistoryStep(rough) {
      const mag = Math.pow(10, Math.floor(Math.log10(rough)));
      const norm = rough / mag;
      const step = norm < 1.5 ? 1 : norm < 3 ? 2 : norm < 7 ? 5 : 10;
      return step * mag;
    }

    function formatHistoryValue(v, unit) {
      if (v == null) return "--";
      const rounded = Math.round(v * 10) / 10;
      return unit === "%" ? rounded.toFixed(0) + "%" : rounded.toLocaleString() + " " + unit;
    }

    const ONE_DAY_MS = 24 * 60 * 60 * 1000;

    // Time-only x-axis labels ("6:11 PM") are fine for the 6h/24h ranges but meaningless
    // once a range spans multiple days - the same time-of-day appears many times with no
    // way to tell which day it was. Add date context once the visible window is wide enough
    // that it matters, and drop to date-only once time-of-day precision isn't useful anymore.
    function formatHistoryTick(t, spanMs) {
      const date = new Date(t);
      if (spanMs > 10 * ONE_DAY_MS) {
        return date.toLocaleDateString([], { month: "numeric", day: "numeric" });
      }
      if (spanMs > 1.5 * ONE_DAY_MS) {
        return (
          date.toLocaleDateString([], { weekday: "short" }) +
          " " +
          date.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" })
        );
      }
      return date.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
    }

    // Battery History defaults to the familiar derived percentage, but MSV3 rows retain the
    // probe's direct ADC millivolts too. Remember the choice so repeated charger checks open in the same unit.
    const BATTERY_HISTORY_UNIT_STORAGE_KEY = "msv2.historyBatteryUnit.v1";
    let batteryHistoryUnit = "percent";
    try {
      if (localStorage.getItem(BATTERY_HISTORY_UNIT_STORAGE_KEY) === "mv") batteryHistoryUnit = "mv";
    } catch (err) { /* private-browsing etc - fine to keep the percent default */ }

    function setBatteryHistoryUnit(unit) {
      if (unit !== "percent" && unit !== "mv") return;
      batteryHistoryUnit = unit;
      try { localStorage.setItem(BATTERY_HISTORY_UNIT_STORAGE_KEY, unit); } catch (err) { /* persistence is optional */ }
      renderHistoryFromCache();
    }

    function hasRawBatteryMillivolts() {
      return lastHistoryRows.some((row) => {
        const mv = Number(row.raw_battery_mv);
        return row.raw_battery_mv != null && Number.isInteger(mv) && mv >= 0 && mv <= 0xffff;
      });
    }

    function writeBatteryHistoryUnitButtons(rawMvAvailable = hasRawBatteryMillivolts()) {
      // Older MSV2 history has percentage only. Preserve an mV preference while temporarily
      // viewing one of those probes, but render percentage and disable the unavailable choice.
      const effectiveUnit = batteryHistoryUnit === "mv" && rawMvAvailable ? "mv" : "percent";
      const percentButton = $("historyBatteryPercentButton");
      const mvButton = $("historyBatteryMvButton");
      percentButton.classList.toggle("active", effectiveUnit === "percent");
      percentButton.setAttribute("aria-pressed", String(effectiveUnit === "percent"));
      mvButton.classList.toggle("active", effectiveUnit === "mv");
      mvButton.setAttribute("aria-pressed", String(effectiveUnit === "mv"));
      mvButton.disabled = !rawMvAvailable;
      mvButton.title = rawMvAvailable ? "Show direct probe ADC millivolts" : "Raw millivolts are unavailable for this history";
      return effectiveUnit;
    }

    // Battery voltage -> percent curve, ported verbatim from BATTERY_CURVE/batteryMvToPercent()
    // in Treebeard_ESP32_Display_Runtime.ino. Percentage uses measured voltage directly; charging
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
    // bits 24-31 fit RMS residual in 1e-4 of drive, bits 32-47 Cd in 0.01 pF. Cp and Cd are each
    // 0 when the probe's firmware did not send them (Cp until application 262150, Cd from 262152).
    // Division, not bit operators: the word exceeds JavaScript's 32-bit signed range.
    function msv4Diagnostics(row) {
      if (!isMsv4Row(row) || row.bare_tank_fdc_counts == null) return null;
      const word = Number(row.bare_tank_fdc_counts);
      if (!Number.isInteger(word) || word < 0 || word > 0xFFFFFFFFFFFF) return null;
      const cpDeciPf = Math.floor(word / 65536) % 256;
      const cdCentiPf = Math.floor(word / 4294967296) % 65536;
      return {
        cmPf: (word % 65536) / 10,
        cpPf: cpDeciPf ? cpDeciPf / 10 : null,
        residualPercent: (Math.floor(word / 16777216) % 256) / 100,
        cdPf: cdCentiPf ? cdCentiPf / 100 : null,
      };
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

    // EXPERIMENTAL moisture reading (2026-10-10): the capacitance the soil couples to the blade,
    // Cm + Cd minus the same probe's Cd in air, in pF. Zero in air. Unlike the moisture number it
    // is not made from the soil's resistance, which follows temperature. Not yet tested against
    // a watering: MSV4/docs/MSV4_EXPERIMENTAL_MOISTURE_2026-10-10.md.
    // Cd is the node capacitance minus the Cp that boot runs on, so an air value belongs to one
    // boot of one probe, and every boot gets its own entry: a reading from a boot with no entry
    // gets no value. The same table is AIR_BASELINES in
    // MSV4/scripts/msv4_experimental_moisture.py; verify_msv4_history_decode.mjs compares them.
    const MSV4_AIR_BASELINES = [
      { sensor: 10, boot: "2026-10-08T21:47:10-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-08T22:07:55-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T11:52:48-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T13:03:43-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T20:39:37-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 11, boot: "2026-10-13T22:47:17-07:00", cdAirPf: 13.52, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-14T11:38:16-07:00", cdAirPf: 13.52, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-14T23:28:49-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-15T17:35:51-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-15T20:16:38-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      // Board 5 at the final R15 5.6 kohm, a 10-minute build (one wake per reading); Cp not read.
      { sensor: 14, boot: "2026-12-04T15:06:51-08:00", cdAirPf: 23.97, cpPf: null, rsOhm: 5600, wakePeriodMs: 600000 },
      // Boards 1-3, sealed, at 5.6 kohm on the 10-minute build: overnight in air on the desk, 2026-12-12/13.
      { sensor: 10, boot: "2026-12-12T22:20:04-08:00", cdAirPf: 15.20, cpPf: 8.99, rsOhm: 5600, wakePeriodMs: 600000 },
      { sensor: 11, boot: "2026-12-12T21:40:41-08:00", cdAirPf: 15.13, cpPf: 8.92, rsOhm: 5600, wakePeriodMs: 600000 },
      { sensor: 12, boot: "2026-12-12T22:04:31-08:00", cdAirPf: 15.22, cpPf: 8.86, rsOhm: 5600, wakePeriodMs: 600000 },
    ];
    // rsOhm is R15 for that boot: board 1's 1 kohm and board 2's 3.3 kohm periods; every board has
    // had 5.6 kohm since 2026-11-21 (the final configuration), MSV4_FITTED_RS_OHM below.
    // Which boot a reading belongs to comes from the reading: the probe counts one wake a minute
    // from 1 at boot, so its boot began (wake - 1) minutes earlier. An entry is that boot's when
    // it starts within two minutes of that, plus 0.2 % of the time since (the probe's clock is
    // an RC oscillator).
    const MSV4_WAKE_PERIOD_MS = 60000;
    const MSV4_BOOT_MATCH_MS = 120000;
    const MSV4_BOOT_MATCH_PER_UPTIME = 0.002;

    // The entry for the boot this row was taken on, or null.
    function msv4BootEntry(row, sensor) {
      const wake = Number(row?.wake);
      if (row == null || row.received_at == null || !Number.isInteger(wake) || wake < 1) return null;
      const receivedMs = new Date(row.received_at).getTime();
      let baseline = null;
      let nearestMs = Infinity;
      for (const entry of MSV4_AIR_BASELINES) {
        // A 10-minute build counts one wake per reading, so its boot lies further back.
        const uptimeMs = (wake - 1) * (entry.wakePeriodMs ?? MSV4_WAKE_PERIOD_MS);
        const slackMs = MSV4_BOOT_MATCH_MS + MSV4_BOOT_MATCH_PER_UPTIME * uptimeMs;
        const offMs = Math.abs(Date.parse(entry.boot) - (receivedMs - uptimeMs));
        if (entry.sensor === Number(sensor) && offMs <= slackMs && offMs < nearestMs) {
          baseline = entry;
          nearestMs = offMs;
        }
      }
      return baseline;
    }

    function msv4SoilCoupledPf(row, sensor) {
      const fitted = msv4Diagnostics(row);
      const baseline = msv4BootEntry(row, sensor);
      if (fitted == null || fitted.cdPf == null || baseline == null) return null;
      // An open reading has no Cm. Negative values are kept: below the air value is information.
      const cmPf = msv4IsOpen(row) ? 0 : fitted.cmPf;
      return Math.round((cmPf + fitted.cdPf - baseline.cdAirPf) * 100) / 100;
    }

    // The fit residual as a share of what the electrodes add to the sweep (2026-10-10). The
    // probe sends its residual as a share of the DRIVE; a wetter medium loads the node harder, so
    // the response being fitted is larger and the same proportional misfit is a larger number.
    // This divides by the size of that response: the rms, over the sweep's eight frequencies, of
    // the fitted transfer minus the transfer with the electrodes switched out (Cp alone).
    // Rs is the boot's R15 (the probe sketch's SPEC_RS, default MSV4_FITTED_RS_OHM); the clock and
    // divisors are its FE_CLOCK_HZ and SPEC_N; relative_residual_percent() in
    // MSV4/scripts/msv4_experimental_moisture.py is the same sum.
    const MSV4_FITTED_RS_OHM = 5600;
    const MSV4_SWEEP_CLOCK_HZ = 16000000;
    const MSV4_SWEEP_DIVISORS = [64, 48, 32, 24, 16, 12, 8, 6];
    // Of the drive: below this the electrodes add nothing to take a share of.
    const MSV4_SIGNAL_FLOOR = 0.001;

    function msv4RelativeResidualPercent(row, sensor) {
      const fitted = msv4Diagnostics(row);
      const baseline = msv4BootEntry(row, sensor);
      if (fitted == null || fitted.cdPf == null || baseline == null || baseline.cpPf == null) return null;
      const rsoil = msv4IsOpen(row) ? null : msv4RsoilOhm(row);
      const rs = baseline.rsOhm ?? MSV4_FITTED_RS_OHM;
      const cpF = baseline.cpPf * 1e-12;
      let total = 0;
      for (const divisor of MSV4_SWEEP_DIVISORS) {
        const w = 2 * Math.PI * MSV4_SWEEP_CLOCK_HZ / divisor;
        let g = 0;
        let b = w * (fitted.cdPf * 1e-12 + cpF);
        if (rsoil != null && fitted.cmPf > 0) {
          const x = 1 / (w * fitted.cmPf * 1e-12);   // the branch is rsoil - jx
          g = rsoil / (rsoil * rsoil + x * x);
          b += x / (rsoil * rsoil + x * x);
        }
        // H = 1 / (dr + j di), with the electrodes; 1 / (1 + j d0) without.
        const dr = 1 + rs * g;
        const di = rs * b;
        const d0 = rs * w * cpF;
        const m = dr * dr + di * di;
        const m0 = 1 + d0 * d0;
        const re = dr / m - 1 / m0;
        const im = -di / m + d0 / m0;
        total += re * re + im * im;
      }
      const signal = Math.sqrt(total / MSV4_SWEEP_DIVISORS.length);
      return signal > MSV4_SIGNAL_FLOOR ? Math.round(fitted.residualPercent / signal * 100) / 100 : null;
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

    // Rows from the most recent loadHistory() fetch, cached so the battery %/mV switch redraws with no refetch.
    let lastHistoryRows = [];
    // The probe those rows belong to. The selector can already show another one while its rows
    // are still loading, and the experimental MSV4 reading needs the probe's own air value.
    let lastHistorySensor = null;
    // 2026-12-24 (maintainer: "the x axis does not line up on all the plots"): the one time axis every History chart
    // draws on, so the same moment sits at the same place on all of them. loadHistoryInner() sets it with the rows.
    // Never give a chart its own range: before this, two charts used the selected range and the rest their own data.
    let historyTimeRange = null;
    let dryingCache = null;

    // 2026-12-24 (maintainer: "the plots are showing the old waterings system and not the new simple 10% one"): the
    // percent of water left at which this probe's card shows WATER NOW, or null when the card is on a watering timer.
    // It comes from the card's own setting, as the firmware reads it (cacheTemperatureCompensationModes(): the first
    // card that sets one wins; blank = WaterLeft.h DEFAULT_LINE), never from the probe's live reading: after a receiver
    // restart there is none for up to 10 minutes, and the charts then drew the retired drying-speed rule's 25% lines.
    const DEFAULT_REMINDER_LINE = 10;
    function reminderLineFor(sensor) {
      const cards = (config?.cards || []).filter(c => Number(c.sensor) === Number(sensor));
      const firstSet = (key) => cards.map(c => Number(c.moisture?.[key])).find(v => v > 0);
      if (firstSet("waterDays")) return null;
      const line = firstSet("waterLine");
      return line ? Math.round(Math.max(5, Math.min(60, line))) : DEFAULT_REMINDER_LINE;
    }

    const WATER_LEFT_STEP_TEXT = {
      wetter: "wetter soil (a watering)",
      depth: "blade depth changed (taken out)",
      contact: "blade contact disturbed (taken out)",
    };

    function renderWaterLeftHistory(series, isMsv4, from, until, markers) {
      $("historyWaterLeftSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until);
      const line = reminderLineFor(lastHistorySensor);
      $("historyReminderHelp").textContent = line == null
        ? "This plant is on a watering timer. Its reminder counts days since watering, not water left."
        : "The receiver reminds you at " + line + "% water left or less. The reminder stays on until watering. The history estimate can differ slightly because it uses uploaded readings.";
      const detail = (p) => (p.steps || []).map(k => "step: " + (WATER_LEFT_STEP_TEXT[k] || k)).join(" · ");
      renderHistoryChart("historyWaterLeftChart", "historyWaterLeftTooltip", "historyWaterLeftLatest", points, "#257de0", "%", {
        maxGapMs: 3600000, detail, markers, unclamped: true, dayTicks: true,
        refLines: line == null ? [] : [{ v: line, label: "Reminder " + line + "%" }],
        emptyText: series == null ? "Water-left history unavailable." : "No estimate yet. A new probe needs at least 12 hours in soil.",
      });
    }

    // The fall between two 24 h medians of soil C over the fastest such fall this cycle (slope.ts slopeHourly ratio).
    // Informational since 2026-12-24: the reminder is the water-left line above, so this chart has no threshold and no
    // WATER NOW marks. The cloud still sends the retired drying-speed rule's state and line per point; do not draw them.
    function renderDryingHistory(series, isMsv4, from, until, markers) {
      $("historyDryingSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until && p.ratio != null)
        .map(p => ({ ...p, v: 100 * p.ratio }));
      const detail = (p) => [
        p.left == null ? null : "water left " + Math.round(p.left) + " %",
        "Drying speed is informational",
      ].filter(Boolean).join(" · ");
      // 2026-12-17 (maintainer): the break after each watering is the settling period. The rule has no drying speed
      // until it has two days to compare: its first point is 48 h after the watering (drying-history.ts). Shade
      // each cycle mark up to its first plotted point, or 48 h, whichever comes first.
      const settleMs = 48 * 3600000;
      const marks = (markers || []).slice().sort((a, b) => a.t - b.t);
      const bands = marks.map((m, k) => {
        const next = k + 1 < marks.length ? marks[k + 1].t : Infinity;
        const first = points.find(p => p.t > m.t && p.t < next);
        return { from: m.t, to: Math.min(first ? first.t : m.t + settleMs, next, until), label: "learning" };
      }).filter(b => b.to > b.from);
      const lastMark = marks.length ? marks[marks.length - 1] : null;
      const settlingNow = lastMark && !points.some(p => p.t > lastMark.t) && until - lastMark.t < settleMs;
      const settleEnd = settlingNow ? new Date(lastMark.t + settleMs).toLocaleString([], {
        weekday: "short", hour: "numeric", minute: "2-digit" }) : "";
      renderHistoryChart("historyDryingChart", "historyDryingTooltip", "historyDryingLatest", points, "#a78bfa", "%", {
        maxGapMs: 3600000, detail, markers, unclamped: true, bands,
        emptyText: series == null ? "Drying-speed history unavailable."
          : settlingNow ? "Learning how fast the soil dries."
          : "No speed recorded here. The first takes about 2 days after a watering.",
      });
      $("historyDryingSignal").textContent = settlingNow
        ? "Drying speed expected " + settleEnd + "."
        : points.length ? detail(points[points.length - 1]) : "";
    }

    // FDC2214 DATA is proportional to 1/sqrt(L*C)/fref. Connected and bare readings in one
    // packet use the same FDC, reference clock, inductor and close-in-time thermal state, so
    // (Dbare/Dconnected)^2 estimates Cconnected/Cbare. Subtracting one reports the connected
    // electrode/soil contribution relative to the bare tank. Keeping this dimensionless avoids
    // a window-dependent baseline and preserves the exact sign: larger means more capacitance
    // and therefore wetter. This is reference normalization, not calibrated soil-water percent.
    function msv3ReferenceExcessPercent(row) {
      if (!row) return null;
      // An MSV4 row (moisture_scale 4) holds a resistance and a packed diagnostics word in these
      // two columns. Written out rather than calling isMsv4Row(): this function is evaluated on
      // its own by verify_msv3_reference_compensation.mjs and must not need the rest of the page.
      if (Number(row.moisture_scale) === 4) return null;
      const connected = Number(row.raw_fdc_counts);
      const bare = Number(row.bare_tank_fdc_counts);
      const maxFdcCount = 0x0FFFFFFF;
      if (!Number.isInteger(connected) || connected <= 0 || connected > maxFdcCount) return null;
      if (!Number.isInteger(bare) || bare <= 0 || bare > maxFdcCount) return null;
      const ratio = bare / connected;
      const excessPercent = (ratio * ratio - 1) * 100;
      return Number.isFinite(excessPercent) ? excessPercent : null;
    }

    function msv3TemperatureCompensatedExcessPercent(row) {
      if (!row || row.temperature_compensated_log_ratio_ppm == null) return null;
      const ppm = Number(row.temperature_compensated_log_ratio_ppm);
      if (!Number.isInteger(ppm) || ppm < 0 || ppm > 655340) return null;
      const excessPercent = Math.expm1(ppm / 1000000) * 100;
      return Number.isFinite(excessPercent) ? excessPercent : null;
    }

    const TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION = 0.03;
    const TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION = 0.0035;

    // The probe's wake counter is 3 bytes on the wire (see the sketch's advertising layout), so
    // it wraps at 2^24. At the ~70 s advertise cadence that is roughly 37 years away, but the
    // wrap still has to be distinguished from a restart or the chart would split once, wrongly,
    // at a moment nobody would ever debug.
    const WAKE_COUNTER_MODULUS = 16777216;

    // Are these two history rows CONSECUTIVE probe wakes?
    //
    // This question is the whole fix. The receiver detects an epoch boundary by comparing each
    // observation against the one immediately before it, using per-sample thresholds (3% of the
    // connected count, 0.35% of the bare reference). The client used to apply those same
    // per-sample thresholds to whatever rows it happened to be holding -- and for any range long
    // enough to engage server-side sampling, those rows are K observations apart.
    //
    // Measured with an oracle running both algorithms over the same 600-wake trace, with an
    // ordinary gradual watering at 0.8% per wake (below this repo's own measured per-watering
    // step, and far below the 3% threshold, so the receiver correctly saw ONE epoch):
    //     sampleEvery=1  -> client agreed, 600 of 600 points plotted
    //     sampleEvery=5  -> false split, 1 of 120 points plotted
    //     sampleEvery=10 -> false split, 1 of 60 points plotted
    // Because the loop below keeps only the LAST boundary and slices from it, a single spurious
    // step anywhere near the end of the window collapses the entire chart to a handful of points.
    // That is a real, intermittent, range-dependent disappearance of the compensated chart.
    //
    // Gating on sampleEvery === 1 would not be enough: an unsampled window can still be missing
    // rows (an upload gap, a dropped advertisement, a row whose compensated value was invalid).
    // Adjacency has to be PROVEN, and `wake` proves it -- the same counter the receiver itself
    // uses. Modular arithmetic so a wrap reads as adjacent rather than as a 16-million-wake gap.
    function consecutiveWakes(previous, current) {
      const a = Number(previous?.wake);
      const b = Number(current?.wake);
      if (!Number.isFinite(a) || !Number.isFinite(b)) return false;
      return ((b - a) % WAKE_COUNTER_MODULUS + WAKE_COUNTER_MODULUS) % WAKE_COUNTER_MODULUS === 1;
    }

    // The receiver resets its compensation epoch on `wake < previous.wake` -- a probe restart,
    // which re-seeds gainPerC, referenceTempC and the slow moisture baseline from defaults. That
    // happens on every OTA, every watchdog reset, and every boot-guard DFU escape, and the client
    // never used to notice: the counts either side of a restart are nearly identical (same soil,
    // same electrode), so both step tests pass and two different models were charted as one epoch.
    // Mirrors the receiver EXACTLY -- `wake < previous.wake`, with no special case for the 2^24
    // counter wrap. The receiver has no wrap exclusion either, so at a wrap it does reset the
    // compensation epoch; excluding the wrap here to be "more correct" would make the chart
    // disagree with the model that actually produced the numbers. Equivalence with the receiver
    // is the property worth having, and a spurious epoch reset ~37 years in is harmless anyway.
    function probeRestarted(previous, current) {
      const a = Number(previous?.wake);
      const b = Number(current?.wake);
      if (!Number.isFinite(a) || !Number.isFinite(b)) return false;
      return b < a;
    }

    function latestTemperatureCompensationEpochRows(rows) {
      const candidates = rows.filter((row) =>
        msv3TemperatureCompensatedExcessPercent(row) != null);
      let epochStart = 0;
      for (let index = 1; index < candidates.length; index++) {
        const previous = candidates[index - 1];
        const current = candidates[index];
        const versionChanged = Number(previous.temperature_compensation_model_version) !==
          Number(current.temperature_compensation_model_version);

        // Only meaningful between consecutive wakes; see consecutiveWakes() above.
        let steppedApart = false;
        if (consecutiveWakes(previous, current)) {
          const connectedStep = Number(previous.raw_fdc_counts) > 0 && Number(current.raw_fdc_counts) > 0
            ? Math.abs(Number(current.raw_fdc_counts) / Number(previous.raw_fdc_counts) - 1)
            : 0;
          const bareStep = Number(previous.bare_tank_fdc_counts) > 0 && Number(current.bare_tank_fdc_counts) > 0
            ? Math.abs(Number(current.bare_tank_fdc_counts) / Number(previous.bare_tank_fdc_counts) - 1)
            : 0;
          steppedApart =
            connectedStep > TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION ||
            bareStep > TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION;
        }

        if (versionChanged || steppedApart || probeRestarted(previous, current)) {
          epochStart = index;
        }
      }
      return candidates.slice(epochStart);
    }

    // 2026-12-15: the History groups (Metrics / Raw signals / Device). A group with no visible chart for this probe
    // is hidden; each group's open/closed state is remembered in this browser.
    const HISTORY_GROUPS = ["historyGroupMetrics", "historyGroupRaw", "historyGroupDevice"];
    function updateHistoryGroups() {
      for (const id of HISTORY_GROUPS) {
        const group = $(id);
        if (!group) continue;
        const shown = [...group.querySelectorAll(":scope > section.chart-card")].some((sec) => !sec.classList.contains("hidden"));
        group.classList.toggle("hidden", !shown);
      }
    }
    for (const id of HISTORY_GROUPS) {
      const group = $(id);
      if (!group) continue;
      const saved = localStorage.getItem("historyGroupOpen:" + id);
      if (saved !== null) group.open = saved === "1";
      group.addEventListener("toggle", () => localStorage.setItem("historyGroupOpen:" + id, group.open ? "1" : "0"));
    }
    // Every chart shows or hides itself by its "hidden" class, from many places; watch for that instead of calling
    // updateHistoryGroups() from each. A toggle that changes nothing writes no attribute, so this cannot loop.
    new MutationObserver(updateHistoryGroups).observe($("historyView"), { subtree: true, attributes: true, attributeFilter: ["class"] });
    updateHistoryGroups();

    function renderHistoryFromCache() {
      const moisturePoints = lastHistoryRows
        .filter((r) => r.moisture != null)
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.moisture }));

      const batteryRows = lastHistoryRows.map((r) => ({
        t: new Date(r.received_at).getTime(),
        rawBatteryMv: r.raw_battery_mv,
        rawCharging: r.raw_charging,
        batteryPercent: r.battery_percent,
        msv4: isMsv4Row(r),
        msv3Ceiling: (Number(r.moisture_scale) === 2 || Number(r.moisture_scale) === 3) &&
          Number($("historySensorSelect").value) !== MSV3_UNREWORKED_SENSOR_ID,
      }));
      const batteryPercentPoints = batteryPercentSeries(batteryRows);
      const batteryMillivoltPoints = rawBatteryMillivoltSeries(batteryRows);
      const effectiveBatteryUnit = writeBatteryHistoryUnitButtons(batteryMillivoltPoints.length > 0);
      const batteryPoints = effectiveBatteryUnit === "mv" ? batteryMillivoltPoints : batteryPercentPoints;

      renderHistoryChart("historyMoistureChart", "historyMoistureTooltip", "historyMoistureLatest", moisturePoints, "#3987e5", "");
      renderHistoryChart(
        "historyBatteryChart",
        "historyBatteryTooltip",
        "historyBatteryLatest",
        batteryPoints,
        "#199e70",
        effectiveBatteryUnit === "mv" ? "mV" : "%",
      );

      // board_temp_quarter_c is nullable (MSV3-only, quarter-degree C) - only show the card
      // once the selected probe actually has at least one reading, so every MSV2 probe and
      // any MSV3 probe still on pre-diagnostics firmware doesn't get a permanent empty chart.
      const tempPoints = lastHistoryRows
        .filter((r) => r.board_temp_quarter_c != null)
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.board_temp_quarter_c / 4 }));
      $("historyTempSection").classList.toggle("hidden", tempPoints.length === 0);
      // The same column is the nRF die on MSV3 and the blade-tip NTC on MSV4.
      const historyIsMsv4 = lastHistoryRows.some(isMsv4Row);
      $("historyTempTitle").textContent = historyIsMsv4
        ? "Blade-tip thermistor temperature (in the soil)"
        : "Board (die) temperature";
      if (tempPoints.length) {
        renderHistoryChart("historyTempChart", "historyTempTooltip", "historyTempLatest", tempPoints, "#e5723f", "°C");
      }

      const rawFdcPoints = lastHistoryRows
        .filter((r) => r.raw_fdc_counts != null && !isMsv4Row(r))
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.raw_fdc_counts }));
      $("historyRawFdcSection").classList.toggle("hidden", rawFdcPoints.length === 0);
      if (rawFdcPoints.length) {
        renderHistoryChart("historyRawFdcChart", "historyRawFdcTooltip", "historyRawFdcLatest", rawFdcPoints, "#9b6bd6", "");
      }

      // One card per MSV4 quantity, each built from whole rows so nothing is paired across rows.
      const historySeries = (valueOf) => lastHistoryRows
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: valueOf(r) }))
        .filter((point) => point.v != null && Number.isFinite(point.v));
      const renderOptionalHistoryCard = (name, points, color, unit) => {
        $(`history${name}Section`).classList.toggle("hidden", points.length === 0);
        if (points.length) {
          renderHistoryChart(`history${name}Chart`, `history${name}Tooltip`, `history${name}Latest`, points, color, unit);
        }
      };
      renderOptionalHistoryCard(
        "Msv4Coupled", historySeries((r) => msv4SoilCoupledPf(r, lastHistorySensor)), "#d95926", "pF");
      renderOptionalHistoryCard("Msv4DieTemp", historySeries(msv4DieTempC), "#e0a23f", "°C");
      renderOptionalHistoryCard("Msv4Cd", historySeries((r) => msv4Diagnostics(r)?.cdPf), "#5fb878", "pF");
      // Resistance and Cm exist only while something conducts. An open reading keeps the card on
      // screen and says so, instead of drawing the ceiling as if it had been measured.
      const msv4Rows = lastHistoryRows.filter(isMsv4Row);
      const latestMsv4Row = msv4Rows[msv4Rows.length - 1];
      const rsoilPoints = historySeries((r) => (msv4IsOpen(r) ? null : msv4RsoilOhm(r)));
      $("historyMsv4RsoilSection").classList.toggle("hidden", msv4Rows.length === 0);
      if (msv4Rows.length) {
        renderHistoryChart(
          "historyMsv4RsoilChart", "historyMsv4RsoilTooltip", "historyMsv4RsoilLatest", rsoilPoints, "#9b6bd6", "Ω",
          { emptyText: "Open circuit for this whole period: there is no resistance to plot." });
        if (msv4IsOpen(latestMsv4Row)) {
          $("historyMsv4RsoilLatest").textContent =
            `latest: OPEN, nothing conducting (blade in air or not touching soil) · ${new Date(latestMsv4Row.received_at).toLocaleString()}`;
        }
      }
      renderOptionalHistoryCard("Msv4Rsoil25", historySeries(msv4Rsoil25Ohm), "#3987e5", "Ω at 25 °C");
      renderOptionalHistoryCard(
        "Msv4Cm", historySeries((r) => (msv4IsOpen(r) ? null : msv4Diagnostics(r)?.cmPf)), "#3fb8c9", "pF");
      renderOptionalHistoryCard(
        "Msv4RelativeResidual", historySeries((r) => msv4RelativeResidualPercent(r, lastHistorySensor)),
        "#d5a63c", "% of signal");
      renderOptionalHistoryCard("Msv4Cp", historySeries((r) => msv4Diagnostics(r)?.cpPf), "#8a94a6", "pF");
      renderOptionalHistoryCard(
        "Rssi", historySeries((r) => (r.rssi == null ? null : Number(r.rssi))), "#c77dba", "dBm");

      const bareTankPoints = lastHistoryRows
        .filter((r) => r.bare_tank_fdc_counts != null && !isMsv4Row(r))
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.bare_tank_fdc_counts }));
      $("historyBareTankSection").classList.toggle("hidden", bareTankPoints.length === 0);
      if (bareTankPoints.length) {
        renderHistoryChart("historyBareTankChart", "historyBareTankTooltip", "historyBareTankLatest", bareTankPoints, "#3fb8c9", "");
      }

      // Compute before any chart downsampling from the two fields in each retained
      // history row. The server's sampled-history path keeps whole rows, so pairing survives.
      const fdcReferencePoints = lastHistoryRows
        .map((r) => ({
          t: new Date(r.received_at).getTime(),
          v: msv3ReferenceExcessPercent(r),
        }))
        .filter((point) => point.v != null);
      $("historyFdcReferenceSection").classList.toggle("hidden", fdcReferencePoints.length === 0);
      if (fdcReferencePoints.length) {
        renderHistoryChart(
          "historyFdcReferenceChart",
          "historyFdcReferenceTooltip",
          "historyFdcReferenceLatest",
          fdcReferencePoints,
          "#d5a63c",
          "% capacitance above bare",
        );
      }

      // Never draw one trend through an immersion/reinsertion, receiver model upgrade, or
      // other physical/configuration step. Corrected and raw bare-normalized samples share one
      // axis so the actual reduction can be judged without independent chart auto-scaling.
      const temperatureCompensatedRows = latestTemperatureCompensationEpochRows(lastHistoryRows);
      const temperatureCompensatedPoints = temperatureCompensatedRows
        .map((r) => ({
          t: new Date(r.received_at).getTime(),
          v: msv3TemperatureCompensatedExcessPercent(r),
          raw: msv3ReferenceExcessPercent(r),
        }))
        .filter((point) => point.v != null);
      $("historyTemperatureCompensatedSection").classList.toggle(
        "hidden", temperatureCompensatedPoints.length === 0);
      if (temperatureCompensatedPoints.length) {
        const versions = new Set(temperatureCompensatedRows
          .map((r) => Number(r.temperature_compensation_model_version))
          .filter(Number.isInteger));
        renderHistoryChart(
          "historyTemperatureCompensatedChart",
          "historyTemperatureCompensatedTooltip",
          "historyTemperatureCompensatedLatest",
          temperatureCompensatedPoints,
          "#20c997",
          `% capacitance above bare${versions.size === 1 ? ` (model v${[...versions][0]})` : ""}`,
          {
            primaryLabel: "corrected sample",
            rawLabel: "bare-normalized",
          },
        );
      }
    }

    function renderHistoryChart(svgId, tooltipId, latestId, points, color, unit, chartOptions = {}) {
      const svg = $(svgId);
      const tooltip = $(tooltipId);
      const latestEl = $(latestId);
      svg.innerHTML = "";

      if (!points.length) {
        svg.setAttribute("viewBox", "0 0 800 60");
        const t = document.createElementNS("http://www.w3.org/2000/svg", "text");
        t.setAttribute("x", 12);
        t.setAttribute("y", 32);
        t.setAttribute("class", "chart-axis");
        t.textContent = chartOptions.emptyText || "No data yet.";
        svg.appendChild(t);
        latestEl.textContent = "";
        return;
      }

      // dayTicks adds a row under the plot for the days-since-watering ticks (see below).
      const dayRow = chartOptions.dayTicks ? 18 : 0;
      const width = 800, height = 200 + dayRow, padL = 44, padR = 10, padT = 10, padB = 26 + dayRow;
      const plotW = width - padL - padR, plotH = height - padT - padB;
      const tMin = historyTimeRange?.from ?? points[0].t;
      const tMax = historyTimeRange?.until ?? points[points.length - 1].t;
      const tSpan = Math.max(1, tMax - tMin);

      // Optional second line, dashed: points may carry `.raw` next to the plotted value, from the same rows (the
      // temperature-compensated chart's bare-normalized value).
      const hasRaw = points.some((p) => p.raw != null);
      const allValues = points.flatMap((p) => [p.v, p.raw]).filter((v) => v != null);
      const refLines = chartOptions.refLines || [];
      let vMin = Math.min(...allValues, ...refLines.map(r => r.v));
      let vMax = Math.max(...allValues, ...refLines.map(r => r.v));
      if (vMin === vMax) { vMin -= 1; vMax += 1; }
      const pad = (vMax - vMin) * 0.1;
      vMin -= pad;
      vMax += pad;
      if (unit === "%" && !chartOptions.unclamped) { vMin = Math.max(0, vMin); vMax = Math.min(100, Math.max(vMax, vMin + 1)); }

      const x = (t) => padL + ((t - tMin) / tSpan) * plotW;
      const y = (v) => padT + (1 - (v - vMin) / (vMax - vMin)) * plotH;

      svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
      const ns = "http://www.w3.org/2000/svg";

      const yStep = niceHistoryStep((vMax - vMin) / 4);
      for (let v = Math.ceil(vMin / yStep) * yStep; v <= vMax; v += yStep) {
        const gy = y(v);
        const line = document.createElementNS(ns, "line");
        line.setAttribute("x1", padL);
        line.setAttribute("x2", width - padR);
        line.setAttribute("y1", gy);
        line.setAttribute("y2", gy);
        line.setAttribute("class", "chart-grid");
        svg.appendChild(line);

        const label = document.createElementNS(ns, "text");
        label.setAttribute("x", padL - 6);
        label.setAttribute("y", gy + 3);
        label.setAttribute("text-anchor", "end");
        label.setAttribute("class", "chart-axis");
        // Whole numbers when the grid step is 1 or more; otherwise as many decimals as the step
        // needs, so a chart spanning less than a few units (temperature, pF, a residual) does not
        // label every grid line with the same rounded number.
        const yDecimals = yStep >= 1 ? 0 : Math.min(4, Math.ceil(-Math.log10(yStep) - 1e-9));
        label.textContent = yDecimals ? v.toFixed(yDecimals) : Math.round(v).toLocaleString();
        svg.appendChild(label);
      }

      // 2026-12-17: horizontal threshold lines (the reminder line), labelled at the right edge.
      for (const r of refLines) {
        const ry = y(r.v);
        const ref = document.createElementNS(ns, "line");
        ref.setAttribute("x1", padL);
        ref.setAttribute("x2", width - padR);
        ref.setAttribute("y1", ry);
        ref.setAttribute("y2", ry);
        ref.setAttribute("stroke", "#ffad39");
        ref.setAttribute("stroke-width", "1.5");
        ref.setAttribute("stroke-dasharray", "6,4");
        svg.appendChild(ref);
        const refLabel = document.createElementNS(ns, "text");
        refLabel.setAttribute("x", width - padR - 4);
        refLabel.setAttribute("y", ry - 5);
        refLabel.setAttribute("text-anchor", "end");
        refLabel.setAttribute("class", "chart-axis");
        refLabel.style.fill = "#ffad39";
        refLabel.textContent = r.label;
        svg.appendChild(refLabel);
      }

      const tickCount = 4;
      for (let i = 0; i < tickCount; i++) {
        const t = tMin + (tSpan * i) / (tickCount - 1);
        const gx = x(t);
        const label = document.createElementNS(ns, "text");
        label.setAttribute("x", gx);
        label.setAttribute("y", height - 6);
        label.setAttribute("text-anchor", i === 0 ? "start" : i === tickCount - 1 ? "end" : "middle");
        label.setAttribute("class", "chart-axis");
        label.textContent = formatHistoryTick(t, tSpan);
        svg.appendChild(label);
      }

      // 2026-12-17 (maintainer: "needs some type of info in the history saying (settling period) ... to explain the
      // break in the plot"): shaded spans with a label under the cycle-mark labels, drawn under the data.
      for (const b of chartOptions.bands || []) {
        const b0 = Math.max(b.from, tMin), b1 = Math.min(b.to, tMax);
        if (b1 <= b0) continue;
        const band = document.createElementNS(ns, "rect");
        band.setAttribute("x", x(b0));
        band.setAttribute("y", padT);
        band.setAttribute("width", Math.max(1, x(b1) - x(b0)));
        band.setAttribute("height", plotH);
        band.setAttribute("fill", "#9aa4b2");
        band.setAttribute("fill-opacity", "0.12");
        svg.appendChild(band);
        if (x(b1) - x(b0) >= 70) {
          const bandLabel = document.createElementNS(ns, "text");
          bandLabel.setAttribute("x", (x(b0) + x(b1)) / 2);
          bandLabel.setAttribute("y", padT + 26);
          bandLabel.setAttribute("text-anchor", "middle");
          bandLabel.setAttribute("class", "chart-axis");
          bandLabel.style.fill = "#9aa4b2";
          bandLabel.textContent = b.label;
          svg.appendChild(bandLabel);
        }
      }

      // 2026-12-15: vertical cycle marks from the cloud (plant-dashboard cycleMarks): solid green where the slope
      // rule detected a watering (its clock restarts there), dashed grey where the probe went into soil. Labels
      // are skipped where they would collide.
      let lastMarkLabelX = -Infinity;
      for (const m of chartOptions.markers || []) {
        if (m.t < tMin || m.t > tMax) continue;
        const mx = x(m.t);
        const watering = m.kind === "watering";
        const markColor = watering ? "#3ddc97" : "#9aa4b2";
        const mark = document.createElementNS(ns, "line");
        mark.setAttribute("x1", mx);
        mark.setAttribute("x2", mx);
        mark.setAttribute("y1", padT);
        mark.setAttribute("y2", padT + plotH);
        mark.setAttribute("stroke", markColor);
        mark.setAttribute("stroke-width", watering ? "1.5" : "1");
        if (!watering) mark.setAttribute("stroke-dasharray", "4,4");
        svg.appendChild(mark);
        if (mx - lastMarkLabelX > 70) {
          const nearEnd = mx > width - padR - 70;
          const label = document.createElementNS(ns, "text");
          label.setAttribute("x", nearEnd ? mx - 4 : mx + 4);
          label.setAttribute("y", padT + 10);
          label.setAttribute("text-anchor", nearEnd ? "end" : "start");
          label.setAttribute("class", "chart-axis");
          label.style.fill = markColor;
          label.textContent = watering ? "watering detected" : "in soil";
          svg.appendChild(label);
          lastMarkLabelX = mx;
        }
      }

      // 2026-12-15 (maintainer: "add like ticks on the bottom that show days since detected waterings"): one tick
      // per whole day after each cycle mark, counting again from 1 at the next mark. The cloud also sends the last
      // mark before the range, so a range that starts mid-cycle still counts from that watering.
      if (dayRow) {
        const dayMs = 86400000;
        const rowY = padT + plotH;
        const anchors = (chartOptions.markers || []).filter(m => m.t <= tMax).sort((a, b) => a.t - b.t);
        const rowLabel = document.createElementNS(ns, "text");
        rowLabel.setAttribute("x", padL - 6);
        rowLabel.setAttribute("y", rowY + 15);
        rowLabel.setAttribute("text-anchor", "end");
        rowLabel.setAttribute("class", "chart-axis");
        rowLabel.textContent = anchors.length ? "days" : "";
        svg.appendChild(rowLabel);
        let lastDayLabelX = -Infinity;
        let drawn = 0;
        anchors.forEach((a, k) => {
          const next = k + 1 < anchors.length ? anchors[k + 1].t : Infinity;
          for (let d = 1; a.t + d * dayMs < next && a.t + d * dayMs <= tMax; d++) {
            const t = a.t + d * dayMs;
            if (t < tMin) continue;
            const dx = x(t);
            const tick = document.createElementNS(ns, "line");
            tick.setAttribute("x1", dx);
            tick.setAttribute("x2", dx);
            tick.setAttribute("y1", rowY);
            tick.setAttribute("y2", rowY + 5);
            tick.setAttribute("stroke", "#3ddc97");
            tick.setAttribute("stroke-opacity", "0.7");
            svg.appendChild(tick);
            drawn++;
            if (dx - lastDayLabelX >= 24 && dx <= width - padR - 8) {
              const label = document.createElementNS(ns, "text");
              label.setAttribute("x", dx);
              label.setAttribute("y", rowY + 15);
              label.setAttribute("text-anchor", "middle");
              label.setAttribute("class", "chart-axis");
              label.style.fill = "#3ddc97";
              label.textContent = d + "d";
              svg.appendChild(label);
              lastDayLabelX = dx;
            }
          }
        });
        // A range shorter than a day between ticks: say where it sits instead.
        const last = anchors[anchors.length - 1];
        if (!drawn && last) {
          const label = document.createElementNS(ns, "text");
          label.setAttribute("x", width - padR);
          label.setAttribute("y", rowY + 15);
          label.setAttribute("text-anchor", "end");
          label.setAttribute("class", "chart-axis");
          label.style.fill = "#3ddc97";
          label.textContent = ((tMax - last.t) / dayMs).toFixed(1) + " d since " + (last.kind === "watering" ? "watering" : "in soil");
          svg.appendChild(label);
        }
      }

      const RAW_COLOR = "#f5a742";
      if (hasRaw) {
        // Drawn before the primary path, so it sits behind it where they overlap.
        const rawPoints = points.filter((p) => p.raw != null);
        const rawPath = document.createElementNS(ns, "path");
        rawPath.setAttribute("d", rawPoints.map((p, i) => `${i === 0 ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.raw).toFixed(1)}`).join(" "));
        rawPath.setAttribute("fill", "none");
        rawPath.setAttribute("stroke", RAW_COLOR);
        rawPath.setAttribute("stroke-width", "1.5");
        rawPath.setAttribute("stroke-dasharray", "3,3");
        rawPath.setAttribute("stroke-linejoin", "round");
        rawPath.setAttribute("stroke-linecap", "round");
        rawPath.setAttribute("opacity", "0.85");
        svg.appendChild(rawPath);
      }

      if (hasRaw) {
        const legend = document.createElementNS(ns, "text");
        legend.setAttribute("x", width - padR);
        legend.setAttribute("y", padT + 10);
        legend.setAttribute("text-anchor", "end");
        legend.setAttribute("class", "chart-axis");
        legend.textContent = `solid ${chartOptions.primaryLabel} | dashed ${chartOptions.rawLabel}`;
        svg.appendChild(legend);
      }

      const path = document.createElementNS(ns, "path");
      path.setAttribute("d", points.map((p, i) => {
        const move = i === 0 || (chartOptions.maxGapMs && p.t - points[i - 1].t > chartOptions.maxGapMs);
        return `${move ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}${move && chartOptions.maxGapMs ? " l0,0" : ""}`;
      }).join(" "));
      path.setAttribute("fill", "none");
      path.setAttribute("stroke", color);
      path.setAttribute("stroke-width", "2");
      path.setAttribute("stroke-linejoin", "round");
      path.setAttribute("stroke-linecap", "round");
      svg.appendChild(path);

      const last = points[points.length - 1];
      const endDot = document.createElementNS(ns, "circle");
      endDot.setAttribute("cx", x(last.t));
      endDot.setAttribute("cy", y(last.v));
      endDot.setAttribute("r", 5);
      endDot.setAttribute("fill", color);
      endDot.setAttribute("stroke", "#17212b");
      endDot.setAttribute("stroke-width", 2);
      svg.appendChild(endDot);

      if (last.raw != null) {
        const rawEndDot = document.createElementNS(ns, "circle");
        rawEndDot.setAttribute("cx", x(last.t));
        rawEndDot.setAttribute("cy", y(last.raw));
        rawEndDot.setAttribute("r", 3.5);
        rawEndDot.setAttribute("fill", RAW_COLOR);
        rawEndDot.setAttribute("stroke", "#17212b");
        rawEndDot.setAttribute("stroke-width", 1.5);
        svg.appendChild(rawEndDot);
      }

      const crosshair = document.createElementNS(ns, "line");
      crosshair.setAttribute("y1", padT);
      crosshair.setAttribute("y2", height - padB);
      crosshair.setAttribute("class", "chart-crosshair");
      svg.appendChild(crosshair);

      const hoverDot = document.createElementNS(ns, "circle");
      hoverDot.setAttribute("r", 4);
      hoverDot.setAttribute("fill", color);
      hoverDot.setAttribute("stroke", "#17212b");
      hoverDot.setAttribute("stroke-width", 2);
      hoverDot.setAttribute("opacity", 0);
      svg.appendChild(hoverDot);

      const hitRect = document.createElementNS(ns, "rect");
      hitRect.setAttribute("x", padL);
      hitRect.setAttribute("y", padT);
      hitRect.setAttribute("width", plotW);
      hitRect.setAttribute("height", plotH);
      hitRect.setAttribute("fill", "transparent");
      svg.appendChild(hitRect);

      function nearest(clientX) {
        const rect = svg.getBoundingClientRect();
        const svgX = ((clientX - rect.left) / rect.width) * width;
        const t = tMin + ((svgX - padL) / plotW) * tSpan;
        let lo = 0, hi = points.length - 1;
        while (lo < hi) {
          const mid = (lo + hi) >> 1;
          if (points[mid].t < t) lo = mid + 1; else hi = mid;
        }
        if (lo > 0 && Math.abs(points[lo - 1].t - t) < Math.abs(points[lo].t - t)) lo -= 1;
        return points[lo];
      }

      hitRect.addEventListener("pointermove", (evt) => {
        const p = nearest(evt.clientX);
        crosshair.setAttribute("x1", x(p.t));
        crosshair.setAttribute("x2", x(p.t));
        crosshair.setAttribute("opacity", 1);
        hoverDot.setAttribute("cx", x(p.t));
        hoverDot.setAttribute("cy", y(p.v));
        hoverDot.setAttribute("opacity", 1);
        const wrapRect = svg.parentElement.getBoundingClientRect();
        tooltip.style.left = (evt.clientX - wrapRect.left) + "px";
        tooltip.style.top = (evt.clientY - wrapRect.top) + "px";
        tooltip.style.opacity = 1;
        tooltip.querySelector(".tt-value").textContent = p.raw != null
            ? `${formatHistoryValue(p.v, unit)} (${chartOptions.rawLabel} ${formatHistoryValue(p.raw, unit)})`
            : formatHistoryValue(p.v, unit) + (chartOptions.detail ? " · " + chartOptions.detail(p) : "");
        tooltip.querySelector(".tt-time").textContent = new Date(p.t).toLocaleString();
      });
      hitRect.addEventListener("pointerleave", () => {
        crosshair.setAttribute("opacity", 0);
        hoverDot.setAttribute("opacity", 0);
        tooltip.style.opacity = 0;
      });

      const latestValueText = last.raw != null
        ? `${formatHistoryValue(last.v, unit)} (${chartOptions.rawLabel} ${formatHistoryValue(last.raw, unit)})`
        : formatHistoryValue(last.v, unit);
      latestEl.textContent = `latest ${latestValueText} · ${new Date(last.t).toLocaleString()}`;
    }

    function populateHistorySensorSelect() {
      const select = $("historySensorSelect");
      const seen = new Set();
      const options = [];
      (config?.cards || []).forEach((card) => {
        if (card.sensor && !seen.has(Number(card.sensor))) {
          seen.add(Number(card.sensor));
          options.push([card.sensor, card.plant || ("Probe " + card.sensor)]);
        }
      });
      Object.values(readings).forEach((r) => {
        if (r.sensor && !seen.has(Number(r.sensor))) {
          seen.add(Number(r.sensor));
          options.push([r.sensor, "Probe " + r.sensor]);
        }
      });
      const previous = select.value;
      select.innerHTML = options.map(([id, label]) => `<option value="${id}">${escapeHtml(label)}</option>`).join("");
      if (previous && options.some(([id]) => String(id) === previous)) {
        select.value = previous;
      }
    }

    // The edge function probes the selected window's row count before downloading its
    // payload and returns at most 2400 evenly spaced readings. Sparse windows keep every
    // row; dense windows (such as Alocasia GP's >100k-row week) return one row out of every
    // N. 2400 is three points per horizontal pixel on this 800px chart, so transmitting
    // more would add load time without visible chart detail. Keep in sync with
    // plant-dashboard/index.ts's HISTORY_POINT_BUDGET.
    const HISTORY_BATCH_ROWS = 2400;
    // Circuit breaker on browser round trips, not a "how much data should exist"
    // assumption - the real stop condition is the server's `hasMore` flag below, which
    // reflects whether its own internal pagination actually ran out of rows (a previous
    // version inferred this from page size instead and broke as soon as the platform's
    // per-call row cap didn't match this constant - see git history on this comment).
    const HISTORY_MAX_BATCHES = 10;

    async function fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying) {
      let query = `receiverId=${encodeURIComponent(claimInfo.receiverId)}&sensorId=${encodeURIComponent(sensor)}` +
        `&sinceHours=${encodeURIComponent(hours)}&beforeId=${beforeId}&limit=${HISTORY_BATCH_ROWS}`;
      // Extra, optional upper bound alongside sinceHours - lets a custom range pin an exact
      // historical window (e.g. 2026-10-29 through 2026-10-31) instead of always reading
      // through whatever's newest right now. Omitted entirely for the preset-range case.
      if (untilMs) query += `&untilMs=${encodeURIComponent(untilMs)}`;
      if (includeDrying && !beforeId) query += "&dryingRate=1";
      return fetch(`${SHARE_API_BASE}/api/share-history?${query}`, {
        cache: "no-store",
        headers: { "Authorization": "Bearer " + token },
      });
    }

    // Fetches straight from this browser to Supabase - no longer proxied through the
    // receiver's own blocking HTTPClient, which shared the ESP32's single loop with
    // display rendering and froze the physical display for the length of the whole
    // paginated fetch (a real, documented incident - see docs/STATUS_HANDOFF.md).
    //
    // historyRequestId guards against a stale response clobbering a fresh one: the 30s
    // auto-refresh (see init() below) and a tab-switch-triggered call can overlap, and
    // pagination time varies, so an older call can resolve AFTER a newer one and would
    // otherwise blindly overwrite the chart it just rendered with out-of-date rows. Each
    // call captures its own id and checks it's still current before touching the DOM;
    // a superseded call just quietly stops.
    let historyRequestId = 0;
    // Set for the duration of any in-flight loadHistory() call (any caller - tab open,
    // sensor/range change, or the 30s auto-refresh below), cleared only by whichever call
    // is still current when it finishes. A wide range (14-30 days) can take many sequential
    // Supabase pages to walk and may run past 30s; without this flag the auto-refresh timer
    // would fire mid-load, bump historyRequestId, and restart pagination from scratch every
    // tick - never letting a wide-range load finish (it looked like the view kept resetting
    // and reloading forever).
    let historyLoadInFlight = false;

    async function loadHistory() {
      const requestId = ++historyRequestId;
      const isCurrent = () => requestId === historyRequestId;
      historyLoadInFlight = true;
      try {
        await loadHistoryInner(isCurrent);
      } finally {
        if (isCurrent()) historyLoadInFlight = false;
      }
    }

    async function loadHistoryInner(isCurrent) {
      populateHistorySensorSelect();
      const sensor = $("historySensorSelect").value;
      if (Number(sensor) !== lastHistorySensor) {
        $("historyDryingSection").classList.add("hidden");
        $("historyWaterLeftSection").classList.add("hidden");
      }
      if (!sensor) {
        if (isCurrent()) $("historyNotice").textContent = "No probes seen yet.";
        return;
      }

      // Custom range is extra, alongside the hour presets, not a replacement - the API still
      // only understands "sinceHours back from now" plus an optional untilMs upper bound, so
      // a custom start date gets converted into however many hours back from *now* it is.
      let hours, untilMs;
      if ($("historyRangeSelect").value === "custom") {
        const startVal = $("historyCustomStart").value;
        const endVal = $("historyCustomEnd").value;
        if (!startVal || !endVal) {
          if (isCurrent()) $("historyNotice").textContent = "Pick both a start and end date, then Apply.";
          return;
        }
        const startMs = new Date(startVal + "T00:00:00").getTime();
        // End date is inclusive through the end of that day, not just midnight at its start.
        const endMs = new Date(endVal + "T23:59:59.999").getTime();
        if (!Number.isFinite(startMs) || !Number.isFinite(endMs) || endMs < startMs) {
          if (isCurrent()) $("historyNotice").textContent = "End date must be on or after the start date.";
          return;
        }
        hours = Math.max(1, Math.ceil((Date.now() - startMs) / 3600_000));
        untilMs = endMs;
      } else {
        hours = $("historyRangeSelect").value;
        untilMs = null;
      }
      const now = Date.now();
      const from = untilMs ? new Date($("historyCustomStart").value + "T00:00:00").getTime() : now - hours * 3600000;
      const until = Math.min(untilMs || now, now);
      const key = [claimInfo?.receiverId, sensor, hours, untilMs, Math.floor(now / 3600000)].join("|");
      const includeDrying = dryingCache?.key !== key;
      if (includeDrying) {
        $("historyDryingSection").classList.add("hidden");
        $("historyWaterLeftSection").classList.add("hidden");
      }
      let dryingSeries = includeDrying ? null : dryingCache.series;
      let waterLeftSeries = includeDrying ? null : dryingCache.waterLeft;
      let markSeries = includeDrying ? null : dryingCache.marks;
      if (isCurrent()) $("historyNotice").textContent = "Loading...";

      // Batches walk backward from the most recent row (beforeId=0 means "start at the
      // newest"), not forward from the start of the window - a dense window can hold
      // far more rows than one batch, and paginating forward from the oldest end meant
      // the chart silently stalled short of "now" instead of ever reaching it, worse the
      // wider the selected range. Each batch comes back newest-first; the whole assembled
      // list is reversed once at the end for chronological rendering.
      const pages = [];
      let beforeId = 0;
      let truncated = false;
      let totalReadings = null;
      let sampleEvery = 1;
      try {
        let token = await getOrMintShareToken();

        for (let page = 0; page < HISTORY_MAX_BATCHES; page++) {
          let response = await fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying);
          if (response.status === 401) {
            token = await getOrMintShareToken(true);
            response = await fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying);
          }

          const body = await response.json();
          if (!isCurrent()) return;
          if (!response.ok || !body.ok) {
            $("historyNotice").textContent = body.error || ("HTTP " + response.status);
            renderHistoryChart("historyMoistureChart", "historyMoistureTooltip", "historyMoistureLatest", [], "#3987e5", "");
            renderHistoryChart("historyBatteryChart", "historyBatteryTooltip", "historyBatteryLatest", [], "#199e70", "%");
            $("historyTempSection").classList.add("hidden");
            $("historyRawFdcSection").classList.add("hidden");
            $("historyBareTankSection").classList.add("hidden");
            $("historyFdcReferenceSection").classList.add("hidden");
            $("historyTemperatureCompensatedSection").classList.add("hidden");
            ["Msv4Coupled", "Msv4DieTemp", "Msv4Cd", "Msv4Rsoil", "Msv4Rsoil25", "Msv4Cm",
              "Msv4RelativeResidual", "Msv4Cp", "Rssi"]
              .forEach((name) => $(`history${name}Section`).classList.add("hidden"));
            return;
          }

          const page_rows = body.readings || [];
          if (!beforeId && includeDrying) {
            dryingSeries = body.dryingRate ?? null;
            waterLeftSeries = body.waterLeft ?? null;
            markSeries = body.cycleMarks ?? null;
          }
          pages.push(...page_rows);
          const bodyTotalReadings = Number(body.totalReadings);
          const bodySampleEvery = Number(body.sampleEvery);
          if (Number.isFinite(bodyTotalReadings) && bodyTotalReadings >= 0) {
            totalReadings = Math.floor(bodyTotalReadings);
          }
          if (Number.isFinite(bodySampleEvery) && bodySampleEvery >= 1) {
            sampleEvery = Math.floor(bodySampleEvery);
          }
          if (!body.hasMore) break;

          // A hasMore response without a cursor row cannot make forward progress. Treat it
          // as a partial result instead of throwing while dereferencing the empty array or
          // spinning until the circuit breaker.
          if (!page_rows.length) {
            truncated = true;
            break;
          }

          beforeId = page_rows[page_rows.length - 1].id;
          $("historyNotice").textContent = sampleEvery > 1 && totalReadings != null
            ? `Loading... ${pages.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (every ${sampleEvery})`
            : `Loading... ${pages.length.toLocaleString()} readings so far`;
          // Ran out of batches, not out of data: the server said hasMore, so the
          // requested window almost certainly has more rows before beforeId that this
          // load never fetched. Say so below rather than reporting a plain count that
          // looks complete.
          if (page === HISTORY_MAX_BATCHES - 1) truncated = true;
        }

        if (!isCurrent()) return;
        // A custom start date is sent as whole hours back from now, so the server can return up to an hour of rows
        // from before it; those would draw to the left of the shared time axis.
        const rows = pages.reverse().filter((r) => new Date(r.received_at).getTime() >= from);
        let historySummary = sampleEvery > 1 && totalReadings != null
          ? `${rows.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (sampled every ${sampleEvery})`
          : `${rows.length.toLocaleString()} readings`;
        if (truncated) {
          historySummary += " (hit the safety limit - older data in this range wasn't loaded)";
        }
        $("historyNotice").textContent = historySummary;
        // `moisture` is the receiver-derived measurement as received (raw_battery_mv alongside it from migration 032
        // on). Both charts plot these, not the receiver's stored display_moisture/battery_percent.
        lastHistoryRows = rows;
        lastHistorySensor = Number(sensor);
        // The shared axis runs from the first reading in the selected range (so a probe newer than the range, or "All
        // time", leaves no blank left side) to the end of the range. The last reading can be a moment past `until`:
        // that was this browser's clock before the fetch, and received_at is the server's.
        historyTimeRange = rows.length ? {
          from: new Date(rows[0].received_at).getTime(),
          until: Math.max(until, new Date(rows[rows.length - 1].received_at).getTime()),
        } : { from, until };
        renderHistoryFromCache();
        if (Array.isArray(dryingSeries)) dryingCache = { key, series: dryingSeries, waterLeft: waterLeftSeries, marks: markSeries };
        const { from: axisFrom, until: axisUntil } = historyTimeRange;
        renderWaterLeftHistory(waterLeftSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        renderDryingHistory(dryingSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
      } catch (err) {
        if (isCurrent()) $("historyNotice").textContent = "Fetch failed: " + err.message;
      }
    }


    $("historySensorSelect").addEventListener("change", loadHistory);
    $("historyRangeSelect").addEventListener("change", () => {
      $("historyCustomRangeRow").classList.toggle("hidden", $("historyRangeSelect").value !== "custom");
      loadHistory();
    });
    $("historyCustomApply").addEventListener("click", loadHistory);

    writeBatteryHistoryUnitButtons(false);
    $("historyBatteryPercentButton").addEventListener("click", () => setBatteryHistoryUnit("percent"));
    $("historyBatteryMvButton").addEventListener("click", () => setBatteryHistoryUnit("mv"));
// ---- END copied from MobileAppPage.h ----

function showHouseholdNotice(text) {
  $("householdNotice").textContent = text;
  $("householdNotice").classList.toggle("hidden", !text);
  $("historyView").classList.toggle("hidden", Boolean(text));
  if (text) $("householdName").textContent = "";
}

function selectReceiver(receiverId) {
  const row = householdSnapshots.find((r) => r.receiver_id === receiverId) || householdSnapshots[0] || null;
  claimInfo = row ? { receiverId: row.receiver_id } : null;
  config = row?.snapshot?.config || null;
  readings = {};
  for (const plant of row?.snapshot?.plants || []) {
    if (plant && plant.sensor) readings[plant.sensor] = plant;
  }
  $("historyReceiverSelect").value = row ? row.receiver_id : "";
  $("householdName").textContent = row ? (config?.title || row.household_name || "Display Center") : "";
  try { if (row) localStorage.setItem(HISTORY_RECEIVER_KEY, row.receiver_id); } catch (err) { /* private browsing */ }
}

async function loadHousehold() {
  const token = householdToken();
  if (!token) {
    showHouseholdNotice("No household connected in this browser. Open Plants and connect with the receiver QR code first.");
    return false;
  }
  const response = await fetch(SHARE_API_BASE + "/api/share-snapshots", {
    cache: "no-store",
    headers: { "Authorization": "Bearer " + token },
  });
  const body = await response.json().catch(() => ({}));
  if (!response.ok || !body.ok) {
    if (response.status === 401 || response.status === 403) {
      showHouseholdNotice("The household link was refused. Open Plants and connect again with the receiver QR code.");
      return false;
    }
    throw new Error(body.error || ("HTTP " + response.status));
  }
  householdSnapshots = body.snapshots || [];
  if (!householdSnapshots.length) {
    showHouseholdNotice("This household has no receiver uploads yet.");
    return false;
  }
  const select = $("historyReceiverSelect");
  select.innerHTML = householdSnapshots.map((row) => {
    const title = row.snapshot?.config?.title || row.household_name || row.receiver_id;
    return `<option value="${escapeHtml(row.receiver_id)}">${escapeHtml(title)}</option>`;
  }).join("");
  select.classList.toggle("hidden", householdSnapshots.length < 2);
  let saved = "";
  try { saved = localStorage.getItem(HISTORY_RECEIVER_KEY) || ""; } catch (err) { /* private browsing */ }
  selectReceiver(saved);
  showHouseholdNotice("");
  return true;
}

$("historyReceiverSelect").addEventListener("change", () => {
  selectReceiver($("historyReceiverSelect").value);
  loadHistory();
});

(async function init() {
  try {
    if (!(await loadHousehold())) return;
    await loadHistory();
    // Same 30 s refresh as the receiver's History tab, skipped while the page is in the background.
    setInterval(() => {
      if (!document.hidden && !historyLoadInFlight) loadHistory();
    }, 30000);
  } catch (error) {
    showHouseholdNotice("Could not load the household: " + (error.message || String(error)));
  }
})();

if ("serviceWorker" in navigator && window.isSecureContext) {
  navigator.serviceWorker.register("sw.js").catch(() => {});
}
