// Plants page of the hosted Display Center app (cloud/web/plant-dashboard/index.html).
//
// The plant cards are NOT written here. cloud/scripts/build_dashboard_history.mjs takes them, styles and
// script, from the receiver's own Status tab (DisplayCenter/ui/phone_page) and inserts the script at the
// @@RECEIVER_STATUS@@ line below, so the phone app and the receiver can never say different things about
// a plant. Change a card there, then re-run the generator.
//
// This file supplies the rest: connecting a phone to a household, reading its snapshots, and the age of a
// snapshot, which the receiver's own page never has to think about.

const API_BASE = "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/plant-dashboard";
const SHARE_TOKEN_KEY = "msv2.householdShareToken";
const SHARE_TOKEN_COOKIE = "msv2_share_token";
const QR_DECODER_URL = "assets/jsQR-1.4.0.min.js";
// Not applied as the loaded <script>'s integrity attribute: it is a same-origin file under this app's
// script-src 'self' CSP. cloud/scripts/verify_plant_dashboard_qr.mjs checks this line against the vendored
// file, which catches a changed decoder.
const QR_DECODER_INTEGRITY = "sha384-hStSInNIZ8ljtOVrmrgf7zdHMapaLBWoSnPTtF0nzsybp4+LuhDz6sHuEVpWIX8o";
const params = new URLSearchParams(window.location.search);
const demoMode = ["1", "true", "yes"].includes((params.get("demo") || "").toLowerCase());
const state = {
  shareToken: loadShareToken(),
  snapshots: [],
  loaded: false,
  pairingFailed: false,   // a scanned link did not work: say so, even on a phone that is already connected
  scanStream: null,
  scanFrame: 0,
  scanSession: 0,
  scanLastAt: 0,
  qrDecoderReady: false,
  qrDecoderPromise: null,
};

