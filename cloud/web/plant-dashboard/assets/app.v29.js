const API_BASE = "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/plant-dashboard";
const SHARE_TOKEN_KEY = "msv2.householdShareToken";
const SHARE_TOKEN_COOKIE = "msv2_share_token";
const QR_DECODER_URL = "assets/jsQR-1.4.0.min.js";
// Not applied as the loaded <script>'s integrity/crossOrigin attributes anymore -
// those were meaningless (and a future-drift footgun) for a same-origin file under
// this app's script-src 'self' CSP, which already fully trusts same-origin script.
// Kept as a source-level sentinel: scripts/verify_plant_dashboard_qr.mjs asserts this
// exact line matches a freshly computed hash of the vendored file, catching the same
// kind of hash/file drift that broke the decoder once before (2026-08-11).
const QR_DECODER_INTEGRITY = "sha384-hStSInNIZ8ljtOVrmrgf7zdHMapaLBWoSnPTtF0nzsybp4+LuhDz6sHuEVpWIX8o";
const params = new URLSearchParams(window.location.search);
const demoMode = ["1", "true", "yes"].includes((params.get("demo") || "").toLowerCase());
const state = {
  shareToken: loadShareToken(),
  snapshots: [],
  demoMode,
  scanStream: null,
  scanFrame: 0,
  scanSession: 0,
  scanLastAt: 0,
  qrDecoderReady: false,
  qrDecoderPromise: null,
};

function demoSnapshots() {
  return [{
    household_name: "Illustrative demo",
    receiver_id: "DEMO-RECEIVER",
    config_version: 1,
    received_at: new Date().toISOString(),
    snapshot: {
      config: {
        title: "Treebeard Dashboard Demo",
        version: 1,
        cards: [
          { sensor: 10, plant: "Alocasia", art: "color_round_pot", moisture: { auto: true } },
          { sensor: 7, plant: "Monstera", art: "monstera", moisture: { auto: true } },
          { sensor: 2, plant: "Basil", art: "color_grass_planter", moisture: { auto: true } },
          { sensor: 4, plant: "Fern", art: "color_hanging_clump", moisture: { auto: true } },
        ],
      },
      plants: [
        { sensor: 10, moisture: 158, batteryPercent: 82, rssi: -58, ageMs: 14000, received: 1482, missedTotal: 7, autoCal: { ready: true, region: true, dryBound: 105, wetBound: 180 } },
        { sensor: 7, moisture: 118, batteryPercent: 64, rssi: -66, ageMs: 33000, received: 1327, missedTotal: 18, autoCal: { ready: true, region: true, dryBound: 120, wetBound: 178 } },
        { sensor: 2, moisture: 146, batteryPercent: 47, rssi: -72, ageMs: 49000, received: 1194, missedTotal: 29, autoCal: { ready: true, region: false, dryBound: 100, wetBound: 170 } },
        { sensor: 4, moisture: 91, batteryPercent: 16, rssi: -76, ageMs: 67000, received: 1068, missedTotal: 41, autoCal: { ready: true, region: true, dryBound: 120, wetBound: 175 } },
      ],
    },
  }];
}

const byId = (id) => document.getElementById(id);
const setNotice = (text, type = "") => {
  const node = byId("connectNotice");
  node.textContent = text;
  node.className = "notice" + (type ? " " + type : "");
};
const escapeHtml = (value) => String(value ?? "")
  .replaceAll("&", "&amp;")
  .replaceAll("<", "&lt;")
  .replaceAll(">", "&gt;")
  .replaceAll('"', "&quot;");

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
  byId("claimPill").hidden = !(receiverId && claimCode);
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
    setNotice("That link does not include receiver pairing details.", "error");
    return false;
  }
  byId("receiverIdInput").value = receiverId;
  byId("claimCodeInput").value = claimCode;
  byId("claimUrlInput").value = text;
  byId("claimPill").hidden = false;
  setNotice("Pairing details loaded in this app.", "ok");
  if (autoConnect) connectHousehold().catch(() => setNotice("Could not connect from that link. Tap Connect to try again.", "error"));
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
  const connected = state.demoMode || Boolean(state.shareToken);
  byId("linkPill").textContent = state.demoMode ? "Interactive demo" : connected ? "Household connected" : "No household link";
  byId("forgetButton").disabled = !state.demoMode && !state.shareToken;
  byId("forgetButton").textContent = state.demoMode ? "Exit Demo" : "Forget";
  byId("refreshButton").hidden = state.demoMode;
  byId("connectPanel").hidden = connected;
  byId("demoNotice").hidden = !state.demoMode;
  document.body.classList.toggle("connected", connected);
  document.body.classList.toggle("demo", state.demoMode);
}

