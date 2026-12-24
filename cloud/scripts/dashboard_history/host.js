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

// @@RECEIVER_HISTORY@@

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
