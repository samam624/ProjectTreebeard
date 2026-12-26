// What more than one page uses.
const $ = (id) => document.getElementById(id);
let config = null;
let readings = {};

const artSrc = (value) => artImages[value] || artImages.sprout_pot;
const artPreview = (value, className = "") => `<img class="${className}" src="${artSrc(value)}" alt="">`;

function escapeHtml(value) {
  return String(value).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}

function escapeAttr(value) {
  return escapeHtml(value).replace(/`/g, "&#96;");
}

async function getJson(path) {
  const response = await fetch(path, { cache: "no-store" });
  if (!response.ok) throw new Error("HTTP " + response.status);
  return response.json();
}

async function postJson(path, body, method = "POST") {
  const response = await fetch(path, {
    method,
    headers: { "Content-Type": "application/json" },
    body: body === undefined ? undefined : JSON.stringify(body)
  });
  if (!response.ok) throw new Error(await parseErrorText(response));
  return response.json().catch(() => ({}));
}

// Shared by every save's error path so a non-OK response always reads as a sentence instead of
// the raw JSON landing in the UI verbatim. The most common one is the receiver's edit window
// (isAdminActionAllowed() in the sketch).
async function parseErrorText(response) {
  const bodyText = await response.text();
  let message = bodyText;
  try {
    message = JSON.parse(bodyText).error || bodyText;
  } catch (parseErr) { /* not JSON - keep the raw response text */ }
  return /admin session expired/.test(message)
    ? "The receiver accepts changes for 15 minutes after it starts, and for 15 minutes after each save. Unplug it, plug it back in, then try again."
    : message || "HTTP " + response.status;
}
