// Setup page: WiFi, the household link, sound and the screen.
let wifiInfo = null;
let soundInfo = null;

async function loadWifi() {
  wifiInfo = await getJson("/wifi");
  renderWifi();
}

// The setup network's name comes from the firmware (AP_SSID, served as /wifi's setupSsid),
// never a literal here, so renaming it is one line in the sketch. It was MSV2-Display until
// build rename-pass2-v3 (2026-11-20).
function setupSsidName() {
  return (wifiInfo && wifiInfo.setupSsid) || "the receiver's setup WiFi";
}

// currentNetworkMode() in the sketch: station, reconnecting, local-only or access-point.
function needsWifiSetup() {
  return wifiInfo?.networkMode === "access-point";
}

function renderWifi() {
  if (!wifiInfo) return;
  document.querySelectorAll(".setup-ssid").forEach((el) => { el.textContent = setupSsidName(); });
  const mode = wifiInfo.networkMode || "unknown";
  const connected = wifiInfo.connectedSsid || "";
  const configured = wifiInfo.configuredSsid || "";
  const localOnly = Boolean(wifiInfo.localOnly);
  $("wifiPanel").classList.toggle("first", needsWifiSetup());
  $("wifiSsidInput").value = configured || connected || "";
  $("wifiLocalOnlyInput").checked = localOnly;
  $("wifiStatusText").textContent = mode === "station" ? "Connected to " + (connected || "home WiFi")
    : mode === "reconnecting" ? "Reconnecting to " + (configured || "home WiFi")
    : mode === "local-only" ? "Working without home WiFi" : "Not connected";
  $("wifiHelpText").textContent = localOnly
    ? `The receiver is working on its own. Join ${setupSsidName()} to reach it. To use home WiFi, turn off "Use without home WiFi" and enter the network below.`
    : mode === "station" ? "Change this only to move the receiver to a different network."
    : `${wifiInfo.joinProblem ? wifiInfo.joinProblem + ". " : ""}Enter your home WiFi. It must be a 2.4 GHz network.`;
  updateWifiControls();
}

function updateWifiControls() {
  const localOnly = $("wifiLocalOnlyInput").checked;
  $("wifiSsidInput").disabled = localOnly;
  $("wifiPasswordInput").disabled = localOnly;
  if (localOnly) $("wifiPasswordInput").value = "";
}

async function loadClaim() {
  claimInfo = await getJson("/claim");
  renderClaim();
}

function renderClaim() {
  if (!claimInfo) return;
  $("receiverIdText").textContent = claimInfo.receiverId || "--";
  $("claimCodeText").textContent = claimInfo.claimCode || "--";
  $("copyClaimUrlButton").disabled = $("openClaimUrlButton").disabled = !claimInfo.claimUrl;
  renderClaimQr();
  $("claimNotice").textContent = claimInfo.claimUrl
    ? "Scan this with your phone camera, or open the link on this phone. You only need to do it once."
    : "The app link appears here once the receiver is on home WiFi.";
}

function renderClaimQr() {
  const url = claimInfo?.claimUrl || "";
  $("claimQrBox").classList.toggle("hidden", !url);
  if (!url) return;
  $("claimQrText").textContent = url;
  // Rendered fully client-side with the vendored qrcode-generator library (see the
  // <script> block above this one) instead of a third-party image service - the
  // pairing receiverId/claimCode never leaves the phone, and this still works when
  // the phone has no internet route at all (e.g. viewing this page over the
  // receiver's own local-only setup AP).
  try {
    const qr = qrcode(0, "M");
    qr.addData(url);
    qr.make();
    $("claimQrImage").src = qr.createDataURL(6, 8);
  } catch (error) {
    console.error("Could not render pairing QR code", error);
  }
}

// The receiver needs the time for its quiet hours; with no cloud, this phone is its clock.
async function sendTime() {
  await fetch("/clock", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ utcMs: Date.now() })
  }).catch(() => {});
}

async function loadSound() {
  await sendTime();
  soundInfo = await getJson("/sound");
  renderSound();
}

function renderSound() {
  if (!soundInfo) return;
  $("soundEnabledInput").checked = Boolean(soundInfo.enabled);
  if (soundInfo.volume != null) {
    $("soundVolumeInput").value = soundInfo.volume;
    $("soundVolumeValue").textContent = soundInfo.volume + "%";
  }
  const fill = (id, options, current) => {
    if (!Array.isArray(options)) return;
    $(id).innerHTML = options.map((o) => `<option value="${escapeHtml(o.key)}">${escapeHtml(o.label)}</option>`).join("");
    if (current) $(id).value = current;
  };
  fill("soundStartupInput", soundInfo.startupOptions, soundInfo.startupSound);
  fill("soundWaterInput", soundInfo.waterOptions, soundInfo.waterSound);
  showSoundStatus();
}

function showSoundStatus() {
  $("soundStatusText").textContent = $("soundEnabledInput").checked
    ? "On, volume " + $("soundVolumeInput").value + "%" : "Off";
}

// Volume saves on release and plays the chime at the new level; the button replays it.
async function postSound(body, okText) {
  try {
    const reply = await postJson("/sound", body);
    if (reply.played === false) okText = okText.startsWith("Playing") ? "Not played" : okText.replace(/\.$/, "");
    $("soundNotice").textContent = reply.played === false ? okText + ": the receiver is silent from 8 pm to 10 am." : okText;
    showSoundStatus();
  } catch (error) {
    $("soundNotice").textContent = "Not saved. " + error.message;
  }
}