async function connectHousehold() {
  const receiverId = byId("receiverIdInput").value.trim();
  const claimCode = byId("claimCodeInput").value.trim();
  const householdName = byId("householdInput").value.trim() || "My Plants";
  setNotice("Connecting household...");
  const response = await fetch(API_BASE + "/api/share-claim", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ receiverId, claimCode, householdName }),
  });
  const body = await response.json();
  if (!response.ok || !body.ok || !body.share?.share_token) {
    setNotice(body.error || "Could not connect household.", "error");
    return;
  }
  saveShareToken(body.share.share_token);
  setNotice("Household connected on this phone.", "ok");
  renderLinkState();
  await loadSnapshots();
}

async function loadSnapshots() {
  renderLinkState();
  if (state.demoMode) {
    state.snapshots = demoSnapshots();
    renderDashboard();
    return;
  }
  if (!state.shareToken) {
    byId("summary").innerHTML = "";
    byId("receivers").className = "empty";
    byId("receivers").innerHTML = "<h2>No household connected</h2><p>Connect with the receiver QR code to show cloud plant data here.</p>";
    return;
  }
  const response = await fetch(API_BASE + "/api/share-snapshots", {
    cache: "no-store",
    headers: { "Authorization": "Bearer " + state.shareToken },
  });
  const body = await response.json();
  if (!response.ok || !body.ok) {
    if (response.status !== 401 && response.status !== 403) {
      throw new Error(body.error || "Could not refresh plants. Try again shortly.");
    }
    clearShareToken();
    renderLinkState();
    byId("receivers").className = "empty";
    byId("receivers").innerHTML = "<h2>Could not load plants</h2><p>" + escapeHtml(body.error || "Unknown error") + "</p>";
    setNotice("Household link expired or could not be loaded. Connect again with the receiver QR code.", "error");
    return;
  }
  state.snapshots = body.snapshots || [];
  renderDashboard();
}

async function forgetHousehold() {
  if (state.demoMode) {
    window.location.assign(window.location.pathname);
    return;
  }
  const token = state.shareToken;
  state.snapshots = [];
  clearShareToken();
  setNotice("Household link removed from this phone.");
  loadSnapshots();
  if (token) {
    try {
      await fetch(API_BASE + "/api/share-revoke", {
        method: "POST",
        headers: { "Authorization": "Bearer " + token },
      });
    } catch (error) {
      // Best-effort: the token is already forgotten locally either way.
    }
  }
}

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

function renderDashboard() {
  const rows = state.snapshots;
  byId("summary").innerHTML = renderSummary(rows);
  byId("receivers").className = rows.length ? "" : "empty";
  byId("receivers").innerHTML = rows.length
    ? rows.map(renderReceiver).join("")
    : "<h2>No snapshots yet</h2><p>The receiver is connected. Waiting for its next cloud upload.</p>";
}

function renderSummary(rows) {
  let plantCount = 0;
  let dryCount = 0;
  let lowBatteryCount = 0;
  for (const row of rows) {
    const plants = displayPlants(row.snapshot || {});
    plantCount += plants.length;
    for (const plant of plants) {
      if (!plant.reading) continue;
      const { healthCls } = resolveMoisture(plant.card, plant.reading, moistureStale(row, plant.reading));
      if (healthCls === "danger") dryCount += 1;
      if (typeof plant.reading.batteryPercent === "number" && plant.reading.batteryPercent < 20) lowBatteryCount += 1;
    }
  }
  return '<section class="summary" aria-label="Garden summary">' +
    summaryCell("Receivers", rows.length) +
    summaryCell("Plants", plantCount) +
    summaryCell("Dry", dryCount, dryCount ? "danger" : "ok") +
    summaryCell("Low Battery", lowBatteryCount, lowBatteryCount ? "danger" : "ok") +
  '</section>';
}