const byId = (id) => document.getElementById(id);
const setNotice = (text, type = "") => {
  const node = byId("connectNotice");
  node.textContent = text;
  node.className = "notice" + (type ? " " + type : "");
};
function escapeHtml(value) {
  return String(value ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#39;");
}
const escapeAttr = (value) => escapeHtml(value).replaceAll("`", "&#96;");

// ---- Plant cards ----

const ART = [
  "cactus_cluster", "cup_plant", "monstera", "spindly", "sprout_pot", "wide_planter",
  "color_bonsai_bowl", "color_grass_planter", "color_hanging_clump", "color_hanging_vine",
  "color_round_pot", "color_vine_pot", "color_zigzag_pot",
];
const artPreview = (key, className = "") =>
  `<img class="${className}" src="assets/plant_gifs/${ART.includes(key) ? key : "sprout_pot"}.gif" alt="">`;

// The receiver's Status tab for one receiver: its cards, its readings and its own two elements. The copied code
// expects these three names around it. Two things only a cloud copy has to explain: receiverSilent, a snapshot so
// old that a missing reading says nothing about the probe; and a probe with no autoCal yet, which the receiver
// sends only in the full upload it makes every 10 minutes.
function drawStatus(config, readings, $, receiverSilent) {
  // @@RECEIVER_STATUS@@
  const cardState = plantState;
  plantState = (card) => {
    const result = cardState(card);
    if (receiverSilent && result.stale) result.notes = [];
    if (result.value === "Learning" && !readings[card.sensor].autoCal) {
      result.value = "Updating";
      result.notes = ["The receiver sends the rest within 10 minutes."];
    }
    return result;
  };
  renderStatus();
}

// The receiver's staleSeconds when a snapshot does not carry it: a reading older than this is not advised on.
const DEFAULT_STALE_SECONDS = 3900;
function staleLimitMs(row) {
  const seconds = Number(row?.snapshot?.config?.staleSeconds);
  return (seconds > 0 ? seconds : DEFAULT_STALE_SECONDS) * 1000;
}

function snapshotAgeMs(row, nowMs = Date.now()) {
  const at = Date.parse(row?.received_at ?? "");
  return Number.isFinite(at) ? Math.max(0, nowMs - at) : 0;
}

// The snapshot's readings by sensor, aged to now. The receiver counted ageMs when it uploaded, so the snapshot's
// own age is added; without it a receiver that has gone quiet would keep an old "Water now" alive.
function readingsNow(row, nowMs = Date.now()) {
  const snapshotAge = snapshotAgeMs(row, nowMs);
  const aged = (ms) => ms == null || !Number.isFinite(Number(ms)) ? undefined : Number(ms) + snapshotAge;
  const result = {};
  for (const plant of row?.snapshot?.plants || []) {
    const sensor = Number(plant?.sensor || 0);
    if (!sensor) continue;
    const moistureAgeMs = aged(plant.moistureAgeMs ?? plant.ageMs);
    result[sensor] = {
      ...plant,
      ageMs: aged(plant.ageMs),
      moistureAgeMs,
      moistureStale: plant.moistureStale === true || moistureAgeMs === undefined || moistureAgeMs > staleLimitMs(row),
    };
  }
  return result;
}

// The cards in the display layout, as the receiver draws them. A snapshot also carries every other probe the
// receiver hears; those are shown only when there is no layout at all.
function displayCards(snapshot) {
  const cards = Array.isArray(snapshot?.config?.cards) ? snapshot.config.cards : [];
  if (cards.length) return cards.map((card, index) => ({ ...card, sensor: Number(card.sensor || index + 1) }));
  return (snapshot?.plants || []).filter((plant) => Number(plant?.sensor))
    .map((plant) => ({ sensor: Number(plant.sensor), plant: "Probe " + plant.sensor }));
}

const receiverTitle = (row) => row.snapshot?.config?.title || row.household_name || "Display Center";

function ageText(ms) {
  const minutes = Math.floor(ms / 60000);
  if (minutes < 1) return "just now";
  if (minutes < 60) return minutes + " min ago";
  if (minutes < 48 * 60) return Math.floor(minutes / 60) + " h ago";
  return Math.floor(minutes / 1440) + " days ago";
}

function setLive(text, className = "") {
  byId("statusText").textContent = text;
  byId("statusText").className = "live " + className;
}

let sectionsFor = "";
function renderPlants() {
  const rows = state.snapshots;
  const container = byId("receivers");
  byId("appTitle").textContent = rows.length === 1 ? receiverTitle(rows[0]) : rows[0]?.household_name || "Display Center";
  if (!rows.length) {
    sectionsFor = "";
    container.innerHTML = '<p class="summary">Waiting for the first upload<small>This phone is connected. The receiver sends its plants within a few minutes of being on WiFi.</small></p>';
    setLive("Connected", "on");
    return;
  }
  // The sections stay in place between refreshes, so a card that did not change is not drawn again.
  const wanted = JSON.stringify(rows.map((row) => row.receiver_id));
  if (sectionsFor !== wanted) {
    sectionsFor = wanted;
    container.innerHTML = rows.map(() => '<section class="receiver"><h2 class="section-title"></h2><p class="notice warn"></p>' +
      '<p class="summary"></p><div class="grid"></div></section>').join("");
  }
  rows.forEach((row, index) => {
    const section = container.children[index];
    const age = snapshotAgeMs(row);
    const silent = age > staleLimitMs(row);
    section.dataset.receiver = row.receiver_id;
    const title = section.querySelector(".section-title");
    title.textContent = receiverTitle(row);
    title.hidden = rows.length < 2;
    section.querySelector(".notice").textContent = silent
      ? `The receiver last sent its plants ${ageText(age)}. Check that it has power and WiFi.` : "";
    const parts = { statusGrid: section.querySelector(".grid"), statusSummary: section.querySelector(".summary") };
    drawStatus({ cards: displayCards(row.snapshot) }, readingsNow(row), (id) => parts[id], silent);
  });
  const newest = Math.min(...rows.map((row) => snapshotAgeMs(row)));
  const silent = rows.every((row) => snapshotAgeMs(row) > staleLimitMs(row));
  if (demoMode) setLive("Demo", "on");
  else setLive(ageText(newest), silent ? "lost" : "on");
}

// A tap on a plant's card opens its history, as on the receiver.
function openHistory(event) {
  const button = event.target.closest("[data-sensor]");
  if (!button?.dataset.sensor) return;
  if (demoMode) {
    setLive("No history in the demo", "on");
    return;
  }
  try {
    localStorage.setItem("historySensor.v1", button.dataset.sensor);
    localStorage.setItem("msv2.historyReceiverId", button.closest(".receiver").dataset.receiver);
  } catch (err) { /* private browsing: History opens on its first plant */ }
  window.location.assign("history.html");
}

// ---- Household link ----

function readCookie(name) {
  const prefix = encodeURIComponent(name) + "=";
  for (const part of document.cookie.split(";")) {
    const value = part.trim();
    if (value.startsWith(prefix)) return decodeURIComponent(value.slice(prefix.length));
  }
  return "";
}

function writeCookie(name, value) {
  document.cookie = encodeURIComponent(name) + "=" + encodeURIComponent(value) + "; Max-Age=31536000; Path=/; SameSite=Lax; Secure";
}

function clearCookie(name) {
  document.cookie = encodeURIComponent(name) + "=; Max-Age=0; Path=/; SameSite=Lax; Secure";
}

function loadShareToken() {
  const token = localStorage.getItem(SHARE_TOKEN_KEY) || readCookie(SHARE_TOKEN_COOKIE) || "";
  if (token) {
    localStorage.setItem(SHARE_TOKEN_KEY, token);
    writeCookie(SHARE_TOKEN_COOKIE, token);
  }
  return token;
}

function saveShareToken(token) {
  state.shareToken = token;
  localStorage.setItem(SHARE_TOKEN_KEY, token);
  writeCookie(SHARE_TOKEN_COOKIE, token);
}

function clearShareToken() {
  state.shareToken = "";
  localStorage.removeItem(SHARE_TOKEN_KEY);
  clearCookie(SHARE_TOKEN_COOKIE);
}

function applyPairingParams() {
  const receiverId = params.get("receiverId") || params.get("rid") || "";
  const claimCode = params.get("claimCode") || params.get("code") || "";
  if (receiverId) byId("receiverIdInput").value = receiverId;
  if (claimCode) byId("claimCodeInput").value = claimCode;
}

function applyPairingLink(value, autoConnect = false) {
  const text = String(value || "").trim();
  if (!text) return false;
  let parsed = null;
  try {
    parsed = new URL(text, window.location.href);
  } catch (error) {
    const query = text.includes("?") ? text.slice(text.indexOf("?")) : "?" + text.replace(/^[?#]/, "");
    parsed = new URL(query, window.location.href);
  }
  const linkParams = parsed.searchParams;
  const receiverId = linkParams.get("receiverId") || linkParams.get("rid") || "";
  const claimCode = linkParams.get("claimCode") || linkParams.get("code") || "";
  if (!receiverId || !claimCode) {
    setNotice("That link does not include the receiver's pairing details.", "error");
    return false;
  }
  byId("receiverIdInput").value = receiverId;
  byId("claimCodeInput").value = claimCode;
  byId("claimUrlInput").value = text;
  if (!autoConnect) {
    setNotice("Pairing details filled in. Tap Connect.", "ok");
    byId("manualConnect").open = true;
  }
  if (autoConnect) tryConnect();
  return true;
}

function hasPairingParams() {
  return Boolean(
    (params.get("receiverId") || params.get("rid")) &&
    (params.get("claimCode") || params.get("code"))
  );
}

function shouldAutoConnect() {
  const value = (params.get("autoConnect") || params.get("connect") || "").toLowerCase();
  return hasPairingParams() && (value === "1" || value === "true" || value === "yes");
}

function renderLinkState() {
  const connected = demoMode || Boolean(state.shareToken);
  byId("connectPanel").hidden = connected && !state.pairingFailed;
  byId("pageTabs").hidden = demoMode || !connected;
  byId("pageLinks").hidden = !connected;
  byId("refreshButton").hidden = demoMode;
  byId("forgetButton").textContent = demoMode ? "Leave the demo" : "Disconnect this phone";
  byId("demoNotice").hidden = !demoMode;
  document.body.classList.toggle("connected", connected);
  document.body.classList.toggle("demo", demoMode);
  if (!connected) {
    byId("appTitle").textContent = "Display Center";
    byId("receivers").innerHTML = "";
    sectionsFor = "";
    setLive("Not connected");
  }
}

async function connectHousehold() {
  const receiverId = byId("receiverIdInput").value.trim();
  const claimCode = byId("claimCodeInput").value.trim();
  const householdName = byId("householdInput").value.trim() || "My Plants";
  setNotice("Connecting...");
  const response = await fetch(API_BASE + "/api/share-claim", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ receiverId, claimCode, householdName }),
  });
  const body = await response.json();
  if (!response.ok || !body.ok || !body.share?.share_token) throw new Error(body.error || "the receiver was not found");
  state.pairingFailed = false;
  saveShareToken(body.share.share_token);
  setNotice("This phone is connected.", "ok");
  state.snapshots = [];
  state.loaded = false;
  await refresh();
}

