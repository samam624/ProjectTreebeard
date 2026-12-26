// ================================================================ Bench tab =====
//
// MSV3 bring-up probes, read from /bench-data. See the #benchView comment for why this data
// source is kept strictly separate from /data and the `readings` map.
//
// Everything presentational lives here rather than in firmware: digit grouping, the demo
// baseline/delta, age formatting. The firmware serves raw observables and holds no per-viewer
// UI state, so two people can have different baselines set at the same time.
const BENCH_POLL_MS = 500;
let benchTimer = null;
let benchSelected = null;
let benchSending = false;
let benchFailures = 0;
// Demo baselines, keyed by sensor id. Deliberately browser-only and lost on reload: "Zero" is
// a presentation aid, not a measurement, and must never look like one.
const benchBaselines = {};

function startBenchPolling() {
  if (benchTimer !== null) return;
  loadBench();
  benchTimer = setInterval(loadBench, BENCH_POLL_MS);
}

function stopBenchPolling() {
  if (benchTimer === null) return;
  clearInterval(benchTimer);
  benchTimer = null;
}

const benchGroup = (n) => Number(n).toLocaleString("en-US");

function benchAge(ms) {
  if (ms < 1000) return "now";
  if (ms < 60000) return Math.round(ms / 1000) + "s";
  return Math.round(ms / 60000) + "m";
}

const benchStat = (label, value) =>
  `<div class="bench-stat"><b>${value}</b><span>${label}</span></div>`;

function renderBench(data) {
  const probes = data.probes || [];
  const list = $("benchList");

  if (!probes.length) {
    list.innerHTML =
      '<section class="panel"><div class="notice">No bring-up probe is advertising. ' +
      'Connect one over USB and enter <code>bench on</code> on its serial console.</div></section>';
    return;
  }

  // Default selection: the freshest live probe, else the freshest of any kind. Recomputed
  // whenever the current selection leaves the air so the tab never sits on a dead card.
  if (benchSelected === null || !probes.some((p) => p.sensorId === benchSelected)) {
    benchSelected = probes.slice().sort((a, b) => {
      if (a.liveMode !== b.liveMode) return a.liveMode ? -1 : 1;
      return a.ageMs - b.ageMs;
    })[0].sensorId;
  }

  list.innerHTML = probes.map((p) => {
    const dot = p.liveMode && p.fresh
      ? "bench-dot live"
      : (p.fresh ? "bench-dot" : "bench-dot stale");

    // readingValid false means the probe advertised a placeholder, not a measurement, and the
    // firmware omits fdcCounts entirely in that case. Never render 0 as a count.
    const count = p.readingValid
      ? `<div class="bench-count">${benchGroup(p.fdcCounts)}</div>`
      : '<div class="bench-count novalue">-- no reading</div>';

    let delta = '<div class="bench-delta">&nbsp;</div>';
    const base = benchBaselines[p.sensorId];
    if (p.readingValid && base !== undefined) {
      const d = p.fdcCounts - base.counts;
      // A delta across a mux change compares two different measurements. Say so rather than
      // presenting it as a moisture swing.
      const muxNote = (base.muxCode !== undefined && p.muxCode !== undefined &&
                       base.muxCode !== p.muxCode) ? " (mux changed)" : "";
      const sign = d < 0 ? "−" : "+";
      delta = `<div class="bench-delta${d < 0 ? " neg" : ""}">${sign}${benchGroup(Math.abs(d))}${muxNote}</div>`;
    }

    const tempText = p.boardTempC === undefined ? "--" : `${p.boardTempC.toFixed(2)} °C`;
    const statusText = p.fdcStatus === undefined
      ? "?"
      : "0x" + p.fdcStatus.toString(16).toUpperCase().padStart(4, "0");
    const stats =
      benchStat("battery", `${benchGroup(p.batteryMv)} mV${p.charging ? " ⚡" : ""}`) +
      benchStat("board temp", tempText) +
      benchStat("mux", p.muxCode === undefined ? "?" : String(p.muxCode)) +
      benchStat("fdc status", statusText) +
      benchStat("rssi", `${p.rssi} dBm`) +
      benchStat("wake", benchGroup(p.wake)) +
      benchStat("packets", benchGroup(p.received)) +
      benchStat("last seen", benchAge(p.ageMs));

    const badges =
      `<span class="bench-badge">${p.liveMode ? "LIVE" : "idle"}</span>` +
      (p.otaPowerOk ? '<span class="bench-badge">OTA gate open</span>' : "") +
      (p.formatVersion === 0 ? '<span class="bench-badge">old firmware</span>' : "");

    const actions =
      `<button type="button" class="ghost" data-act="zero"${p.readingValid ? "" : " disabled"}>Zero</button>` +
      `<button type="button" class="ghost" data-act="clear"${base === undefined ? " disabled" : ""}>Clear</button>` +
      `<button type="button" data-act="identify"${benchSending ? " disabled" : ""}>${benchSending ? "Sending..." : "Identify LED"}</button>`;

    return `<section class="panel bench-card" data-id="${p.sensorId}">` +
      `<div class="bench-top"><div class="bench-id"><span class="${dot}"></span>Probe #${p.sensorId}${badges}</div></div>` +
      count + delta +
      `<div class="bench-stats">${stats}</div>` +
      `<div class="bench-actions">${actions}</div>` +
    `</section>`;
  }).join("");
}

