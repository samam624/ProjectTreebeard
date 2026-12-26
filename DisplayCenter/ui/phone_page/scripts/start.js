// The tabs, the receiver's settings and readings, and what runs when the page opens.
// Every tab shows and hides one section. "bench" has no button in the tab bar: it opens from Diagnostics.
const VIEWS = ["status", "history", "setup", "diagnostics", "bench"];
function setTab(name) {
  for (const view of VIEWS) {
    $(view + "View").classList.toggle("hidden", view !== name);
    const current = view === name || (name === "bench" && view === "diagnostics");
    $(view + "Tab").classList.toggle("active", current);
    if (current) $(view + "Tab").setAttribute("aria-current", "page");
    else $(view + "Tab").removeAttribute("aria-current");
  }
  // Bench polls at 2Hz, which is far faster than loadReadings()' 3s cadence. Start it only
  // while the tab is actually visible and stop it on the way out - the receiver serves this
  // from the same single-threaded loop that drives the display and the cloud uploader, so an
  // always-on 2Hz poll would be a permanent tax for a tab nobody is looking at.
  if (name === "bench") startBenchPolling();
  else stopBenchPolling();
}

// What a tap on a tab does. The name goes in the address so a refresh returns to the same page.
function openTab(name) {
  setTab(name);
  window.scrollTo(0, 0);
  try { window.history.replaceState(null, "", "#" + name); } catch (err) { /* only the refresh convenience is lost */ }
  if (name === "history") loadHistory();
  if (name === "diagnostics") loadReceiver();
}

async function loadConfig() {
  config = await getJson("/ui");
  config.cards = Array.isArray(config.cards) ? config.cards : [];
  $("appTitle").textContent = config.title || "Plant Monitoring Center";
  $("titleInput").value = config.title || "";
  const open = [...document.querySelectorAll(".plant-edit")].findIndex((item) => item.open);
  renderEditors(open);
  savedConfigText = JSON.stringify(collectConfig());
  updateSaveBar();
  renderStatus();
  renderDiagnostics();
}

async function loadReadings() {
  // Self-contained try/catch: this runs on a 3s setInterval with no outer catch, so
  // an unhandled rejection here (WiFi hiccup, receiver reboot) would otherwise leave
  // the header saying "Live" forever when it silently isn't.
  try {
    const data = await getJson("/data");
    readings = {};
    (data.sensors || []).forEach((sensor) => readings[sensor.sensor] = sensor);
    setLive(true);
    renderStatus();
    renderDiagnostics();
    document.querySelectorAll(".plant-edit").forEach(showProbeSettings);
    document.querySelectorAll("[data-reset-status][data-reset-at]").forEach(checkSavedReset);
  } catch (error) {
    setLive(false);
  }
}

function setLive(on) {
  $("statusText").textContent = on ? "Live" : "Connection lost. Retrying";
  $("statusText").className = "live " + (on ? "on" : "lost");
}

for (const view of VIEWS) $(view + "Tab").addEventListener("click", () => openTab(view));
// A tap on a plant's card opens its history.
$("statusGrid").addEventListener("click", (event) => {
  const sensor = event.target.closest("[data-sensor]")?.dataset.sensor;
  if (!sensor) return;
  populateHistorySensorSelect();
  $("historySensorSelect").value = sensor;
  openTab("history");
});

if ("serviceWorker" in navigator) {
  navigator.serviceWorker.register("/sw.js").catch(() => {});
}

(async function init() {
  // The receiver answers one request at a time, so these run in turn. The plants come first and are retried until
  // they load; after that, one part failing never stops the rest.
  while (true) {
    try { await loadConfig(); break; } catch (error) {
      setLive(false);
      await new Promise((resolve) => setTimeout(resolve, 3000));
    }
  }
  await loadReadings();
  // A phone with this page in the background asks for nothing until it is looked at again.
  setInterval(() => { if (!document.hidden) loadReadings(); }, 3000);
  document.addEventListener("visibilitychange", () => { if (!document.hidden) loadReadings(); });
  setInterval(sendTime, 60000);
  setInterval(() => {
    if (!document.hidden && !$("historyView").classList.contains("hidden") && !historyLoadInFlight) loadHistory();
  }, 120000);
  const part = async (load, statusId) => {
    try { await load(); } catch (error) { if (statusId) $(statusId).textContent = "Could not read this from the receiver"; }
  };
  await part(loadWifi, "wifiStatusText");
  await part(loadClaim);
  // Straight to the WiFi form on a receiver that has no network yet; otherwise back to the page last open.
  const wanted = window.location.hash.slice(1);
  if (needsWifiSetup() && !VIEWS.includes(wanted)) {
    $("wifiPanel").open = true;
    if (!$("statusView").classList.contains("hidden")) setTab("setup");
  } else if (VIEWS.includes(wanted) && wanted !== "status" && !$("statusView").classList.contains("hidden")) {
    openTab(wanted);
  }
  await part(loadSound, "soundStatusText");
  await part(loadOrientation, "orientationStatusText");
})();
