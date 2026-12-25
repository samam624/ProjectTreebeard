#!/usr/bin/env node
// Builds the hosted app (cloud/web/plant-dashboard: index.html is Plants, history.html is History) from the
// receiver's own Status and History tabs, so there is ONE implementation of each: the one in
// DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/MobileAppPage.h.
//
//   node cloud/scripts/build_dashboard_history.mjs          write both pages and their assets
//   node cloud/scripts/build_dashboard_history.mjs --check  exit 1 if they are out of date
//
// It copies, unchanged: the receiver page's stylesheet, its <section id="historyView"> markup, its
// History script (niceHistoryStep() through loadHistoryInner()) and the History event wiring. The two
// receiver-only token functions are dropped; cloud/scripts/dashboard_history/host.js supplies the
// rest (household token, receiver id, card config). For Plants it copies the Status tab's script (what a card
// says, and renderStatus()); dashboard_history/plants.js supplies connecting a phone and reading snapshots.
// Asset names carry a content hash because Netlify serves /assets/* as immutable. The service worker's
// cache is named after the same hash, so every change replaces the whole cached app.
//
// Running this does not deploy anything. Netlify deploys use monthly credits, so regenerate, test
// locally, and deploy only when the maintainer asks:  netlify deploy --prod  (from the repo root).

import { readFileSync, writeFileSync, readdirSync, unlinkSync, existsSync } from "node:fs";
import { createHash } from "node:crypto";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(here, "..", "..");
const receiverPagePath = join(repoRoot, "DisplayCenter", "arduino", "Treebeard_ESP32_Display_Runtime", "MobileAppPage.h");
const dashboardRoot = join(repoRoot, "cloud", "web", "plant-dashboard");
const sourceRoot = join(here, "dashboard_history");
const checkOnly = process.argv.includes("--check");

const lf = (text) => text.replace(/\r\n/g, "\n");
const fail = (message) => {
  console.error("build_dashboard_history: " + message);
  process.exit(1);
};

function onlyIndex(text, marker, what) {
  const at = text.indexOf(marker);
  if (at < 0) fail(`${what}: marker not found: ${JSON.stringify(marker)}`);
  if (text.indexOf(marker, at + 1) >= 0) fail(`${what}: marker is not unique: ${JSON.stringify(marker)}`);
  return at;
}

// Text from `start` up to (not including) `end`, the first `end` after `start`.
function slice(text, start, end, what) {
  const from = onlyIndex(text, start, what);
  const to = text.indexOf(end, from + start.length);
  if (to < 0) fail(`${what}: end marker not found after start: ${JSON.stringify(end)}`);
  return text.slice(from, to);
}

const receiverSource = lf(readFileSync(receiverPagePath, "utf8"));
const page = slice(receiverSource, 'const char TREEBEARD_MOBILE_APP_HTML[] PROGMEM = R"rawliteral(', ')rawliteral";', "receiver page");

// 1. Stylesheet: the receiver page's whole <style> block.
const css = slice(page, "  <style>\n", "\n  </style>", "stylesheet").replace("  <style>\n", "") + "\n";

// 2. Markup: the History view, shown (the receiver hides it behind its own tab bar).
const sectionOpen = '    <section id="historyView" class="hidden">';
let section = slice(page, sectionOpen, "\n    </section>\n", "History markup") + "\n    </section>";
section = section.replace(sectionOpen, '    <section id="historyView">');