// One delegated listener on a container that is rebuilt twice a second. Per-card listeners
// would be re-attached on every poll and leak.
$("benchList").addEventListener("click", (event) => {
  const button = event.target.closest("button");
  const card = event.target.closest(".bench-card");
  if (!card) return;
  const id = parseInt(card.dataset.id, 10);
  benchSelected = id;
  if (!button) { loadBench(); return; }

  const act = button.dataset.act;
  if (act === "clear") { delete benchBaselines[id]; loadBench(); return; }

  if (act === "zero") {
    // Re-fetch rather than scraping the rendered card: a baseline must come from the JSON
    // number, never from a formatted string.
    fetch("/bench-data", { cache: "no-store" })
      .then((r) => r.json())
      .then((d) => {
        const probe = (d.probes || []).find((x) => x.sensorId === id);
        if (probe && probe.readingValid) {
          benchBaselines[id] = { counts: probe.fdcCounts, muxCode: probe.muxCode };
        }
        loadBench();
      })
      .catch(() => {});
    return;
  }

  if (act === "identify") {
    benchSending = true;
    loadBench();
    fetch("/bench-identify", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ sensorId: id })
    })
      .then((r) => r.json())
      .then((d) => {
        if (!d.ok) {
          $("benchStatus").textContent = "identify failed: " + (d.error || "unknown");
        }
      })
      .catch(() => { $("benchStatus").textContent = "identify request failed"; })
      .finally(() => { benchSending = false; loadBench(); });
  }
});

async function loadBench() {
  // Self-contained try/catch for the same reason loadReadings() has one: this runs on an
  // interval with no outer catch, so an unhandled rejection would freeze the status line on
  // a stale message that still looks live.
  try {
    const response = await fetch("/bench-data", { cache: "no-store" });
    if (!response.ok) throw new Error("HTTP " + response.status);
    const data = await response.json();
    benchFailures = 0;
    renderBench(data);
    const n = (data.probes || []).length;
    $("benchStatus").textContent =
      `${n} ${n === 1 ? "probe" : "probes"} on air` +
      (data.identifyBroadcasting ? " · identify on air" : "");
  } catch (error) {
    benchFailures++;
    // One missed poll on a busy receiver is not worth shouting about; a run of them is.
    if (benchFailures >= 3) {
      $("benchStatus").textContent = "Connection lost - retrying...";
    }
  }
}