// Every way to connect ends here, so a failure always leaves its reason and the form on the page.
async function tryConnect() {
  try {
    await connectHousehold();
  } catch (error) {
    state.pairingFailed = true;
    renderLinkState();
    setNotice("Could not connect: " + error.message + ". Check the details and tap Connect to try again.", "error");
    byId("manualConnect").open = true;
    if (state.shareToken && !state.loaded) refresh();
  }
}

let snapshotRequest = 0;
async function loadSnapshots() {
  renderLinkState();
  if (demoMode) {
    state.snapshots = demoSnapshots();
    renderPlants();
    return;
  }
  const token = state.shareToken;
  if (!token) return;
  const request = ++snapshotRequest;
  const response = await fetch(API_BASE + "/api/share-snapshots", {
    cache: "no-store",
    headers: { "Authorization": "Bearer " + token },
  });
  const body = await response.json();
  // A newer refresh, or a phone that was disconnected meanwhile, wins over this answer.
  if (request !== snapshotRequest || token !== state.shareToken) return;
  if (!response.ok || !body.ok) {
    if (response.status !== 401 && response.status !== 403) {
      throw new Error(body.error || "The cloud did not answer.");
    }
    clearShareToken();
    renderLinkState();
    setNotice("This phone's link has ended. Scan the receiver's QR code again.", "error");
    return;
  }
  state.snapshots = body.snapshots || [];
  state.loaded = true;
  renderPlants();
}