function summaryCell(label, value, className = "") {
  return '<div class="summary-cell"><span class="summary-label">' + escapeHtml(label) + '</span><span class="summary-value ' + escapeHtml(className) + '">' + escapeHtml(value) + '</span></div>';
}

function renderReceiver(row) {
  const snapshot = row.snapshot || {};
  const config = snapshot.config || {};
  const title = config.title || row.household_name || "Display Center";
  const plants = displayPlants(snapshot);
  const plantCards = plants.length ? plants.map((plant) => renderPlant({ ...plant, row })).join("") : "<p>No plant setup in this snapshot.</p>";
  return '<section class="receiver"><h2>' + escapeHtml(title) + '</h2><div class="meta">' +
    '<span>Household: ' + escapeHtml(row.household_name || "My Plants") + '</span>' +
    '<span>Receiver: <code>' + escapeHtml(row.receiver_id) + '</code></span>' +
    '<span>Config v' + escapeHtml(config.version ?? row.config_version ?? "--") + '</span>' +
    '<span>Cloud: ' + escapeHtml(formatDate(row.received_at)) + '</span>' +
    '</div><div class="display-board">' + plantCards + '</div></section>';
}

function renderPlant(plant) {
  const card = plant.card || {};
  const reading = plant.reading || {};
  const name = card.plant || "Probe " + (plant.sensor ?? "--");
  const stale = moistureStale(plant.row, reading);
  const { pct, healthCls: moistureClass, waterNow, learning, uncertain, outOfSoil, region, soonerNote, timerDays, timerLeft } = resolveMoisture(card, reading, stale);
  const battery = reading.batteryPercent;
  const batteryClass = typeof battery === "number" && battery < 20 ? "danger" : typeof battery === "number" && battery < 50 ? "warn" : "ok";
  const art = card.art || "sprout_pot";
  return '<article class="plant"><div class="plant-head"><div class="plant-title"><h3 class="plant-name">' + escapeHtml(name) + '</h3><div class="meta">Probe ' + escapeHtml(plant.sensor ?? "--") + '</div></div><img class="plant-art" src="' + escapeHtml(artSrc(art)) + '" alt=""></div>' +
    metric(timerDays ? "Watering timer (every " + timerDays + " d)" : "Moisture",
      stale ? "No recent reading" : outOfSoil ? "Not in soil" : uncertain ? "Timing uncertain" : learning ? (reading.autoCal?.waterLeftLine ? "Learning water level" : "Learning · water once to start") :
      timerLeft ? timerLeft : String(reading.moisture ?? "--") + " display / " + (waterNow ? "Water now" + soonerNote : String(pct ?? "--") + "%"), moistureClass) +
    bar(pct, moistureClass, region) +
    metric("Battery", battery == null ? "--" : String(battery) + "%", batteryClass) +
    metric("RSSI", String(reading.rssi ?? "--") + " dBm") +
    metric("Age", formatAge(reading.ageMs)) +
    metric("Packets", String(reading.received ?? "--") + " rx / " + String(reading.missedTotal ?? "--") + " missed") +
    '</article>';
}

function displayPlants(snapshot) {
  const cards = Array.isArray(snapshot.config?.cards) ? snapshot.config.cards : [];
  const readings = readingsBySensor(snapshot.plants || []);
  if (cards.length) {
    // Only the cards in the display layout, as the receiver draws them. The snapshot also carries
    // every other probe it hears; those belong in the receiver app's diagnostics, not here.
    return cards.map((card, index) => {
      const sensor = Number(card.sensor || index + 1);
      return { sensor, card, reading: readings.get(sensor) || null };
    });
  }
  return Array.from(readings.values()).map((reading) => ({
    sensor: Number(reading.sensor || 0),
    card: { sensor: reading.sensor, plant: "Probe " + (reading.sensor ?? "--"), art: "sprout_pot" },
    reading,
  }));
}

