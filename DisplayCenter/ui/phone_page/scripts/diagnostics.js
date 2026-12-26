function renderDiagnostics() {
  if (!config) return;
  const cards = config.cards.filter((card) => card.sensor);
  const seen = new Set(cards.map((card) => Number(card.sensor)));
  Object.values(readings).forEach((reading) => {
    if (!seen.has(Number(reading.sensor))) cards.push({ sensor: reading.sensor, plant: "Not on a card" });
  });
  setHtml($("diagnosticsList"), cards.map((card) => diagnosticCard(card, readings[card.sensor])).join("") ||
    `<p class="notice">No probes heard yet.</p>`);
}

function diagnosticCard(card, reading) {
  const head = (quality) => `
      <div class="diag-head">
        <div class="diag-title">${escapeHtml(cardName(card))}<small>Probe ${escapeHtml(card.sensor)}</small></div>
        <span class="pill ${quality.className}">${quality.label}</span>
      </div>`;
  if (!reading) return `<article class="panel">${head({ label: "Not heard yet", className: "" })}</article>`;
  const missed = Number(reading.missedTotal ?? 0);
  const mv = Number(reading.raw?.batteryMv);
  const quality = reading.sensorFault ? { label: "Sensor fault", className: "bad" }
    : reading.moistureStale ? { label: "Silent", className: "bad" } : signalQuality(Number(reading.rssi));
  // Heard, but its last good measurement is older than its last packet: it is repeating or failing.
  const repeat = reading.measurementAgeMs != null && (reading.measurementAgeAtLeast || reading.measurementAgeMs - reading.ageMs > 60000)
    ? `<p class="notice" style="margin-top:8px">Last new measurement ${reading.measurementAgeAtLeast ? "over " : ""}${escapeHtml(agoText(reading.measurementAgeMs))}</p>` : "";
  return `
    <article class="panel">${head(quality)}
      <div class="diag-grid">
        ${diagCell("Signal", reading.rssi == null ? "--" : reading.rssi + " dBm")}
        ${diagCell("Last heard", formatAge(reading.ageMs))}
        ${diagCell("Battery", mv > 0 ? (mv / 1000).toFixed(2) + " V" : reading.batteryPercent == null ? "--" : reading.batteryPercent + "%")}
        ${diagCell("Missed", missed + " of " + (Number(reading.received ?? 0) + missed))}
      </div>${repeat}
    </article>
  `;
}

function diagCell(label, value) {
  return `<div><div class="diag-value">${escapeHtml(value)}</div><div class="diag-label">${label}</div></div>`;
}

function signalQuality(rssi) {
  if (!Number.isFinite(rssi)) return { label: "No data", className: "" };
  if (rssi >= -75) return { label: "Strong", className: "good" };
  if (rssi >= -90) return { label: "Usable", className: "warn" };
  return { label: "Weak", className: "bad" };
}

// The receiver's own state, read when Diagnostics opens. /bench-data is the one small answer that carries the
// receiver's clock (nowMs), which turns the cloud's "milliseconds after boot" times into ages.
async function loadReceiver() {
  const read = async (path) => { try { return await getJson(path); } catch (error) { return {}; } };
  const device = await read("/device");
  const cloud = await read("/cloud");
  const wifi = await read("/wifi");
  const clock = await read("/bench-data");
  const upload = cloud.upload || {};
  const sinceBoot = (ms) => (Number(clock.nowMs) - Number(ms) + 4294967296) % 4294967296;   // millis() wraps at 2^32
  const uploaded = Number(upload.lastSuccessMs) > 0 && Number.isFinite(clock.nowMs) ? sinceBoot(upload.lastSuccessMs) : null;
  const health = device.health || {};
  const meta = config?._meta || {};
  const kb = (bytes) => Math.round(Number(bytes) / 1024) + " KB";
  const facts = [
    ["Software", (device.build || "--").replace(/^Treebeard runtime build /, "")],
    ["WiFi", wifi.connectedSsid ? `${wifi.connectedSsid}, ${wifi.rssi} dBm` : "Not connected"],
    ["Address", wifi.ip ? "http://" + wifi.ip : "--"],
    ["Cloud", !cloud.enabled ? "Not set up yet" : uploaded == null ? "No upload yet" : "Last upload " + agoText(uploaded)],
    ["Waiting to upload", plural(Number(upload.historyQueue?.queued ?? 0), "reading")],
    ["Free memory", health.freeHeapNowBytes ? `${kb(health.freeHeapNowBytes)}, lowest ${kb(health.minFreeHeapEverBytes)}` : "--"],
    ["Last restart", health.resetReason || "--"],
    ["Settings", `Version ${meta.version ?? "--"}, from ${meta.updatedBy === "receiver-local" ? "this page" : meta.updatedBy || "unknown"}`],
  ];
  setHtml($("receiverFacts"), facts.map(([name, value]) => `<dt>${name}</dt><dd>${escapeHtml(value)}</dd>`).join(""));
  $("cloudNotice").textContent = [
    cloud.enabled === false ? "Cloud upload sets itself up once the receiver is on home WiFi." : "",
    upload.lastError ? "Last upload problem: " + upload.lastError + "." : "",
    cloud.configPull?.lastError ? "Last settings check: " + cloud.configPull.lastError + "." : "",
  ].filter(Boolean).join(" ");
}

$("receiverRefreshButton").addEventListener("click", loadReceiver);
