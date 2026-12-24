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
      if (unit === "%") return Math.round(v) + "%";
      return (Math.abs(v) >= 1000 ? Math.round(v) : Math.round(v * 10) / 10).toLocaleString() + (unit ? " " + unit : "");
    }

    // A y-axis label: whole numbers when the grid step is 1 or more, otherwise as many decimals as the step needs, so
    // a chart spanning less than a few units does not label every line with the same rounded number.
    function formatHistoryAxis(v, step, unit) {
      if (Math.abs(v) < step / 1000) v = 0;   // never "-0"
      if (step >= 1000 && v) return (v / 1000).toLocaleString() + "k";
      const decimals = step >= 1 ? 0 : Math.min(4, Math.ceil(-Math.log10(step) - 1e-9));
      return v.toLocaleString([], { minimumFractionDigits: decimals, maximumFractionDigits: decimals }) + (unit === "%" ? "%" : "");
    }

    function formatHistoryTime(t) {
      return new Date(t).toLocaleString([], { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" });
    }

    // Tick times on whole local hours, midnights or months, so a tick is the same round moment on every chart. A range of
    // several days is labelled by date: "6:11 PM" alone does not say which day it was.
    function historyTicks(from, until, maxTicks) {
      const span = until - from, DAY = 86400000;
      const ticks = [];
      const collect = (start, advance, label) => {
        for (const d = start; d.getTime() <= until; advance(d)) {
          if (d.getTime() >= from) ticks.push({ t: d.getTime(), label: label(d) });
        }
      };
      const midnight = new Date(from);
      midnight.setHours(0, 0, 0, 0);
      const date = (d) => d.toLocaleDateString([], { month: "short", day: "numeric" });
      const minutes = [5, 10, 15, 30, 60, 120, 180, 360, 720].find((m) => span / (m * 60000) <= maxTicks);
      if (minutes) {
        collect(midnight, (d) => d.setMinutes(d.getMinutes() + minutes), (d) => d.getHours() + d.getMinutes() === 0 ? date(d)
          : d.toLocaleTimeString([], minutes < 60 ? { hour: "numeric", minute: "2-digit" } : { hour: "numeric" }));
        return ticks;
      }
      const days = [1, 2, 3, 4, 7, 10, 14].find((n) => span / (n * DAY) <= maxTicks);
      if (days) {
        if (midnight.getTime() < from) midnight.setDate(midnight.getDate() + 1);
        collect(midnight, (d) => d.setDate(d.getDate() + days), date);
        return ticks;
      }
      const months = [1, 2, 3, 6, 12].find((n) => span / (n * 30 * DAY) <= maxTicks) || 12;
      midnight.setDate(1);
      collect(midnight, (d) => d.setMonth(d.getMonth() + months), (d) => d.toLocaleDateString([], d.getMonth() === 0 ? { month: "short", year: "numeric" } : { month: "short" }));
      return ticks;
    }

    // Battery History defaults to the familiar derived percentage, but MSV3 and MSV4 rows retain the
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

    // Rows from the most recent loadHistory() fetch, cached so the battery %/mV switch redraws with no refetch.
    let lastHistoryRows = [];
    // The probe those rows belong to. The selector can already show another one while its rows
    // are still loading, and the reminder line belongs to the probe the rows came from.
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
        : "The dashed line is the reminder. The receiver says WATER NOW at " + line + "% or less, and keeps saying it until watering. This chart can differ slightly from the card because it uses uploaded readings.";
      const detail = (p) => (p.steps || []).map(k => WATER_LEFT_STEP_TEXT[k] || k).join(" · ");
      renderHistoryChart("WaterLeft", points, HISTORY_COLORS.water, "%", {
        maxGapMs: 3600000, detail, markers, tank: true, tall: true, dayTicks: true,
        refLines: line == null ? [] : [{ v: line, label: "Reminder " + line + "%" }],
        emptyText: series == null ? "Water left is unavailable right now." : "No estimate yet. A new probe needs at least 12 hours in soil.",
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
      renderHistoryChart("Drying", points, HISTORY_COLORS.drying, "%", {
        maxGapMs: 3600000, markers, tank: true, tall: true, bands,
        emptyText: series == null ? "Drying speed is unavailable right now."
          : settlingNow ? "Learning how fast the soil dries."
          : "No speed recorded here. The first takes about 2 days after a watering.",
      });
      $("historyDryingSignal").textContent = settlingNow
        ? "Next drying speed: " + new Date(lastMark.t + settleMs).toLocaleString([], { weekday: "long", hour: "numeric", minute: "2-digit" }) + "."
        : "";
      $("historyDryingSignal").classList.toggle("hidden", !settlingNow);
    }

    // 2026-12-15: the History groups. A group with no visible chart for this probe is hidden; each group's open/closed
    // state is remembered in this browser.
    const HISTORY_GROUPS = ["historyGroupCorrection", "historyGroupDevice", "historyGroupRaw"];
    function updateHistoryGroups() {
      for (const id of HISTORY_GROUPS) {
        $(id).classList.toggle("hidden", !$(id).querySelector(":scope > section:not(.hidden)"));
      }
    }
    for (const id of HISTORY_GROUPS) {
      const group = $(id);
      const saved = localStorage.getItem("historyGroupOpen:" + id);
      if (saved !== null) group.open = saved === "1";
      group.addEventListener("toggle", () => localStorage.setItem("historyGroupOpen:" + id, group.open ? "1" : "0"));
    }
    updateHistoryGroups();

    // Colour follows the quantity. The first four pass the colour-blind and contrast checks as a set on --panel; raw and
    // health signals share one neutral, since each sits alone in its own titled chart, or beside the corrected line.
    const HISTORY_COLORS = { water: "#3987e5", drying: "#d55181", temperature: "#c98500", battery: "#199e70", raw: "#7f9bb3", corrected: "#b06fe0" };

    // One chart per quantity, each built from whole rows so nothing is paired across rows. A chart with no readings for
    // this probe is hidden, unless it has something to say about why (emptyText).
    function showHistoryChart(name, points, color, unit, options = {}) {
      $("history" + name + "Section").classList.toggle("hidden", !points.length && !options.emptyText);
      renderHistoryChart(name, points, color, unit, options);
    }

    function renderHistoryFromCache() {
      const isMsv4 = lastHistoryRows.some(isMsv4Row);
      const historySeries = (valueOf, secondOf) => lastHistoryRows
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: valueOf(r), v2: secondOf?.(r) }))
        .filter((point) => point.v != null && Number.isFinite(point.v));

      const moisturePoints = lastHistoryRows
        .filter((r) => r.moisture != null)
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.moisture }));
      // An MSV4 probe's soil moisture is the water-left chart; its stored moisture number is not drawn.
      showHistoryChart("Moisture", isMsv4 ? [] : moisturePoints, HISTORY_COLORS.water, "", { tall: true });

      // board_temp_quarter_c is the blade-tip thermistor on MSV4 and the chip at the board end on MSV3; MSV2 has none.
      $("historyTempTitle").textContent = isMsv4 ? "Soil temperature" : "Board temperature";
      showHistoryChart("Temp", historySeries((r) => (r.board_temp_quarter_c == null ? null : r.board_temp_quarter_c / 4)),
        HISTORY_COLORS.temperature, "°C");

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
      const inMillivolts = writeBatteryHistoryUnitButtons(batteryMillivoltPoints.length > 0) === "mv";
      // Percent on a fixed 0-100 axis: stretched to fit, a 5-point measurement wobble looks like a failing battery.
      showHistoryChart("Battery", inMillivolts ? batteryMillivoltPoints : batteryPercentPoints, HISTORY_COLORS.battery,
        inMillivolts ? "mV" : "%", { tank: !inMillivolts });
      showHistoryChart("Rssi", historySeries((r) => (r.rssi == null ? null : Number(r.rssi))), HISTORY_COLORS.raw, "dBm");
      showHistoryChart("Msv4DieTemp", historySeries(msv4DieTempC), HISTORY_COLORS.raw, "°C");

      // Resistance and Cm exist only while something conducts. An open reading keeps the chart on screen and says so,
      // instead of drawing the ceiling as if it had been measured.
      const msv4Rows = lastHistoryRows.filter(isMsv4Row);
      const openNow = msv4Rows.length > 0 && msv4IsOpen(msv4Rows[msv4Rows.length - 1]);
      showHistoryChart("Msv4Rsoil", historySeries((r) => (msv4IsOpen(r) ? null : msv4RsoilOhm(r)), msv4Rsoil25Ohm), HISTORY_COLORS.raw, "Ω",
        isMsv4 ? { tall: true, label: "Measured", second: { label: "Corrected to 25 °C", color: HISTORY_COLORS.corrected },
          emptyText: "Open circuit the whole time: the blade was not touching soil.", latestText: openNow ? "Open" : "" } : {});
      showHistoryChart("Msv4Cd", historySeries((r) => msv4Diagnostics(r)?.cdPf), HISTORY_COLORS.raw, "pF");
      showHistoryChart("Msv4Cm", historySeries((r) => (msv4IsOpen(r) ? null : msv4Diagnostics(r)?.cmPf)), HISTORY_COLORS.raw, "pF");
      updateHistoryGroups();
    }

    // ---- The one chart renderer ----
    // Each chart is drawn at its real width in pixels and redrawn when that changes, so text is never scaled down on a
    // phone. All of them share historyTimeRange and the same left margin, so the same moment sits at the same place on
    // each, and pointing at one marks that moment on all of them.
    const historyCharts = new Map();
    const SVG_NS = "http://www.w3.org/2000/svg";

    function svgNode(parent, tag, attributes, text) {
      const node = document.createElementNS(SVG_NS, tag);
      for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
      if (text != null) node.textContent = text;
      parent.appendChild(node);
      return node;
    }

    function renderHistoryChart(name, points, color, unit, options = {}) {
      historyCharts.set(name, { name, points, color, unit, options });
      drawHistoryChart(name);
    }

    function writeHistoryReadout(name, value, time) {
      const strong = document.createElement("b"), small = document.createElement("span");
      strong.textContent = value;
      small.textContent = time;
      $("history" + name + "Latest").replaceChildren(...(value ? [strong] : []), ...(time ? [small] : []));
    }

    // The key of a chart with a second line (options.second, drawn from each point's v2). It carries the two values too.
    function writeHistoryLegend(name, lines, values) {
      $("history" + name + "Legend").replaceChildren(...lines.map((line, i) => {
        const item = document.createElement("span"), key = document.createElement("i"), value = document.createElement("b");
        key.style.background = line.color;
        value.textContent = values[i] || "";
        item.append(key, line.label + " ", value);
        return item;
      }));
    }

    function drawHistoryChart(name) {
      const chart = historyCharts.get(name);
      const { points, color, unit, options } = chart;
      const svg = $("history" + name + "Chart");
      const wrap = svg.parentElement;
      const tooltip = $("history" + name + "Tooltip");
      const width = Math.round(wrap.clientWidth);
      chart.width = width;
      chart.show = chart.clear = null;
      if (!width) return;   // hidden, or in a closed group: the resize observer draws it when it appears
      svg.replaceChildren();
      tooltip.style.opacity = 0;
      wrap.querySelector(".chart-empty")?.remove();
      svg.classList.toggle("hidden", !points.length);
      if (!points.length) {
        const empty = document.createElement("p");
        empty.className = "chart-empty";
        empty.textContent = options.emptyText || "No data yet.";
        wrap.appendChild(empty);
        writeHistoryReadout(name, "", "");
        if (options.second) writeHistoryLegend(name, [], []);
        return;
      }

      // dayTicks adds a row under the plot for the days-since-watering ticks (see below).
      const dayRow = options.dayTicks ? 18 : 0;
      const padL = 42, padR = 8, padT = 10, padB = 22 + dayRow;
      const height = (options.tall ? 200 : 150) + dayRow;
      const plotW = width - padL - padR, plotH = height - padT - padB, bottom = padT + plotH;
      const tMin = historyTimeRange?.from ?? points[0].t;
      const tMax = historyTimeRange?.until ?? points[points.length - 1].t;
      const tSpan = Math.max(1, tMax - tMin);

      const second = options.second && { ...options.second, points: points.filter((p) => p.v2 != null).map((p) => ({ t: p.t, v: p.v2 })) };
      const lines = [{ label: options.label, color, points }, ...(second ? [second] : [])];
      const refLines = options.refLines || [];
      let vMin = Infinity, vMax = -Infinity;
      for (const { v } of [...lines.flatMap((line) => line.points), ...refLines]) { vMin = Math.min(vMin, v); vMax = Math.max(vMax, v); }
      if (options.tank) {   // a level: always from empty to at least full
        vMin = Math.min(0, vMin);
        vMax = vMax > 100 ? vMax * 1.04 : 100;
      } else {
        const pad = (vMax - vMin) * 0.1 || 1;
        vMin = vMin >= 0 ? Math.max(0, vMin - pad) : vMin - pad;
        vMax += pad;
      }
      const x = (t) => padL + ((t - tMin) / tSpan) * plotW;
      const y = (v) => padT + (1 - (v - vMin) / (vMax - vMin)) * plotH;
      const text = (attributes, value, fill) => {
        const node = svgNode(svg, "text", { class: "chart-axis", ...attributes }, value);
        if (fill) node.style.fill = fill;
      };

      svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
      svg.setAttribute("height", height);
      const last = points[points.length - 1];
      const title = svg.closest("section").querySelector(".chart-title span").textContent;
      let low = Infinity, high = -Infinity;
      for (const { v } of points) { low = Math.min(low, v); high = Math.max(high, v); }
      svg.setAttribute("aria-label", `${title}: ${formatHistoryValue(last.v, unit)} on ${formatHistoryTime(last.t)}. ` +
        `Between ${formatHistoryValue(low, unit)} and ${formatHistoryValue(high, unit)} since ${formatHistoryTime(tMin)}.` +
        (second ? ` ${second.label}: ${formatHistoryValue(last.v2, unit)}.` : ""));

      const yStep = niceHistoryStep((vMax - vMin) / 4);
      for (let v = Math.ceil(vMin / yStep) * yStep; v <= vMax; v += yStep) {
        svgNode(svg, "line", { x1: padL, x2: width - padR, y1: y(v), y2: y(v), class: "chart-grid" });
        text({ x: padL - 6, y: y(v) + 4, "text-anchor": "end" }, formatHistoryAxis(v, yStep, unit));
      }
      for (const tick of historyTicks(tMin, tMax, Math.max(2, Math.floor(plotW / 60)))) {
        svgNode(svg, "line", { x1: x(tick.t), x2: x(tick.t), y1: padT, y2: bottom, class: "chart-grid" });
        if (x(tick.t) > 20 && x(tick.t) < width - 20) text({ x: x(tick.t), y: height - 6, "text-anchor": "middle" }, tick.label);
      }

      // 2026-12-17 (maintainer: "needs some type of info in the history saying (settling period) ... to explain the
      // break in the plot"): shaded spans with a label under the cycle-mark labels, drawn under the data.
      for (const b of options.bands || []) {
        const x0 = x(Math.max(b.from, tMin)), x1 = x(Math.min(b.to, tMax));
        if (x1 <= x0) continue;
        svgNode(svg, "rect", { x: x0, y: padT, width: Math.max(1, x1 - x0), height: plotH, fill: "#9aa4b2", "fill-opacity": 0.12 });
        if (x1 - x0 >= 54) text({ x: (x0 + x1) / 2, y: padT + 28, "text-anchor": "middle" }, b.label);
      }

      // 2026-12-15: vertical cycle marks from the cloud (plant-dashboard cycleMarks): solid green where a watering was
      // detected, dashed grey where the probe went into soil. Labels are skipped where they would collide.
      let lastMarkLabelX = -Infinity;
      for (const m of options.markers || []) {
        if (m.t < tMin || m.t > tMax) continue;
        const mx = x(m.t);
        const watering = m.kind === "watering";
        const markColor = watering ? "#3ddc97" : "#9aa4b2";
        svgNode(svg, "line", { x1: mx, x2: mx, y1: padT, y2: bottom, stroke: markColor, "stroke-width": watering ? 1.5 : 1, ...(watering ? {} : { "stroke-dasharray": "4,4" }) });
        if (mx - lastMarkLabelX > 60) {
          const nearEnd = mx > width - padR - 60;
          text({ x: nearEnd ? mx - 4 : mx + 4, y: padT + 11, "text-anchor": nearEnd ? "end" : "start" }, watering ? "watered" : "in soil", markColor);
          lastMarkLabelX = mx;
        }
      }

      // 2026-12-15 (maintainer: "add like ticks on the bottom that show days since detected waterings"): one tick
      // per whole day after each cycle mark, counting again from 1 at the next mark. The cloud also sends the last
      // mark before the range, so a range that starts mid-cycle still counts from that watering.
      if (dayRow) {
        const dayMs = 86400000;
        const anchors = (options.markers || []).filter(m => m.t <= tMax).sort((a, b) => a.t - b.t);
        let lastDayLabelX = -Infinity;
        let drawn = 0;
        anchors.forEach((a, k) => {
          const next = k + 1 < anchors.length ? anchors[k + 1].t : Infinity;
          for (let d = 1; a.t + d * dayMs < next && a.t + d * dayMs <= tMax; d++) {
            const t = a.t + d * dayMs;
            if (t < tMin) continue;
            svgNode(svg, "line", { x1: x(t), x2: x(t), y1: bottom, y2: bottom + 5, stroke: "#3ddc97", "stroke-opacity": 0.7 });
            drawn++;
            if (x(t) - lastDayLabelX >= 26 && x(t) <= width - 10) {
              text({ x: x(t), y: bottom + 16, "text-anchor": "middle" }, d + "d", "#3ddc97");
              lastDayLabelX = x(t);
            }
          }
        });
        // A range shorter than a day between ticks: say where it sits instead.
        const lastAnchor = anchors[anchors.length - 1];
        if (!drawn && lastAnchor) {
          text({ x: width - padR, y: bottom + 16, "text-anchor": "end" },
            ((tMax - lastAnchor.t) / dayMs).toFixed(1) + " days since " + (lastAnchor.kind === "watering" ? "watering" : "going into soil"), "#3ddc97");
        }
      }

      // Every reading is drawn and none is averaged. The line breaks where readings are missing (three hours, or six
      // times the usual spacing), so an outage never looks like a steady change.
      const spacing = points.slice(1).map((p, i) => p.t - points[i].t).sort((a, b) => a - b);
      const maxGapMs = options.maxGapMs ?? Math.max(3 * 3600000, 6 * (spacing[spacing.length >> 1] || 0));
      for (const line of lines) {
        svgNode(svg, "path", {
          d: line.points.map((p, i) => {
            const move = i === 0 || p.t - line.points[i - 1].t > maxGapMs;
            return `${move ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}${move ? " l0,0" : ""}`;
          }).join(" "),
          fill: "none", stroke: line.color, "stroke-width": options.tall ? 2 : 1.5, "stroke-linejoin": "round", "stroke-linecap": "round",
        });
      }

      // 2026-12-17: horizontal threshold lines (the reminder line). Labelled at the left: the line it warns about
      // arrives from the upper left and ends at the lower right.
      for (const r of refLines) {
        svgNode(svg, "line", { x1: padL, x2: width - padR, y1: y(r.v), y2: y(r.v), stroke: "#ffad39", "stroke-width": 1.5, "stroke-dasharray": "6,4" });
        text({ x: padL + 4, y: y(r.v) - 5 }, r.label, "#ffad39");
      }

      const dot = (attributes) => svgNode(svg, "circle", { fill: color, stroke: "#17212b", "stroke-width": 2, ...attributes });
      dot({ cx: x(last.t), cy: y(last.v), r: 5 });
      if (last.v2 != null) dot({ cx: x(last.t), cy: y(last.v2), r: 5, fill: second.color });
      const crosshair = svgNode(svg, "line", { y1: padT, y2: bottom, class: "chart-crosshair", opacity: 0 });
      const hoverDot = dot({ r: 5, opacity: 0 });
      const secondDot = second && dot({ r: 5, opacity: 0, fill: second.color });

      const nearest = (t) => {
        let lo = 0, hi = points.length - 1;
        while (lo < hi) {
          const mid = (lo + hi) >> 1;
          if (points[mid].t < t) lo = mid + 1; else hi = mid;
        }
        return lo > 0 && t - points[lo - 1].t < points[lo].t - t ? points[lo - 1] : points[lo];
      };
      chart.snap = (clientX) => {
        const at = tMin + ((clientX - svg.getBoundingClientRect().left - padL) / plotW) * tSpan;
        const t = Math.max(tMin, Math.min(tMax, at)), p = nearest(t);
        return Math.abs(p.t - t) > maxGapMs ? t : p.t;
      };
      chart.show = (t, pointed) => {
        const p = nearest(t);
        const missing = Math.abs(p.t - t) > maxGapMs;
        const values = missing ? [] : [formatHistoryValue(p.v, unit), formatHistoryValue(p.v2, unit)];
        const value = missing ? "No reading" : second ? lines.map((line, i) => line.label + " " + values[i]).join(" · ") : values[0];
        const detail = !missing && options.detail ? options.detail(p) : "";
        crosshair.setAttribute("x1", x(t));
        crosshair.setAttribute("x2", x(t));
        crosshair.setAttribute("opacity", 1);
        hoverDot.setAttribute("cx", x(p.t));
        hoverDot.setAttribute("cy", y(p.v));
        hoverDot.setAttribute("opacity", missing ? 0 : 1);
        if (second) {
          writeHistoryLegend(name, lines, values);
          secondDot.setAttribute("cx", x(p.t));
          secondDot.setAttribute("cy", y(p.v2 ?? p.v));
          secondDot.setAttribute("opacity", missing || p.v2 == null ? 0 : 1);
        }
        writeHistoryReadout(name, second && !missing ? "" : value, formatHistoryTime(missing ? t : p.t) + (detail ? " · " + detail : ""));
        tooltip.style.opacity = pointed ? 1 : 0;
        if (!pointed) return;
        tooltip.querySelector(".tt-value").textContent = value + (detail ? " · " + detail : "");
        tooltip.querySelector(".tt-time").textContent = formatHistoryTime(missing ? t : p.t);
        const half = tooltip.offsetWidth / 2;
        tooltip.style.left = Math.max(half, Math.min(width - half, x(t))) + "px";
        tooltip.style.top = (missing ? padT + plotH / 2 : Math.max(padT + 44, y(p.v))) + "px";
      };
      chart.clear = () => {
        crosshair.setAttribute("opacity", 0);
        hoverDot.setAttribute("opacity", 0);
        tooltip.style.opacity = 0;
        if (second) {
          secondDot.setAttribute("opacity", 0);
          writeHistoryLegend(name, lines, options.latestText ? [] : [formatHistoryValue(last.v, unit), formatHistoryValue(last.v2, unit)]);
        }
        writeHistoryReadout(name, options.latestText || (second ? "" : formatHistoryValue(last.v, unit)), formatHistoryTime(last.t));
      };
      chart.clear();
    }

    for (const wrap of document.querySelectorAll("#historyView .chart-wrap")) {
      const svg = wrap.querySelector("svg.chart");
      const name = svg.id.replace(/^history|Chart$/g, "");
      const point = (event) => {
        const chart = historyCharts.get(name);
        if (!chart?.snap || !chart.show) return;
        const t = chart.snap(event.clientX);
        // A finger covers the tooltip, so touch reads the values in the chart headers instead.
        for (const other of historyCharts.values()) other.show?.(t, other === chart && event.pointerType === "mouse");
      };
      const leave = () => { for (const chart of historyCharts.values()) chart.clear?.(); };
      svg.addEventListener("pointerdown", point);
      svg.addEventListener("pointermove", point);
      svg.addEventListener("pointerleave", leave);
      svg.addEventListener("pointercancel", leave);
      // Drawn on the next frame: drawing can change the height of the box being observed.
      new ResizeObserver(() => requestAnimationFrame(() => {
        const chart = historyCharts.get(name);
        if (chart && Math.round(wrap.clientWidth) !== chart.width) drawHistoryChart(name);
      })).observe(wrap);
    }

    // The plant and range last looked at, remembered in this browser.
    const HISTORY_SENSOR_STORAGE_KEY = "historySensor.v1";
    const HISTORY_RANGE_STORAGE_KEY = "historyRange.v1";
    try {
      const saved = localStorage.getItem(HISTORY_RANGE_STORAGE_KEY);
      if (saved && [...$("historyRangeSelect").options].some((o) => o.value === saved)) $("historyRangeSelect").value = saved;
    } catch (err) { /* private-browsing etc - fine to keep the default */ }

    function rememberHistoryView() {
      try {
        localStorage.setItem(HISTORY_SENSOR_STORAGE_KEY, $("historySensorSelect").value);
        // Not "Choose dates": the dates themselves are not kept, so it would reopen on nothing.
        if ($("historyRangeSelect").value !== "custom") localStorage.setItem(HISTORY_RANGE_STORAGE_KEY, $("historyRangeSelect").value);
      } catch (err) { /* persistence is optional */ }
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
      let wanted = select.value;
      try { wanted = wanted || localStorage.getItem(HISTORY_SENSOR_STORAGE_KEY); } catch (err) { /* persistence is optional */ }
      const html = options.map(([id, label]) => `<option value="${Number(id)}">${escapeHtml(label)}</option>`).join("");
      if (select.lastHtml !== html) {   // rebuilding an open list would close it
        select.lastHtml = html;
        select.innerHTML = html;
      }
      if (wanted && options.some(([id]) => String(id) === String(wanted))) select.value = wanted;
    }

    // The edge function probes the selected window's row count before downloading its
    // payload and returns at most 2400 evenly spaced readings. Sparse windows keep every
    // row; dense windows (such as Alocasia GP's >100k-row week) return one row out of every
    // N. 2400 is more than two points per pixel on the widest chart here, so transmitting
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

    let lastHistoryView = "";

    // Nothing to show for this plant and range: never leave the previous plant's charts under its name.
    function clearHistory(message) {
      $("historyNotice").textContent = message;
      $("historyView").classList.remove("loading");
      lastHistoryView = "";
      document.querySelectorAll("#historyView .chart-wrap").forEach((wrap) => wrap.closest("section").classList.add("hidden"));
      updateHistoryGroups();
    }

    async function loadHistoryInner(isCurrent) {
      populateHistorySensorSelect();
      const sensor = $("historySensorSelect").value;
      if (!sensor) return clearHistory("No plants yet. Add one in Setup.");

      // Custom dates are extra, alongside the hour presets, not a replacement - the API still
      // only understands "sinceHours back from now" plus an optional untilMs upper bound, so
      // a custom start date gets converted into however many hours back from *now* it is.
      let hours, untilMs = null, startMs = null;
      if ($("historyRangeSelect").value === "custom") {
        const startVal = $("historyCustomStart").value;
        const endVal = $("historyCustomEnd").value;
        if (!startVal || !endVal) {
          $("historyNotice").textContent = "Pick a start and an end date.";
          return;
        }
        startMs = new Date(startVal + "T00:00:00").getTime();
        // End date is inclusive through the end of that day, not just midnight at its start.
        untilMs = new Date(endVal + "T23:59:59.999").getTime();
        if (!Number.isFinite(startMs) || !Number.isFinite(untilMs) || untilMs < startMs) {
          $("historyNotice").textContent = "The end date must be on or after the start date.";
          return;
        }
        hours = Math.max(1, Math.ceil((Date.now() - startMs) / 3600_000));
      } else {
        hours = $("historyRangeSelect").value;
      }
      rememberHistoryView();
      const now = Date.now();
      const from = startMs ?? now - hours * 3600000;
      const until = Math.min(untilMs || now, now);
      const key = [claimInfo?.receiverId, sensor, hours, untilMs, Math.floor(now / 3600000)].join("|");
      const includeDrying = dryingCache?.key !== key;
      let dryingSeries = includeDrying ? null : dryingCache.series;
      let waterLeftSeries = includeDrying ? null : dryingCache.waterLeft;
      let markSeries = includeDrying ? null : dryingCache.marks;
      // A new plant or range dims the charts until its readings arrive; the timed refresh of the same view does not.
      const view = [claimInfo?.receiverId, sensor, $("historyRangeSelect").value, startMs, untilMs].join("|");
      if (view !== lastHistoryView) {
        $("historyView").classList.add("loading");
        $("historyNotice").textContent = "Loading...";
      }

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
          if (!response.ok || !body.ok) return clearHistory("History is unavailable: " + (body.error || "HTTP " + response.status));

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
        if (!rows.length) return clearHistory("No readings from this plant in this time range.");
        let historySummary = sampleEvery > 1 && totalReadings != null
          ? `${rows.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (sampled every ${sampleEvery})`
          : `${rows.length.toLocaleString()} readings`;
        if (truncated) historySummary += ". Older readings in this range were not loaded.";
        $("historyNotice").textContent = historySummary;
        // `moisture` is the receiver-derived measurement as received (raw_battery_mv alongside it from migration 032
        // on). The charts plot these, not the receiver's stored display_moisture/battery_percent.
        lastHistoryRows = rows;
        lastHistorySensor = Number(sensor);
        lastHistoryView = view;
        // The shared axis runs from the first reading in the selected range (so a probe newer than the range, or "All
        // time", leaves no blank left side) to the end of the range. The last reading can be a moment past `until`:
        // that was this browser's clock before the fetch, and received_at is the server's.
        historyTimeRange = {
          from: new Date(rows[0].received_at).getTime(),
          until: Math.max(until, new Date(rows[rows.length - 1].received_at).getTime()),
        };
        renderHistoryFromCache();
        if (Array.isArray(dryingSeries)) dryingCache = { key, series: dryingSeries, waterLeft: waterLeftSeries, marks: markSeries };
        const { from: axisFrom, until: axisUntil } = historyTimeRange;
        renderWaterLeftHistory(waterLeftSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        renderDryingHistory(dryingSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        $("historyView").classList.remove("loading");
      } catch (err) {
        if (!isCurrent()) return;
        const message = /fetch|network|load failed/i.test(err.message) ? "Could not reach the cloud. History needs this device to be online." : "History is unavailable: " + err.message;
        // A failed refresh of what is already on screen keeps it there.
        if (view === lastHistoryView) $("historyNotice").textContent = message;
        else clearHistory(message);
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
  if (text) $("householdName").textContent = "Display Center";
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
  $("householdName").textContent = config?.title || row?.household_name || "Display Center";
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
    // The same refresh as the receiver's History tab, skipped while the page is in the background.
    setInterval(() => {
      if (!document.hidden && !historyLoadInFlight) loadHistory();
    }, 120000);
  } catch (error) {
    showHouseholdNotice("Could not load the household: " + (error.message || String(error)));
  }
})();

if ("serviceWorker" in navigator && window.isSecureContext) {
  navigator.serviceWorker.register("sw.js").catch(() => {});
}
