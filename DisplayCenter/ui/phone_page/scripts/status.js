// Status page. The hosted Plants page uses this file as it is.
// 0-100 is exactly the historical dry-to-wet range, same as it has always been - 0 at
// the driest ever learned, 100 at the wettest. Unlike the old version, this does NOT
// clamp below zero: a reading drier than anything on record keeps counting down as a
// negative number instead of pinning at 0 forever, so "how much drier than ever before"
// stays visible. Still clamped at 100 on top - "more than fully watered" isn't
// meaningful. Mirrors moisturePercent() in the receiver's src/watering/WaterVerdict.h exactly.
const pct = (value, dry, wet) => {
  if (value == null || wet === dry) return null;
  return Math.min(100, Math.round((value - dry) * 100 / (wet - dry)));
};
const batteryFillClass = (p) => p == null ? "muted" : p < 25 ? "danger" : p < 50 ? "warn" : "";
// 0 is the watering-line inflection point - literally the driest this sensor has ever
// recorded (pct()'s own zero), not a padded-above-dry cue. 0-100 (the entire learned
// dry-to-wet range) is normal, unchanged from how it has always displayed. Crossing
// below 0 means "drier than ever observed", which is why color/alerts only escalate
// there: MOISTURE_DANGER_PCT is the overdue boundary - red and actually flashing (see
// .fill.danger's animation), not just a warning. MOISTURE_BAR_NEGATIVE_WIDTH_PCT is a
// display-layout constant, not an alert threshold - see barPercent() below. Mirrors the
// physical display's waterVerdict()/slotNeedsBlink()/moistureBarPercent() exactly - see
// tests/verify_moisture_alert_thresholds.mjs.
const MOISTURE_WATER_LINE_PCT = 0;
const MOISTURE_DANGER_PCT = -21;
const MOISTURE_BAR_NEGATIVE_WIDTH_PCT = 30;
const moistureFillClass = (p) => p == null ? "muted" : p <= MOISTURE_DANGER_PCT ? "danger" : p < MOISTURE_WATER_LINE_PCT ? "warn" : "";
// The bar can't render negative width, so 0-100 (pct()'s unchanged dry-to-wet range)
// occupies the right (100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT)% of the bar's width; the
// left MOISTURE_BAR_NEGATIVE_WIDTH_PCT% is a fixed, finite strip for the open-ended
// negative range to render into before the bar goes fully empty ("goes off the end of
// the bar and can't be displayed anymore") - the number itself (pct()) stays unclamped.
// Mirrors moistureBarPercent() in CardUi.h exactly.
const barPercent = (p) => {
  if (p == null) return 0;
  const positiveSpan = 100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT;
  return Math.max(0, Math.min(100, MOISTURE_BAR_NEGATIVE_WIDTH_PCT + (p * positiveSpan) / 100));
};

// Writes markup only when it changed. The status cards are rebuilt on every 3 s poll; replacing identical markup
// would restart the overdue flash, drop keyboard focus and clear a text selection each time.
function setHtml(element, html) {
  if (element.lastHtml === html) return;
  element.lastHtml = html;
  element.innerHTML = html;
}

// Calendar-day phrasing for autoCal.lastWateredAtMs - informational only (see
// receiver-snapshot's deriveAutoCal). The "overdue"/predicted-interval alerting this
// used to feed was removed 2026-08-17 (see docs/STATUS_HANDOFF.md): the product's
// whole point is moisture-based alerting, not a calendar prediction, so this is now
// just a nice-to-have stat, never a color/danger signal.
//
// Deliberately compares calendar dates, not "was this within the last 24h" - watering
// at 11pm and checking at 9am the next morning is only ~10 hours ago but is clearly
// "yesterday", not "today". A rolling-hours calculation (what this replaced) gets that
// wrong right up to the 24h mark regardless of where midnight actually fell. This can
// only be done client-side: the server has no idea what timezone the viewer is in.
function wateredAgoText(lastWateredAtMs) {
  if (lastWateredAtMs == null || lastWateredAtMs < 0) return null;
  const startOfDay = (ms) => {
    const d = new Date(ms);
    d.setHours(0, 0, 0, 0);
    return d.getTime();
  };
  const dayDiff = Math.round((startOfDay(Date.now()) - startOfDay(lastWateredAtMs)) / 86400000);
  if (dayDiff <= 0) return "watered today";
  if (dayDiff === 1) return "watered yesterday";
  return "watered " + dayDiff + "d ago";
}

// 2026-12-17: the card's watering timer in whole days (1-60), or null: the moisture rule decides.
function waterDaysFor(card) {
  const days = Number(card?.moisture?.waterDays);
  return Number.isFinite(days) && days > 0 ? Math.max(1, Math.min(60, Math.round(days))) : null;
}