// Every refresh goes through here: what was already on the page stays when one fails.
async function refresh() {
  try {
    await loadSnapshots();
  } catch (error) {
    console.warn("Refresh failed", error);
    if (state.loaded) renderPlants();   // the readings on the page keep getting older
    else {
      sectionsFor = "";
      byId("receivers").innerHTML = '<p class="summary">Could not load the plants<small>Trying again every 30 seconds.</small></p>';
    }
    setLive("Connection lost. Retrying", "lost");
  }
}

async function forgetHousehold() {
  if (demoMode) {
    window.location.assign(window.location.pathname);
    return;
  }
  if (!window.confirm("Disconnect this phone? To see the plants here again you will need the receiver's QR code.")) return;
  const token = state.shareToken;
  state.snapshots = [];
  state.loaded = false;
  clearShareToken();
  renderLinkState();
  setNotice("This phone is disconnected.");
  if (token) {
    try {
      await fetch(API_BASE + "/api/share-revoke", {
        method: "POST",
        headers: { "Authorization": "Bearer " + token },
      });
    } catch (error) {
      // Best effort: the token is already forgotten here either way.
    }
  }
}

// ---- QR code ----

async function startQrScan() {
  stopQrScan();
  const scanSession = state.scanSession;
  if (!navigator.mediaDevices?.getUserMedia) {
    setNotice("Live camera scanning is not supported here. Use Scan Photo or paste the app link instead.", "error");
    return;
  }

  let stream;
  try {
    stream = await navigator.mediaDevices.getUserMedia({
      audio: false,
      video: { facingMode: { ideal: "environment" } },
    });
  } catch (error) {
    stopQrScan();
    console.error("Could not start QR camera", error);
    setNotice(cameraErrorMessage(error), "error");
    return;
  }

  // A newer startQrScan()/stopQrScan() call can supersede this one while
  // getUserMedia() was pending (e.g. a fast double-tap on Scan QR). Stop the stream
  // this call just obtained directly, rather than assigning it to state.scanStream
  // and calling stopQrScan() - that would only stop whatever state.scanStream
  // CURRENTLY holds, which by now may belong to the newer, still-active call,
  // leaking this call's camera hardware (and its "on" indicator) indefinitely
  // instead of the stream that's actually still in use.
  if (scanSession !== state.scanSession) {
    for (const track of stream.getTracks()) track.stop();
    return;
  }
  state.scanStream = stream;
  const video = byId("scanVideo");
  video.srcObject = state.scanStream;
  byId("scanBox").hidden = false;
  setNotice("Camera ready. Starting the QR reader...");

  try {
    await video.play();
  } catch (error) {
    stopQrScan();
    console.error("Could not play QR camera preview", error);
    setNotice("The camera opened, but its preview could not start. Close other camera apps and try again.", "error");
    return;
  }

  let detector = null;
  try {
    detector = await createBarcodeDetector();
    if (!detector) await loadQrDecoder();
  } catch (error) {
    stopQrScan();
    console.error("Could not load QR decoder", error);
    setNotice("The camera works, but the QR reader could not load. Reload the app or use Scan Photo.", "error");
    return;
  }

  if (scanSession !== state.scanSession) return;
  setNotice("Point the camera at the receiver pairing QR code.");
  const scan = async (timestamp) => {
    if (scanSession !== state.scanSession) return;
    if (timestamp - state.scanLastAt < 100) {
      state.scanFrame = requestAnimationFrame(scan);
      return;
    }
    state.scanLastAt = timestamp;
    try {
      const value = detector ? await scanWithBarcodeDetector(detector, video) : scanWithJsQr(video);
      if (value && applyPairingLink(value, true)) {
        stopQrScan();
        return;
      }
    } catch (error) {
      stopQrScan();
      console.error("QR reader stopped", error);
      setNotice("The QR reader stopped unexpectedly. Try again or use Scan Photo.", "error");
      return;
    }
    if (scanSession === state.scanSession) state.scanFrame = requestAnimationFrame(scan);
  };
  state.scanFrame = requestAnimationFrame(scan);
}

