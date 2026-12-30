// Runs the receiver's phone page as it is flashed, on a small stand-in for the browser and a pretend receiver, and checks
// Setup: "Learn this pot again" must never reach another probe than the one on the form, and a save must send what the form says.
// The stand-in knows only what the page uses. Something new in the page may need a line in Element below.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import vm from "node:vm";
import { sketchFolder } from "./sketch.mjs";

const VOID = new Set(["area", "br", "hr", "img", "input", "link", "meta", "path", "circle", "line", "rect"]);
const unescape = (text) => text.replace(/&(lt|gt|quot|#39|#96|amp);/g, (all, name) => ({ lt: "<", gt: ">", quot: '"', "#39": "'", "#96": "`", amp: "&" })[name]);
const kebab = (name) => name.replace(/[A-Z]/g, (letter) => "-" + letter.toLowerCase());

class Element {
  constructor(tag) {
    this.tag = tag; this.attributes = {}; this.nodes = []; this.parentElement = null; this.style = {}; this.listeners = [];
    this.dataset = new Proxy({}, {
      get: (_, name) => this.attributes["data-" + kebab(name)],
      set: (_, name, value) => { this.attributes["data-" + kebab(name)] = String(value); return true; },
      deleteProperty: (_, name) => delete this.attributes["data-" + kebab(name)],
    });
    const classes = () => (this.className || "").split(/\s+/).filter(Boolean);
    this.classList = {
      contains: (name) => classes().includes(name),
      add: (name) => this.classList.toggle(name, true),
      remove: (name) => this.classList.toggle(name, false),
      toggle: (name, on = !classes().includes(name)) => { this.className = [...classes().filter((c) => c !== name), ...(on ? [name] : [])].join(" "); return on; },
    };
  }
  get id() { return this.attributes.id ?? ""; }
  get className() { return this.attributes.class ?? ""; }
  set className(value) { this.attributes.class = value; }
  get children() { return this.nodes.filter((node) => node instanceof Element); }
  get lastElementChild() { return this.children.at(-1) ?? null; }
  get options() { return this.querySelectorAll("option"); }
  get textContent() { return this.nodes.map((node) => node instanceof Element ? node.textContent : node).join(""); }
  set textContent(value) { this.nodes = [String(value)]; }
  set innerHTML(html) { this.nodes = []; parse(html, this); }
  get value() {
    if (this.changedValue !== undefined) return this.changedValue;
    if (this.tag !== "select") return this.attributes.value ?? "";
    const chosen = this.options.find((option) => "selected" in option.attributes) ?? this.options[0];
    return chosen?.attributes.value ?? "";
  }
  set value(value) { this.changedValue = String(value); }
  get checked() { return this.changedChecked ?? "checked" in this.attributes; }
  set checked(value) { this.changedChecked = Boolean(value); }
  get min() { return this.attributes.min ?? ""; }
  get max() { return this.attributes.max ?? ""; }
  setAttribute(name, value) { this.attributes[name] = String(value); }
  removeAttribute(name) { delete this.attributes[name]; }
  appendChild(child) { child.parentElement = this; this.nodes.push(child); return child; }
  append(...children) { for (const child of children) child instanceof Element ? this.appendChild(child) : this.nodes.push(String(child)); }
  replaceChildren(...children) { this.nodes = []; this.append(...children); }
  remove() { this.parentElement.nodes = this.parentElement.nodes.filter((node) => node !== this); }
  focus() {}
  scrollIntoView() {}
  matches(selector) { return selector.split(",").some((one) => this.matchesPath(one.trim().split(/\s+/))); }
  matchesPath(path) {
    if (!this.matchesOne(path.at(-1))) return false;
    if (path.length === 1) return true;
    for (let up = this.parentElement; up; up = up.parentElement) if (up.matchesPath(path.slice(0, -1))) return true;
    return false;
  }
  matchesOne(selector) {
    let rest = selector;
    const take = (pattern) => { const found = rest.match(pattern); if (found) rest = rest.slice(found[0].length); return found; };
    let found = take(/^[a-z0-9]+/);
    if (found && this.tag !== found[0]) return false;
    while (rest) {
      if ((found = take(/^#([\w-]+)/))) { if (this.attributes.id !== found[1]) return false; }
      else if ((found = take(/^\.([\w-]+)/))) { if (!this.classList.contains(found[1])) return false; }
      else if ((found = take(/^\[([\w-]+)(?:=["']?([^"'\]]*)["']?)?\]/))) {
        if (!(found[1] in this.attributes) || (found[2] !== undefined && this.attributes[found[1]] !== found[2])) return false;
      } else if ((found = take(/^:not\((.*)\)/))) { if (this.matchesOne(found[1])) return false; }
      else if ((found = take(/^:invalid/))) {
        const number = Number(this.value);
        if (this.attributes.type !== "number" || this.value === "" || (number >= Number(this.min || -Infinity) && number <= Number(this.max || Infinity))) return false;
      } else throw new Error(`The stand-in browser does not know the selector ${selector}`);
    }
    return true;
  }
  querySelectorAll(selector) {
    if (selector.startsWith(":scope > ")) return this.children.filter((child) => child.matches(selector.slice(9)));
    return this.children.flatMap((child) => [...(child.matches(selector) ? [child] : []), ...child.querySelectorAll(selector)]);
  }
  querySelector(selector) { return this.querySelectorAll(selector)[0] ?? null; }
  closest(selector) { for (let at = this; at; at = at.parentElement) if (at.matches(selector)) return at; return null; }
  addEventListener(type, handler) { this.listeners.push({ type, handler }); }
  // Fires here and on everything around it, like the browser, and waits for the handlers that take time.
  async fire(type, key) {
    const event = { type, key, target: this, preventDefault() { this.defaultPrevented = true; } };
    for (let at = this; at; at = at.parentElement) for (const one of at.listeners) if (one.type === type) await one.handler(event);
    return event;
  }
  async type(value) { this.value = value; await this.fire("input"); await this.fire("change"); }
}

function parse(html, root) {
  let at = root;
  for (const [, comment, close, open, attributes, text] of html.matchAll(/(<!--[\s\S]*?-->)|<\/([\w-]+)>|<([\w-]+)((?:\s+[\w:-]+(?:="[^"]*")?)*)\s*\/?>|([^<]+)/g)) {
    if (text !== undefined) at.nodes.push(unescape(text));
    else if (close) { if (!VOID.has(close)) { assert.equal(at.tag, close, `</${close}> closes <${at.tag}>`); at = at.parentElement; } }
    else if (open) {
      const child = at.appendChild(new Element(open));
      for (const [, name, value = ""] of attributes.matchAll(/([\w:-]+)(?:="([^"]*)")?/g)) child.attributes[name] = unescape(value);
      if (!VOID.has(open)) at = child;
    } else assert.ok(comment);
  }
  assert.equal(at, root, `<${at.tag}> is never closed`);
}

const page = readFileSync(join(sketchFolder, "MobileAppPage.h"), "utf8").replace(/\r\n/g, "\n").match(/<!doctype html>[\s\S]*?<\/html>/)[0];
const markup = page.slice(page.indexOf("<header>"), page.indexOf("<script>"));
const scripts = [...page.matchAll(/<script>([\s\S]*?)<\/script>/g)].map((found) => found[1]);
assert.equal(scripts.length, 2, "The page has the QR library and one script of its own");

// A receiver with two plants, and the cloud.
const probe = (sensor) => ({ sensor, moistureScale: 4, moisture: 9000, ageMs: 1000 });
const receiver = {
  ui: { title: "Home", cards: [11, 12].map((sensor) => ({ sensor, plant: "Plant " + sensor, art: "sprout_pot", moisture: { dry: 120, wet: 175, auto: true } })) },
  sensors: [probe(11), probe(12)],
  resets: [],
};
const answer = (body) => ({ ok: true, status: 200, json: async () => structuredClone(body), text: async () => JSON.stringify(body) });
async function fetch(url, { method = "GET", body } = {}) {
  if (url.endsWith("/api/share-claim")) return answer({ ok: true, share: { share_token: "token" } });
  if (url.endsWith("/api/share-autocal-reset")) {
    receiver.resets.push(JSON.parse(body).sensorId);
    return answer({ ok: true, resetAt: "2026-12-26T18:00:00.000Z" });
  }
  if (url === "/ui" && method === "POST") receiver.ui = JSON.parse(body);
  if (url === "/ui") return answer(receiver.ui);
  if (url === "/data") return answer({ sensors: receiver.sensors });
  if (url === "/claim") return answer({ receiverId: "receiver", claimCode: "code" });
  if (url === "/wifi") return answer({ networkMode: "station", connectedSsid: "home" });
  return answer({ ok: true });
}

const body = new Element("body");
parse(markup, body);
const asked = [];
const timers = [];
const stored = new Map();
const document = {
  body, hidden: false, addEventListener() {}, createElement: (tag) => new Element(tag), createElementNS: (_, tag) => new Element(tag),
  getElementById: (id) => body.querySelector("#" + id), querySelector: (selector) => body.querySelector(selector), querySelectorAll: (selector) => body.querySelectorAll(selector),
};
const context = vm.createContext({
  document, fetch, console, navigator: {}, confirm: (question) => { asked.push(question); return true; },
  localStorage: { getItem: (key) => stored.get(key) ?? null, setItem: (key, value) => stored.set(key, value) },
  setInterval: (run, ms) => timers.push({ run, ms }), setTimeout, clearTimeout, AbortController, URLSearchParams,
  ResizeObserver: class { observe() {} }, requestAnimationFrame: (run) => setTimeout(run, 0),
  window: { location: { hash: "" }, history: { replaceState() {} }, scrollTo() {} },
});
for (const script of scripts) vm.runInContext(script, context);

const settle = () => new Promise((done) => setTimeout(done, 20));
const refresh = async () => { await timers.find(({ ms }) => ms === 3000).run(); await settle(); };
const $ = document.getElementById;
const plants = () => body.querySelectorAll(".plant-edit");
const field = (item, name) => item.querySelector(`[data-field="${name}"]`);
const resetShown = (item) => !item.querySelector(".reset-row").closest(".hidden");
const resetButton = (item) => item.querySelector('[data-action="reset-cal"]');
await settle();
await $("setupTab").fire("click");

assert.equal(plants().length, 2, "Setup lists the receiver's two plants");
assert.equal($("statusText").textContent, "Live");
assert.ok($("saveButton").disabled, "Nothing to save yet");
assert.ok(plants().every(resetShown), "Each plant offers the reset");

// A changed probe number hides the reset at once, and the reading that arrives every 3 seconds does not bring it back.
await field(plants()[0], "sensor").type("13");
assert.ok(!resetShown(plants()[0]), "The reset stays on screen while the form shows a probe it does not go to");
await refresh();
await refresh();
assert.ok(!resetShown(plants()[0]), "The 3 second refresh brings the reset back for a probe it does not go to");
assert.ok(resetShown(plants()[1]), "The other plant keeps its reset");
assert.ok(!$("saveButton").disabled, "The new number can be saved");

// Typing the old number again brings it back, and so does saving the new one. Then it goes to the probe on the form.
await field(plants()[0], "sensor").type("11");
assert.ok(resetShown(plants()[0]), "The old number is back, and so is the reset");
await field(plants()[0], "sensor").type("13");
await $("configForm").fire("submit");
await settle();
assert.deepEqual(receiver.ui.cards.map((card) => card.sensor), [13, 12], "The save sends the number on the form");
assert.ok(resetShown(plants()[0]), "Saved, so the reset is offered again");
await refresh();
await resetButton(plants()[0]).fire("click");
await settle();
assert.deepEqual(receiver.resets, [13], "The reset goes to the probe on the form");
assert.match(asked.at(-1), /Plant 11, probe 13\b/, "The question names the plant and the probe");

// Off for a plant with fixed levels, before and after a refresh.
field(plants()[1], "auto").checked = false;
await field(plants()[1], "auto").fire("change");
await refresh();
assert.ok(!resetShown(plants()[1]), "A plant with fixed levels has nothing to learn again");

// The plant type is optional and separate from the card's name. What the list says about it shows while typing.
const typeNote = (item) => item.querySelector("[data-type-result]").textContent;
const saveForm = async () => { await $("configForm").fire("submit"); await settle(); };
assert.ok(receiver.ui.cards.every((card) => !("plantType" in card)), "Never typed, never saved");
await field(plants()[0], "plant").type("Front window");
await field(plants()[0], "plantType").type("  monstera ");
assert.match(typeNote(plants()[0]), /Monstera.*Well supported/s, "The list's answer shows before saving");
const options = (item) => item.querySelectorAll("[data-type-options] [data-pick]");
const searchBox = field(plants()[0], "plantType");
assert.ok((await searchBox.fire("keydown", "Enter")).defaultPrevented, "An exact match must not submit Setup");
await searchBox.type("beg");
assert.equal(searchBox.attributes["aria-controls"], plants()[0].querySelector("[data-type-options]").id);
await searchBox.fire("keydown", "ArrowDown");
assert.equal(searchBox.attributes["aria-activedescendant"], options(plants()[0])[0].id);
await searchBox.type("bego");
assert.ok(!searchBox.attributes["aria-activedescendant"], "Typing clears the highlight even if the results are unchanged");
await searchBox.fire("keydown", "Escape");
assert.equal(searchBox.attributes["aria-expanded"], "false");
await searchBox.fire("keydown", "ArrowUp");
const last = options(plants()[0]).at(-1);
assert.equal(last.attributes["aria-selected"], "true", "Up reopens the list at its last option");
await searchBox.fire("keydown", "Enter");
assert.equal(searchBox.value, last.attributes["data-pick"]);
assert.equal(searchBox.attributes["aria-expanded"], "false");
await searchBox.type("  monstera ");
await field(plants()[1], "plantType").type("begonia");
assert.equal(options(plants()[1])[0].attributes["data-pick"], "Begonia (any kind)", "The search offers the kind first");
await options(plants()[1]).find((option) => option.attributes["data-pick"] === "Rex begonia").fire("click");
assert.equal(field(plants()[1], "plantType").value, "Rex begonia", "and then the exact plant");
assert.equal(options(plants()[1]).length, 0, "Choosing closes the list");
assert.match(typeNote(plants()[1]), /Rex begonia.*Growing guides say/s);
await field(plants()[1], "plantType").type("Triffid");
assert.match(typeNote(plants()[1]), /Not on the list/);
await saveForm();
assert.deepEqual(receiver.ui.cards.map(({ plant, plantType }) => [plant, plantType]), [["Front window", "monstera"], ["Plant 12", "Triffid"]],
  "The label and the type are saved apart, and a type the list does not know is kept as typed");
// A suggestion can fill a timer only when the user explicitly chooses it.
const first = plants()[0];
await field(first, "plantType").type("begonia");
assert.match(typeNote(first), /5\u20137 days/);
assert.ok(!first.querySelector("[data-use-days]"), "A soil reminder has no timer buttons");
const timer = first.querySelector('[data-field="reminder"][value="days"]');
first.querySelector('[data-field="reminder"][value="soil"]').checked = false;
timer.checked = true;
await timer.fire("change");
await field(first, "waterDays").type("12");
await field(first, "plantType").type("rex begonia");
assert.equal(field(first, "waterDays").value, "12");
await first.querySelector('[data-use-days="7"]').fire("click");
assert.equal(field(first, "waterDays").value, "7");
assert.ok(!first.querySelector('[data-use-days="7"]'), "Hide the interval already in the field");
assert.ok(first.querySelector('[data-use-days="5"]'), "Other suggested intervals remain available");
assert.equal(receiver.ui.cards[0].moisture.waterDays, undefined, "Filling a timer never saves it");
await saveForm();
assert.equal(receiver.ui.cards[0].moisture.waterDays, 7);
assert.match($("statusGrid").textContent, /Check after 5\u20137 days/);
assert.ok(!$("statusGrid").querySelector(".guide-range"));
const genusBox = field(plants()[0], "plantType");
await genusBox.type("scindapsis");
assert.equal(options(plants()[0])[0].attributes["data-pick"], "Scindapsus");
await genusBox.fire("focusout");
assert.match(typeNote(plants()[0]), /Likely Scindapsus.*General aroid advice.*Check after 7 days/s);
assert.ok(!plants()[0].querySelector("[data-use-days]"), "No duplicate shortcut for the saved seven days");
await field(plants()[0], "waterDays").type("9");
assert.ok(plants()[0].querySelector('[data-use-days="7"]'));
await plants()[0].querySelector('[data-use-days="7"]').fire("click");
await saveForm();
assert.equal(receiver.ui.cards[0].plantType, "scindapsis", "A likely spelling never silently replaces the user's text");
assert.match($("statusGrid").textContent, /Likely Scindapsus.*General aroid advice/s);
const specific = plants()[0].querySelector("[data-type-result] [data-pick]");
assert.equal(specific.dataset.pick, "Satin pothos");
await specific.fire("click");
assert.match(typeNote(plants()[0]), /Scindapsus pictus.*evenly moist/s);
await field(plants()[0], "plantType").type("Triffid");
assert.ok(!plants()[0].querySelector("[data-use-days]"));
await field(plants()[0], "plantType").type(" ");
assert.equal(typeNote(plants()[0]), "", "Left blank, nothing is said");
await saveForm();
assert.equal(receiver.ui.cards[0].moisture.waterDays, 7, "Clearing a type keeps the saved interval");
assert.ok(!("plantType" in receiver.ui.cards[0]) && receiver.ui.cards[0].plant === "Front window", "Blank removes the type and leaves the name");

console.log("PASS: Setup runs on the page as flashed, the reset only ever goes to the probe on the form, and a plant type is optional");