function cardsBySensor(cards) {
  const result = new Map();
  for (const card of cards) if (typeof card.sensor === "number") result.set(card.sensor, card);
  return result;
}

function readingsBySensor(readings) {
  const result = new Map();
  for (const reading of readings) {
    const sensor = Number(reading?.sensor || 0);
    if (sensor) result.set(sensor, reading);
  }
  return result;
}

function artSrc(key) {
  const safe = String(key || "sprout_pot").replace(/[^a-z0-9_]/g, "");
  const known = [
    "cactus_cluster", "cup_plant", "monstera", "spindly", "sprout_pot", "wide_planter",
    "color_bonsai_bowl", "color_grass_planter", "color_hanging_clump", "color_hanging_vine",
    "color_round_pot", "color_vine_pot", "color_zigzag_pot",
  ];
  return "assets/plant_gifs/" + (known.includes(safe) ? safe : "sprout_pot") + ".gif";
}

// 0-100 is exactly the historical dry-to-wet range, same as it has always been - 0 at the
// driest ever learned, 100 at the wettest. Unlike the old version, this does NOT clamp
// below zero: a reading drier than anything on record keeps counting down as a negative
// number instead of pinning at 0 forever, so "how much drier than ever before" stays
// visible. Still clamped at 100 on top - "more than fully watered" isn't meaningful.
// Mirrors moisturePercent() in Treebeard_ESP32_Display_Runtime.ino exactly.
function percent(value, dry, wet) {
  if (typeof value !== "number" || wet === dry) return null;
  return Math.min(100, Math.round(((value - dry) * 100) / (wet - dry)));
}

// 0 is the watering-line inflection point - literally the driest this sensor has ever
// recorded (percent()'s own zero), not a padded-above-dry cue. 0-100 (the entire learned
// dry-to-wet range) is normal, unchanged from how it has always displayed. Crossing below 0
// means "drier than ever observed", which is why color/alerts only escalate there:
// MOISTURE_DANGER_PCT is the overdue boundary - red and actually flashing (see
// .bar.danger span's animation), not just a warning. MOISTURE_BAR_NEGATIVE_WIDTH_PCT is a
// display-layout constant, not an alert threshold - see barPercent() below. Matches the
// physical display's moistureHealthColor()/slotNeedsBlink()/drawBar() and the receiver's
// local page exactly (scripts/verify_moisture_alert_thresholds.mjs).
const MOISTURE_WATER_LINE_PCT = 0;
const MOISTURE_DANGER_PCT = -21;
const MOISTURE_BAR_NEGATIVE_WIDTH_PCT = 30;
function healthClass(pct) {
  if (pct == null) return "";
  if (pct <= MOISTURE_DANGER_PCT) return "danger";
  if (pct < MOISTURE_WATER_LINE_PCT) return "warn";
  return "ok";
}
// The bar can't render negative width, so 0-100 (percent()'s unchanged dry-to-wet range)
// occupies the right (100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT)% of the bar's width; the left
// MOISTURE_BAR_NEGATIVE_WIDTH_PCT% is a fixed, finite strip for the open-ended negative
// range to render into before the bar goes fully empty ("goes off the end of the bar and
// can't be displayed anymore") - the number itself (percent()) stays unclamped. Mirrors
// drawBar()'s barPct calculation in Treebeard_ESP32_Display_Runtime.ino exactly.
function barPercent(pct) {
  if (pct == null) return 0;
  const positiveSpan = 100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT;
  return Math.max(0, Math.min(100, MOISTURE_BAR_NEGATIVE_WIDTH_PCT + (pct * positiveSpan) / 100));
}