function cameraErrorMessage(error) {
  switch (error?.name) {
    case "NotAllowedError":
    case "SecurityError":
      return "Camera access is blocked. In Safari Website Settings, set Camera to Allow, then reopen this app.";
    case "NotFoundError":
      return "No camera was found. Use Scan Photo or paste the app link instead.";
    case "NotReadableError":
    case "AbortError":
      return "The camera is busy or unavailable. Close other camera apps, reopen this app, and try again.";
    default:
      return "The camera could not start. Use Scan Photo or paste the app link instead.";
  }
}

async function createBarcodeDetector() {
  if (!("BarcodeDetector" in window)) return null;
  try {
    if (typeof BarcodeDetector.getSupportedFormats === "function") {
      const formats = await BarcodeDetector.getSupportedFormats();
      if (!formats.includes("qr_code")) return null;
    }
    return new BarcodeDetector({ formats: ["qr_code"] });
  } catch (error) {
    return null;
  }
}

async function scanWithBarcodeDetector(detector, video) {
  const codes = await detector.detect(video);
  return codes[0]?.rawValue || "";
}

async function loadQrDecoder() {
  if (typeof window.jsQR === "function") {
    state.qrDecoderReady = true;
    return;
  }
  if (state.qrDecoderPromise) return state.qrDecoderPromise;
  state.qrDecoderPromise = new Promise((resolve, reject) => {
    const script = document.createElement("script");
    script.src = QR_DECODER_URL;
    script.async = true;
    script.onload = () => {
      if (typeof window.jsQR !== "function") {
        reject(new Error("QR decoder loaded without exposing jsQR."));
        return;
      }
      state.qrDecoderReady = true;
      resolve();
    };
    script.onerror = () => {
      script.remove();
      reject(new Error("QR decoder script failed to load."));
    };
    document.head.appendChild(script);
  });
  try {
    await state.qrDecoderPromise;
  } catch (error) {
    state.qrDecoderPromise = null;
    state.qrDecoderReady = false;
    throw error;
  }
}