// Saves immediately on toggle - no separate save button for a single on/off setting.
async function saveSound() {
  const enabled = $("soundEnabledInput").checked;
  try {
    await postJson("/sound", { enabled });
    $("soundNotice").textContent = enabled ? "Sounds are on." : "Sounds are off.";
  } catch (error) {
    $("soundEnabledInput").checked = !enabled;
    $("soundNotice").textContent = "Not saved. " + error.message;
  }
  showSoundStatus();
}

function showOrientation(flipped) {
  $("displayFlippedInput").checked = flipped;
  $("orientationStatusText").textContent = flipped ? "Upside down" : "Normal way up";
}

async function loadOrientation() {
  showOrientation(Boolean((await getJson("/orientation")).flipped));
}

async function saveOrientation() {
  const flipped = $("displayFlippedInput").checked;
  try {
    await postJson("/orientation", { flipped });
    showOrientation(flipped);
    $("orientationNotice").textContent = "Saved.";
  } catch (error) {
    showOrientation(!flipped);
    $("orientationNotice").textContent = "Not saved. " + error.message;
  }
}

async function copyText(value, notice) {
  if (!value) return;
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(value);
    } else {
      const input = document.createElement("textarea");
      input.value = value;
      input.setAttribute("readonly", "");
      input.style.position = "fixed";
      input.style.left = "-9999px";
      input.style.top = "0";
      document.body.appendChild(input);
      input.focus();
      input.select();
      input.setSelectionRange(0, input.value.length);
      const copied = document.execCommand("copy");
      document.body.removeChild(input);
      if (!copied) throw new Error("copy command failed");
    }
    $("claimNotice").textContent = notice;
  } catch (error) {
    $("claimNotice").textContent = "Copy failed. Press and hold this value: " + value;
  }
}

async function saveWifi() {
  const ssid = $("wifiSsidInput").value.trim();
  const password = $("wifiPasswordInput").value;
  const localOnly = $("wifiLocalOnlyInput").checked;
  if (!localOnly && !ssid) {
    $("wifiNotice").textContent = "Enter the network name first.";
    return;
  }
  $("wifiNotice").textContent = "Saving...";
  try {
    await postJson("/wifi", { ssid, password, localOnly });
    $("wifiPasswordInput").value = "";
    $("wifiNotice").textContent = localOnly
      ? `Saved. The receiver is restarting. Join ${setupSsidName()} to reach it.`
      : "Saved. The receiver is restarting. Put this phone back on your home WiFi and watch the receiver's screen for your plants.";
  } catch (error) {
    $("wifiNotice").textContent = "Not saved. " + error.message;
  }
}

async function forgetWifi() {
  if (!confirm("Forget the home WiFi? The receiver restarts and stops uploading until you set up WiFi again.")) return;
  $("wifiNotice").textContent = "Forgetting...";
  try {
    await postJson("/wifi", undefined, "DELETE");
    $("wifiPasswordInput").value = "";
    $("wifiNotice").textContent = `Forgotten. The receiver is restarting. Join ${setupSsidName()} to set up WiFi again.`;
  } catch (error) {
    $("wifiNotice").textContent = "Not changed. " + error.message;
  }
}

$("wifiSaveButton").addEventListener("click", saveWifi);
$("wifiForgetButton").addEventListener("click", forgetWifi);
$("wifiLocalOnlyInput").addEventListener("change", updateWifiControls);
$("wifiShowPasswordInput").addEventListener("change", () => {
  $("wifiPasswordInput").type = $("wifiShowPasswordInput").checked ? "text" : "password";
});
$("soundEnabledInput").addEventListener("change", saveSound);
$("displayFlippedInput").addEventListener("change", saveOrientation);
$("soundVolumeInput").addEventListener("input", () => {
  $("soundVolumeValue").textContent = $("soundVolumeInput").value + "%";
});
$("soundVolumeInput").addEventListener("change", () => {
  const volume = Number($("soundVolumeInput").value);
  postSound({ volume, play: "water" }, "Volume " + volume + "% saved.");
});
$("soundTestButton").addEventListener("click", () => postSound({ play: "water" }, "Playing the water alert."));
$("soundPlayStartupButton").addEventListener("click", () => postSound({ play: "startup" }, "Playing the startup sound."));
$("soundStartupInput").addEventListener("change", () => {
  postSound({ startupSound: $("soundStartupInput").value, play: "startup" }, "Startup sound saved.");
});
$("soundWaterInput").addEventListener("change", () => {
  postSound({ waterSound: $("soundWaterInput").value, play: "water" }, "Water alert sound saved.");
});
$("copyReceiverIdButton").addEventListener("click", () => copyText(claimInfo?.receiverId, "Receiver ID copied."));
$("copyClaimCodeButton").addEventListener("click", () => copyText(claimInfo?.claimCode, "Claim code copied."));
$("copyClaimUrlButton").addEventListener("click", () => copyText(claimInfo?.claimUrl, "App link copied."));
$("openClaimUrlButton").addEventListener("click", () => {
  if (claimInfo?.claimUrl) window.location.href = claimInfo.claimUrl;
});