// Hours to the next watering for a card on the timer, from the last detected watering; null when
// that is not known or the time is up.
function waterTimerHoursLeft(days, autoCal) {
  let sinceH = null;
  if (autoCal.lastWateredAtMs != null && autoCal.lastWateredAtMs > 0) sinceH = (Date.now() - autoCal.lastWateredAtMs) / 3600000;
  else if (autoCal.daysSinceLastWatering != null && autoCal.daysSinceLastWatering >= 0) sinceH = autoCal.daysSinceLastWatering * 24;
  if (sinceH == null) return null;
  const left = days * 24 - sinceH;
  return left > 0 ? left : null;
}

const plural = (n, word) => n + " " + word + (n === 1 ? "" : "s");

// "just now", "10 min", "3 h", "2 days"
function formatAge(ms) {
  const minutes = Math.max(0, Number(ms)) / 60000;
  if (minutes < 1) return "just now";
  if (minutes < 60) return Math.floor(minutes) + " min";
  if (minutes < 48 * 60) return Math.floor(minutes / 60) + " h";
  return Math.floor(minutes / 1440) + " days";
}
const agoText = (ms) => formatAge(ms) + (Number(ms) < 60000 ? "" : " ago");

// What one card says. The states and their order are the physical display's (readCardMoisture() in CardUi.h),
// so the two never disagree about a plant.
function plantState(card) {
  const reading = readings[card.sensor] || {};
  const autoCal = reading.autoCal || null;
  const autoEnabled = Boolean(card.moisture?.auto);
  // Not learned yet? No percent, colour or advice: a manual range is not this pot's. With automatic learning off,
  // the card's own dry and wet readings are the range.
  const autoReady = Boolean(autoEnabled && autoCal && autoCal.ready);
  const learning = autoEnabled && !autoReady;
  const dry = autoReady ? autoCal.dryBound : Number(card.moisture?.dry ?? card.dry ?? 120);
  const wet = autoReady ? autoCal.wetBound : Number(card.moisture?.wet ?? card.wet ?? 175);
  // The receiver decides what is too old to act on (moistureStale(), which ignores failed measurements).
  const stale = reading.moistureStale === true;
  // An MSV4 probe's answer is the receiver's own: "ok", "water now" or "overdue", with its water left. Without one
  // (older probes, a manual range, a receiver from before 2026-12-25) it is where the reading lies in that range.
  const verdict = autoReady && !stale ? autoCal.verdict || null : null;
  const percent = stale || learning ? null : verdict ? autoCal.waterLeft ?? null : pct(reading.moisture, dry, wet);
  const region = autoReady && autoCal.region === true;
  const waterNow = region && (verdict ? verdict !== "ok" : percent != null && percent < MOISTURE_WATER_LINE_PCT);
  const tone = verdict ? { ok: "", overdue: "danger" }[verdict] ?? "warn" : moistureFillClass(percent);
  const timerDays = waterDaysFor(card);
  const state = { value: "", word: true, caption: "", notes: [], known: Boolean(verdict) || percent != null, waterNow, stale, bar: null, region, tone };

  if (reading.moisture == null) {
    state.value = "Waiting";
    state.notes.push("No reading since the receiver started. Probes report about every 10 minutes.");
  } else if (stale) {
    state.value = "No reading";
    state.notes.push(reading.sensorFault ? "The probe reports a sensor fault"
      : reading.moistureAgeMs - reading.ageMs > 60000 ? "Last good reading " + agoText(reading.moistureAgeMs)
      : "The probe is out of range or its battery is empty");
  } else if (autoEnabled && !autoReady && autoCal?.outOfSoil === true) {
    state.value = "Not in soil";
    state.notes.push("Put the probe in the pot to start");
  } else if (autoEnabled && !autoReady && autoCal?.uncertain === true) {
    state.value = "Uncertain";
    state.notes.push("Clears by itself about 10 minutes after a restart, or at the next watering.");
  } else if (learning) {
    state.value = "Learning";
    state.notes.push("Getting to know this pot. Water it soon after the probe goes in.");
  } else {
    const wateredNote = autoReady ? wateredAgoText(autoCal.lastWateredAtMs) : null;
    const hoursLeft = timerDays && region && !waterNow ? waterTimerHoursLeft(timerDays, autoCal) : null;
    // MSV4: the bar is water left itself, 0 to 100, with the reminder where the card's own setting puts it. When the
    // reminder is on, a learned range carries only that, so there is a number only with the receiver's own answer.
    const line = Number(reading.moistureScale) === 4 && region ? Number(autoCal.waterLeftLine) || null : null;
    const left = verdict || !waterNow ? percent : null;
    if (hoursLeft != null) {
      state.value = hoursLeft < 24 ? plural(Math.max(1, Math.ceil(hoursLeft)), "hour") : plural(Math.round(hoursLeft / 24), "day");
      state.caption = "until watering";
      state.bar = { width: 100 * hoursLeft / (timerDays * 24) };
    } else if (waterNow) {
      state.value = "Water now";
      if (line && left != null) state.caption = left + "% left";
      if (autoCal.soonerThanUsual === true) state.notes.push("Sooner than usual");
    } else if (autoReady && percent != null) {
      state.value = percent + "%";
      state.word = false;
      state.caption = Number(reading.moistureScale) === 4 ? "water left" : "moisture";
    } else if (verdict) {
      state.value = "Waiting";   // a timer right after a restart: its days are not known yet
    } else {
      state.value = String(reading.moisture);
      state.word = false;
      state.caption = "moisture reading";
    }
    if (line) state.bar = { width: left ?? 0, line };
    if (wateredNote) state.notes.push(wateredNote);
    if (timerDays) state.notes.push("Timer: every " + plural(timerDays, "day"));
    else if (line && !waterNow) state.notes.push("Reminder at " + line + "%");
    if (autoReady && autoCal.dryBoundTrendingLower) state.notes.push("Its driest readings keep getting lower. Worth a look.");
  }
  // Nothing to draw: no reading, still learning, or a timer that has run out.
  if (!state.bar && (percent == null || Number(reading.moistureScale) === 4)) state.bar = { width: autoReady || percent == null ? 0 : percent };
  // An older probe's bar keeps the physical display's layout: a strip below the watering line for "drier than
  // the line", because its percent counts down past zero.
  if (!state.bar) state.bar = { width: barPercent(percent), line: MOISTURE_BAR_NEGATIVE_WIDTH_PCT, range: region };
  state.steady = autoCal?.soonerThanUsual === true;
  return state;
}