function scanWithJsQr(video) {
  if (!window.jsQR || !video.videoWidth || !video.videoHeight) return "";
  const canvas = scanWithJsQr.canvas || (scanWithJsQr.canvas = document.createElement("canvas"));
  const context = canvas.getContext("2d", { willReadFrequently: true });
  const sourceSize = Math.min(video.videoWidth, video.videoHeight);
  const targetSize = Math.min(sourceSize, 900);
  const sx = Math.max(0, Math.floor((video.videoWidth - sourceSize) / 2));
  const sy = Math.max(0, Math.floor((video.videoHeight - sourceSize) / 2));
  canvas.width = targetSize;
  canvas.height = targetSize;
  context.drawImage(video, sx, sy, sourceSize, sourceSize, 0, 0, targetSize, targetSize);
  const image = context.getImageData(0, 0, targetSize, targetSize);
  const code = window.jsQR(image.data, image.width, image.height, { inversionAttempts: "dontInvert" });
  return code?.data || "";
}

async function scanQrPhoto(event) {
  const input = event.currentTarget;
  const file = input.files?.[0] || null;
  input.value = "";
  if (!file) return;
  stopQrScan();
  setNotice("Reading QR code from photo...");
  try {
    await loadQrDecoder();
    const image = await loadQrImage(file);
    const value = scanImageWithJsQr(image);
    if (!value) {
      setNotice("No QR code was found in that photo. Try a closer, sharper picture.", "error");
      return;
    }
    if (!applyPairingLink(value, true)) {
      setNotice("That photo contains a QR code, but it is not a Treebeard pairing link.", "error");
    }
  } catch (error) {
    console.error("Could not read QR photo", error);
    setNotice("The QR photo could not be read. Try another photo or paste the app link.", "error");
  }
}

function loadQrImage(file) {
  return new Promise((resolve, reject) => {
    const image = new Image();
    const url = URL.createObjectURL(file);
    image.onload = () => {
      URL.revokeObjectURL(url);
      resolve(image);
    };
    image.onerror = () => {
      URL.revokeObjectURL(url);
      reject(new Error("Selected QR image could not be decoded."));
    };
    image.src = url;
  });
}

function scanImageWithJsQr(image) {
  const width = image.naturalWidth || image.width;
  const height = image.naturalHeight || image.height;
  if (!width || !height) return "";
  const maxDimension = 2048;
  const scale = Math.min(1, maxDimension / Math.max(width, height));
  const targetWidth = Math.max(1, Math.round(width * scale));
  const targetHeight = Math.max(1, Math.round(height * scale));
  const canvas = scanImageWithJsQr.canvas || (scanImageWithJsQr.canvas = document.createElement("canvas"));
  const context = canvas.getContext("2d", { willReadFrequently: true });
  canvas.width = targetWidth;
  canvas.height = targetHeight;
  context.drawImage(image, 0, 0, targetWidth, targetHeight);
  const pixels = context.getImageData(0, 0, targetWidth, targetHeight);
  return window.jsQR(pixels.data, pixels.width, pixels.height, { inversionAttempts: "attemptBoth" })?.data || "";
}

