// History page: which charts it shows, and loading them. The hosted History page uses this file as it is.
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

function renderWaterLeftHistory(series, isMsv4, from, until, markers) {
  $("historyWaterLeftSection").classList.toggle("hidden", !isMsv4);
  if (!isMsv4) return;
  const points = (series || []).filter(p => p.t >= from && p.t <= until);
  const line = reminderLineFor(lastHistorySensor);
  $("historyReminderHelp").textContent = line == null
    ? "This plant is on a watering timer. Its reminder counts days since watering, not water left."
    : "The dashed line is the reminder. The receiver says WATER NOW at " + line + "% or less, and keeps saying it until watering. This chart can differ slightly from the card because it uses uploaded readings.";
  renderHistoryChart("WaterLeft", points, HISTORY_COLORS.water, "%", {
    maxGapMs: 3600000, markers, tank: true, tall: true, dayTicks: true,
    refLines: line == null ? [] : [{ v: line, label: "Reminder " + line + "%" }],
    emptyText: series == null ? "Water left is unavailable right now." : "No estimate yet. A new probe needs at least 12 hours in soil.",
  });
}

// The fall between two 24 h medians of soil C over the fastest such fall this cycle (slope.ts slopeHourly ratio).
// Informational since 2026-12-24: the reminder is the water-left line above, so this chart has no threshold and no
// WATER NOW marks.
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
// historyRequestId guards against a stale response clobbering a fresh one: the timed
// auto-refresh and a tab-switch-triggered call can overlap, and
// pagination time varies, so an older call can resolve AFTER a newer one and would
// otherwise blindly overwrite the chart it just rendered with out-of-date rows. Each
// call captures its own id and checks it's still current before touching the DOM;
// a superseded call just quietly stops.
let historyRequestId = 0;
// Set for the duration of any in-flight loadHistory() call (any caller - tab open,
// sensor/range change, or the timed auto-refresh), cleared only by whichever call
// is still current when it finishes. A wide range (14-30 days) can take many sequential
// Supabase pages to walk and may outlast the timer; without this flag the auto-refresh timer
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