// Mirrors the firmware's refreshSlotMoistureBounds() (see Treebeard_ESP32_Display_Runtime.ino)
// and the local app's renderStatus() (MobileAppPage.h) so this dashboard's colors never
// diverge from the physical display's: once a sensor's auto-calibration is ready, the
// learned dry/wet bounds replace the static manual/preset ones. (This used to also force
// red on a calendar-based "overdue" watering-schedule prediction - removed 2026-08-17,
// see docs/STATUS_HANDOFF.md - so color now comes from the live reading alone.)
// A reading too old to advise from (2026-12-07): the receiver's ageMs is counted at the snapshot,
// so the snapshot's own age is added. moistureAgeMs (receivers from 2026-12-07) is the age of the
// last MEASUREMENT; ageMs also moves on a failed measurement, so a probe reporting only faults
// would otherwise keep an old "Water now" alive. Same limit as the physical display's
// moistureStale(): the receiver's staleSeconds, 3900 s by default.
const DEFAULT_STALE_SECONDS = 3900;
function moistureStale(row, reading, nowMs = Date.now()) {
  if (!reading || reading.moistureStale === true) return true;
  const readingAgeMs = Number(reading.moistureAgeMs ?? reading.ageMs);
  if (!Number.isFinite(readingAgeMs)) return true;
  const snapshotMs = Date.parse(row?.received_at ?? "");
  const snapshotAgeMs = Number.isFinite(snapshotMs) ? Math.max(0, nowMs - snapshotMs) : 0;
  const staleSeconds = Number(row?.snapshot?.config?.staleSeconds ?? DEFAULT_STALE_SECONDS);
  return readingAgeMs + snapshotAgeMs > (Number.isFinite(staleSeconds) && staleSeconds > 0 ? staleSeconds : DEFAULT_STALE_SECONDS) * 1000;
}

function resolveMoisture(card, reading, stale = false) {
  const autoEnabled = Boolean(card?.moisture?.auto);
  const autoCal = reading?.autoCal || null;
  const autoReady = Boolean(autoEnabled && autoCal && autoCal.ready);
  const dry = autoReady ? autoCal.dryBound : Number(card?.moisture?.dry ?? 120);
  const wet = autoReady ? autoCal.wetBound : Number(card?.moisture?.wet ?? 175);
  // pct is already signed (percent() is unclamped below zero).
  // A stale reading, or a sensor not learned yet (or disturbed after learning), has no percent,
  // colour or advice, as on the physical display: a manual range is not this pot's.
  const learning = autoEnabled && !autoReady;
  const uncertain = learning && autoCal?.uncertain === true;
  // An MSV4 probe whose latest readings are in air; "learning" returns once it is back in soil.
  const outOfSoil = learning && autoCal?.outOfSoil === true;
  const pct = stale || learning ? null : percent(reading?.moisture, dry, wet);
  // A region-calibrated sensor (autoCal.region, the cloud's water-now region) says so below its
  // watering line, as the physical display and the receiver's own page do.
  const waterNow = autoReady && autoCal.region === true && pct != null && pct < MOISTURE_WATER_LINE_PCT;
  // 2026-12-07 (water-balance model): the cloud flags a WATER NOW that comes within a third of the
  // usual interval since the last watering. A note only: the advice itself is unchanged.
  const days = Number(autoCal?.daysSinceLastWatering);
  const soonerNote = waterNow && autoCal?.soonerThanUsual === true && Number.isFinite(days)
    ? " · only " + (days < 1.5 ? "1 day" : Math.round(days) + " days") + " since watering"
    : "";
  // 2026-12-17: a card on the watering timer (moisture.waterDays) shows the time left to its next watering,
  // as the physical display does (formatWaterTimer()).
  const timerDays = waterDaysFor(card);
  const timerLeft = timerDays && autoReady && autoCal.region === true && !waterNow && !stale ? waterTimerLeftText(timerDays, autoCal) : null;
  return { pct, healthCls: healthClass(pct), waterNow, learning, uncertain, outOfSoil, region: autoReady && autoCal.region === true, soonerNote,
           timerDays, timerLeft };
}

// The card's watering timer in whole days (1-60), or null: the moisture rule decides.
function waterDaysFor(card) {
  const days = Number(card?.moisture?.waterDays);
  return Number.isFinite(days) && days > 0 ? Math.max(1, Math.min(60, Math.round(days))) : null;
}