function stopQrScan() {
  state.scanSession += 1;
  if (state.scanFrame) cancelAnimationFrame(state.scanFrame);
  state.scanFrame = 0;
  state.scanLastAt = 0;
  if (state.scanStream) {
    for (const track of state.scanStream.getTracks()) track.stop();
  }
  state.scanStream = null;
  byId("scanVideo").srcObject = null;
  byId("scanBox").hidden = true;
}

// ---- Demo (?demo=1), linked from the project's README ----

function demoSnapshots() {
  const daysAgo = (days) => Date.now() - days * 86400000;
  // Like CardAnswer.h, include a water-left line only on cards using a soil reminder.
  const cal = (days, waterLeft, verdict = "ok") => ({ ready: true, region: true, verdict, waterLeft, lastWateredAtMs: daysAgo(days) });
  const soil = (...args) => ({ ...cal(...args), waterLeftLine: 10 });
  return [{
    household_name: "Illustrative demo",
    receiver_id: "DEMO-RECEIVER",
    received_at: new Date().toISOString(),
    snapshot: {
      config: {
        title: "Treebeard Demo",
        cards: [
          { sensor: 10, plant: "Front window", plantType: "Alocasia", art: "color_round_pot", moisture: { auto: true } },
          { sensor: 7, plant: "Living room", plantType: "Monstera", art: "monstera", moisture: { auto: true } },
          { sensor: 2, plant: "Kitchen", plantType: "Rex begonia", art: "color_grass_planter", moisture: { auto: true, waterDays: 7 } },
          { sensor: 4, plant: "Hallway", plantType: "Boston fern", art: "color_hanging_clump", moisture: { auto: true } },
        ],
      },
      plants: [
        { sensor: 10, moistureScale: 4, moisture: 14200, batteryPercent: 82, ageMs: 140000, autoCal: soil(4, 62) },
        { sensor: 7, moistureScale: 4, moisture: 9100, batteryPercent: 64, ageMs: 330000, autoCal: soil(11, 7, "water now") },
        { sensor: 2, moistureScale: 4, moisture: 15600, batteryPercent: 47, ageMs: 490000, autoCal: cal(3, 71) },
        { sensor: 4, moistureScale: 4, moisture: 11800, batteryPercent: 16, ageMs: 70000, autoCal: soil(7, 34) },
      ],
    },
  }];
}

// ---- Start ----

byId("connectButton").addEventListener("click", () => {
  // Off while the request runs, so an impatient second tap cannot claim twice.
  const button = byId("connectButton");
  button.disabled = true;
  tryConnect().finally(() => { button.disabled = false; });
});
byId("useClaimUrlButton").addEventListener("click", () => applyPairingLink(byId("claimUrlInput").value, false));
byId("scanQrButton").addEventListener("click", startQrScan);
byId("scanPhotoButton").addEventListener("click", () => byId("scanPhotoInput").click());
byId("scanPhotoInput").addEventListener("change", scanQrPhoto);
byId("stopScanButton").addEventListener("click", stopQrScan);
byId("refreshButton").addEventListener("click", refresh);
byId("forgetButton").addEventListener("click", forgetHousehold);
byId("receivers").addEventListener("click", openHistory);
window.addEventListener("pagehide", stopQrScan);
document.addEventListener("visibilitychange", () => {
  if (document.hidden) stopQrScan();
  else if (state.shareToken) refresh();
});

applyPairingParams();
renderLinkState();
if (shouldAutoConnect()) tryConnect();
else refresh();
if ("serviceWorker" in navigator && window.isSecureContext) {
  navigator.serviceWorker.register("sw.js").then((registration) => registration.update()).catch(() => {});
}
window.setInterval(() => { if (!document.hidden && state.shareToken) refresh(); }, 30000);