// 3. Script: the History helpers and loader, minus the receiver's own token minting.
let core = slice(page, "    function niceHistoryStep(", "    // Forces one sensor's learned range back", "History script");
const tokenBlock = slice(core, "    function shareTokenStorageKey() {", "    async function fetchHistoryPage(", "receiver token functions");
const tokenFunctions = [...tokenBlock.matchAll(/^    (?:async )?function (\w+)\(/gm)].map((m) => m[1]).sort();
if (tokenFunctions.join(",") !== "getOrMintShareToken,shareTokenStorageKey") {
  fail(`the block dropped for the receiver's token functions now defines ${tokenFunctions.join(", ")}; update this generator`);
}
core = core.replace(tokenBlock, "");
if (!core.includes("async function loadHistoryInner(")) fail("History script no longer contains loadHistoryInner()");

// 4. Wiring: the receiver's History event listeners, from its init block.
const wiringStart = '    $("historySensorSelect").addEventListener("change", loadHistory);';
const wiringEndLine = '    $("historyBatteryMvButton").addEventListener("click", () => setBatteryHistoryUnit("mv"));';
const wiring = slice(page, wiringStart, wiringEndLine, "History wiring") + wiringEndLine + "\n";

// 5. Plants: the Status tab's script, from what a percent means to the finished cards.
const statusCore =
  slice(page, "    const pct = (value, dry, wet) => {", "    const labelFor = ", "status percent helpers") +
  slice(page, "    function setHtml(element, html) {", "    // ====", "setHtml") +
  slice(page, "    function wateredAgoText(", "    function renderDiagnostics() {", "Status script");
const statusIds = [...statusCore.matchAll(/\$\(\s*["'`]([A-Za-z0-9_-]+)["'`]\s*\)/g)].map((m) => m[1]);
const unknownStatusIds = statusIds.filter((id) => !["statusGrid", "statusSummary"].includes(id));
if (unknownStatusIds.length) fail(`the Status script uses elements that plants.js does not supply: ${unknownStatusIds.join(", ")}`);
if (/fetch\(/.test(statusCore)) fail("the Status script now fetches something; plants.js draws from the cloud snapshot only");
const plantsTemplate = lf(readFileSync(join(sourceRoot, "plants.template.html"), "utf8"));
const plantsHost = lf(readFileSync(join(sourceRoot, "plants.js"), "utf8"));
const plantsMarker = "  // @@RECEIVER_STATUS@@\n";
onlyIndex(plantsHost, plantsMarker, "plants.js");
const plantsJs = plantsHost.replace(plantsMarker, () =>
  "    // ---- BEGIN copied from MobileAppPage.h by cloud/scripts/build_dashboard_history.mjs (edit it there) ----\n" +
  statusCore +
  "    // ---- END copied from MobileAppPage.h ----\n");
const plantsPageIds = new Set([...plantsTemplate.matchAll(/\bid="([^"]+)"/g)].map((m) => m[1]));
const missingOnPlants = [...plantsHost.matchAll(/byId\("([^"]+)"\)/g)].map((m) => m[1]).filter((id) => !plantsPageIds.has(id));
if (missingOnPlants.length) fail(`plants.js uses element ids that are not on the Plants page: ${missingOnPlants.join(", ")}`);

// Every element the copied script touches must exist on the generated page.
const template = lf(readFileSync(join(sourceRoot, "history.template.html"), "utf8"));
const host = lf(readFileSync(join(sourceRoot, "host.js"), "utf8"));
const pageIds = new Set([...(section + template).matchAll(/\bid="([^"]+)"/g)].map((m) => m[1]));
const usedIds = new Set([...(core + wiring).matchAll(/\$\(\s*["'`]([A-Za-z0-9_-]+)["'`]\s*\)/g)].map((m) => m[1]));
const missing = [...usedIds].filter((id) => !pageIds.has(id));
if (missing.length) fail(`the History script uses element ids that are not on the History page: ${missing.join(", ")}`);
// The copied script may only reach the receiver's local server through the names host.js replaces.
const localFetch = (core + wiring).match(/fetch\(\s*["'`]\/[^"'`]*/g);
if (localFetch) fail(`the History script now fetches from the receiver itself: ${localFetch.join(", ")}`);

const hostMarker = "// @@RECEIVER_HISTORY@@";
onlyIndex(host, hostMarker, "host.js");
const generated =
  "// ---- BEGIN copied from MobileAppPage.h by cloud/scripts/build_dashboard_history.mjs (edit it there) ----\n" +
  core + "\n" + wiring +
  "// ---- END copied from MobileAppPage.h ----";
const js = host.replace(hostMarker, () => generated);

const rev = createHash("sha256").update(css).update("\0").update(section).update("\0").update(js).update("\0").update(template)
  .update("\0").update(plantsTemplate).update("\0").update(plantsJs)
  .digest("hex").slice(0, 10);
const html = template.replaceAll("@@REV@@", rev).replace("@@HISTORY_SECTION@@", () => section);
const plantsHtml = plantsTemplate.replaceAll("@@REV@@", rev);

// 6. Service worker: its cache name and the generated files it precaches. The rest of sw.js is written by hand.
const swPath = join(dashboardRoot, "sw.js");
const sw = readFileSync(swPath, "utf8");
const swBegin = "  // @@GENERATED_ASSETS_BEGIN (written by cloud/scripts/build_dashboard_history.mjs)\n";
const swEnd = "  // @@GENERATED_ASSETS_END\n";
const swCacheLine = /^const TREEBEARD_CACHE = "[^"]*";/m;
if (!swCacheLine.test(sw)) fail("sw.js: the TREEBEARD_CACHE line was not found");
const swRegion = slice(lf(sw), swBegin, swEnd, "sw.js");
const swNext = lf(sw).replace(swRegion, () => swBegin +
  `  "/history.html",\n  "/assets/history.${rev}.css",\n  "/assets/history.${rev}.js",\n  "/assets/plants.${rev}.js",\n`)
  .replace(swCacheLine, `const TREEBEARD_CACHE = "display-center-${rev}";`);

const outputs = [
  [join(dashboardRoot, "index.html"), plantsHtml],
  [join(dashboardRoot, "history.html"), html],
  [join(dashboardRoot, "assets", `history.${rev}.css`), css],
  [join(dashboardRoot, "assets", `history.${rev}.js`), js],
  [join(dashboardRoot, "assets", `plants.${rev}.js`), plantsJs],
  [swPath, swNext],
];
const stale = readdirSync(join(dashboardRoot, "assets"))
  .filter((name) => /^(history|plants)\.[0-9a-f]+\.(js|css)$/.test(name) && !name.includes(`.${rev}.`));

if (checkOnly) {
  // Line endings are ignored: with core.autocrlf a checkout can hold the .html/.css as CRLF.
  const outdated = outputs.filter(([path, text]) => !existsSync(path) || lf(readFileSync(path, "utf8")) !== text).map(([path]) => path);
  if (outdated.length || stale.length) {
    fail("the hosted app is out of date with MobileAppPage.h or cloud/scripts/dashboard_history. Re-run without --check.\n  " +
      [...outdated, ...stale.map((name) => join(dashboardRoot, "assets", name) + " (stale)")].join("\n  "));
  }
  console.log(`PASS hosted app matches MobileAppPage.h (rev ${rev})`);
} else {
  for (const [path, text] of outputs) writeFileSync(path, text);
  for (const name of stale) unlinkSync(join(dashboardRoot, "assets", name));
  console.log(`Wrote index.html, history.html, their assets (rev ${rev}) and the sw.js cache list` +
    (stale.length ? `; removed ${stale.join(", ")}` : "") + ".");
  console.log("Not deployed. Test locally. Deploy to Netlify only when the maintainer asks for it.");
}