// "Water in 4d" / "Water in 5h" from the last detected watering; null when it is not known or due.
function waterTimerLeftText(days, autoCal) {
  let sinceH = null;
  if (autoCal.lastWateredAtMs != null && autoCal.lastWateredAtMs > 0) sinceH = (Date.now() - autoCal.lastWateredAtMs) / 3600000;
  else if (autoCal.daysSinceLastWatering != null && autoCal.daysSinceLastWatering >= 0) sinceH = autoCal.daysSinceLastWatering * 24;
  if (sinceH == null) return null;
  const left = days * 24 - sinceH;
  if (!(left > 0)) return null;
  return left < 24 ? "Water in " + Math.max(1, Math.ceil(left)) + "h" : "Water in " + Math.round(left / 24) + "d";
}

// pct is signed/unclamped-below-zero - route it through barPercent() for the bar's width,
// which can't render negative. The marker sits at a fixed visual position
// (MOISTURE_BAR_NEGATIVE_WIDTH_PCT of the bar's width) - the same position barPercent(0)
// computes - not at MOISTURE_WATER_LINE_PCT itself, which is now the alert-threshold VALUE
// (0), not a bar position.
// markRange: the water-now range, a bracket under the meter from the overdue line to the
// watering line, on a region-calibrated sensor only. Mirrors drawWaterNowRange() in the sketch.
function bar(pct, className, markRange = false) {
  const rangeLow = barPercent(MOISTURE_DANGER_PCT);
  const range = markRange
    ? '<div class="water-now-range"><span style="left:' + rangeLow + '%;width:' + (barPercent(MOISTURE_WATER_LINE_PCT) - rangeLow) + '%"></span></div>'
    : "";
  return '<div class="bar ' + escapeHtml(className) + (markRange ? " has-range" : "") + '" style="--pct:' + String(barPercent(pct)) + '%">' +
    '<span></span><div class="water-line" style="left:' + MOISTURE_BAR_NEGATIVE_WIDTH_PCT + '%"></div></div>' + range;
}

function metric(label, value, className = "") {
  return '<div class="metric"><span>' + escapeHtml(label) + '</span><span class="' + escapeHtml(className) + '">' + escapeHtml(value) + '</span></div>';
}

function formatAge(value) {
  if (typeof value !== "number") return "--";
  const seconds = Math.max(0, Math.round(value / 1000));
  if (seconds < 60) return seconds + "s";
  const minutes = Math.floor(seconds / 60);
  return minutes + "m " + String(seconds % 60) + "s";
}

function formatDate(value) {
  const date = new Date(value);
  return Number.isNaN(date.getTime()) ? "--" : date.toLocaleString();
}

byId("connectButton").addEventListener("click", () => {
  // Disabled for the duration of the request so a slow/failed attempt plus an
  // impatient re-click can't fire two share-claim POSTs.
  const button = byId("connectButton");
  button.disabled = true;
  connectHousehold()
    .catch((error) => setNotice("Could not connect household: " + error.message, "error"))
    .finally(() => { button.disabled = false; });
});
byId("useClaimUrlButton").addEventListener("click", () => applyPairingLink(byId("claimUrlInput").value, false));
byId("scanQrButton").addEventListener("click", startQrScan);
byId("scanPhotoButton").addEventListener("click", () => byId("scanPhotoInput").click());
byId("scanPhotoInput").addEventListener("change", scanQrPhoto);
byId("stopScanButton").addEventListener("click", stopQrScan);
byId("refreshButton").addEventListener("click", () => {
  loadSnapshots().catch((error) => setNotice("Could not refresh plants: " + error.message, "error"));
});
byId("forgetButton").addEventListener("click", forgetHousehold);
window.addEventListener("pagehide", stopQrScan);
document.addEventListener("visibilitychange", () => {
  if (document.hidden) stopQrScan();
});

applyPairingParams();
renderLinkState();
if (shouldAutoConnect()) {
  connectHousehold().catch(() => {
    setNotice("Could not auto-connect from the QR link. Tap Connect to try again.", "error");
  });
} else {
  loadSnapshots().catch((error) => setNotice("Could not refresh plants: " + error.message, "error"));
}
if ("serviceWorker" in navigator && window.isSecureContext) {
  navigator.serviceWorker.register("sw.js").then((registration) => registration.update()).catch(() => {});
}
window.setInterval(() => loadSnapshots().catch((error) => console.warn("Automatic refresh failed", error)), 30000);