// guide: where research puts watering for this plant type, marked under an MSV4 probe's bar. The bar is water left there, 0 to 100.
function moistureBar(state, guide) {
  const { width, line, range } = state.bar;
  const rangeLow = barPercent(MOISTURE_DANGER_PCT);
  return `<div class="bar"><div class="fill ${state.tone}${state.steady ? " steady" : ""}" style="width:${width.toFixed(1)}%"></div>` +
    (line == null ? "" : `<div class="water-line" style="left:${line}%"></div>`) + "</div>" +
    (range ? `<div class="water-now-range"><span style="left:${rangeLow}%;width:${barPercent(MOISTURE_WATER_LINE_PCT) - rangeLow}%"></span></div>` : "") +
    (guide && line != null && !range ? `<div class="guide-range"><span style="left:${guide[0]}%;width:${guide[1] - guide[0]}%"></span></div>` : "");
}

const cardName = (card) => card.plant || card.label || "Probe " + card.sensor;

function renderStatus() {
  if (!config) return;
  const states = config.cards.map((card) => ({ card, state: plantState(card), reading: readings[card.sensor] || {} }));
  setHtml($("statusGrid"), states.map(({ card, state, reading }) => {
    const battery = reading.batteryPercent == null ? null : Number(reading.batteryPercent);
    const batteryClass = batteryFillClass(battery);
    const alert = state.waterNow ? state.tone : "";
    const notes = state.notes.join(" · ");
    const waterLeftScale = Number(reading.moistureScale) === 4;
    const left = waterLeftScale && !state.word ? parseInt(state.value, 10) : null;
    return `
      <article class="card ${alert}">
        <div class="card-head">
          <button type="button" class="name" data-sensor="${escapeAttr(card.sensor ?? "")}"><span>${escapeHtml(cardName(card))}</span></button>
          <div class="meta">${reading.ageMs == null ? "Probe " + escapeHtml(card.sensor ?? "-") : escapeHtml(agoText(reading.ageMs))}</div>
          <div class="level"><strong class="${state.word ? "word" : ""}">${escapeHtml(state.value)}</strong>${state.caption ? `<span>${escapeHtml(state.caption)}</span>` : ""}</div>
          ${artPreview(card.art || "sprout_pot", "art")}
        </div>
        ${moistureBar(state, waterLeftScale ? findPlantType(card.plantType)?.probe : null)}
        ${notes ? `<div class="notice">${escapeHtml(notes.charAt(0).toUpperCase() + notes.slice(1))}</div>` : ""}
        ${plantGuideHtml(card, reading, left)}
        <div class="card-foot">
          <span class="battery"><i class="${batteryClass}" style="width:${battery ?? 0}%"></i></span>
          <span class="${batteryClass === "danger" ? "low" : ""}">${battery == null ? "Battery unknown" : batteryClass === "danger" ? "Battery low, " + battery + "%" : "Battery " + battery + "%"}</span>
        </div>
      </article>
    `;
  }).join(""));

  const named = (list) => list.map(({ card }) => cardName(card)).join(", ");
  const thirsty = states.filter(({ state }) => state.waterNow);
  const silent = states.filter(({ state }) => state.stale);
  const heard = states.some(({ reading }) => reading.moisture != null);
  const known = states.some(({ state }) => state.known);
  const summary = $("statusSummary");
  summary.classList.toggle("warn", thirsty.length > 0);
  setHtml(summary, !states.length ? "No plants yet<small>Add one in Setup.</small>"
    : (thirsty.length ? "Water now: " + escapeHtml(named(thirsty))
      : known ? "Nothing needs water right now" : heard ? "No watering advice yet" : "Waiting for the probes") +
      (silent.length ? `<small>No recent reading from ${escapeHtml(named(silent))}</small>` : ""));
}
