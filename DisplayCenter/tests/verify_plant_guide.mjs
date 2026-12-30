// The plant type list and its lookup: the list is up to date with data/plant_moisture, a typed name finds the right plant or none,
// and a card says the range in words that fit its probe.   Run: node DisplayCenter/tests/verify_plant_guide.mjs
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import vm from "node:vm";

const here = dirname(fileURLToPath(import.meta.url));
for (const [script, ...args] of [["../scripts/build_plant_types.py", "--check"], ["test_build_plant_types.py"]]) {
  const run = spawnSync(process.env.PYTHON || "python", [join(here, script), ...args], { encoding: "utf8" });
  if (run.error) throw run.error;
  assert.equal(run.status, 0, run.stdout + run.stderr);
}

const page = join(here, "../ui/phone_page/scripts");
const context = vm.createContext({});
vm.runInContext(["shared.js", "plant_types.js", "plant_guide.js", "status.js"].map((name) => readFileSync(join(page, name), "utf8")).join("\n") +
  "\nglobalThis.page = { plantTypes, findPlantType, similarPlantType, plainPlantName, plantGuideHtml, plantTypeHtml, searchPlantTypes, plantOptionsHtml };",
  Object.assign(context, { document: { getElementById: () => null }, artImages: {} }));
const { plantTypes, findPlantType, similarPlantType, plainPlantName, plantGuideHtml, plantTypeHtml, searchPlantTypes, plantOptionsHtml } = context.page;
const found = (text) => findPlantType(text)?.name ?? null;

// Every entry is whole, and every name on the list finds its own entry and no other.
const owner = new Map();
for (const type of plantTypes) {
  for (const range of [type.soil, type.probe]) if (range) assert.ok(range[0] >= 0 && range[0] <= range[1] && range[1] <= 100, type.name + ": " + range);
  assert.equal(Boolean(type.soil), Boolean(type.probe), type.name);
  assert.equal(Boolean(type.none), !type.soil && !type.guides, type.name + " must say something, or why it cannot");
  for (const said of [type.soil && type, type.guides]) if (said) {
    assert.ok(said.why, type.name + " gives a label without a reason");
    assert.ok(!said.sure || type.kinds || type.from.length >= 2, type.name + " is called well supported without the sources for it");
  }
  assert.ok(type.kinds || type.from.length, type.name + " names no source");
  for (const [who, says] of type.from) assert.ok(who && says, type.name + " has a source without a name or a figure");
  for (const name of [type.name, type.sci, ...type.also]) if (name) {
    assert.equal(found(name), type.name, `"${name}"`);
    const key = plainPlantName(name);
    assert.equal(owner.get(key) ?? type.name, type.name, `"${name}" names two plants`);
    owner.set(key, type.name);
  }
}

// What people type.
assert.equal(found("  BASIL "), "Basil");
assert.equal(found("Ocimum basilicum"), "Basil");
assert.equal(found("ocimum  basilicum 'Genovese'"), "Basil");
assert.equal(found("tomatoes"), "Tomato");
assert.equal(found("tropical"), "Tropical houseplant");
assert.equal(found("Leafy"), "Leafy houseplant");
assert.equal(found("Hoya kerrii 'Variegata'"), "Hoya");
assert.equal(found("Begonia maculata"), "Begonia (any kind)", "A species that is not listed falls back to its genus");
// Nothing typed, or nothing known, is never an answer. A name that only contains another plant's name is another plant.
for (const text of ["", "   ", null, undefined, "Front window", "desert rose", "xyz", "'", "<b>"]) assert.equal(findPlantType(text), null, String(text));
assert.equal(similarPlantType("lime basil mix").name, "Basil");
assert.equal(similarPlantType("Front window"), null);

// The search: general kinds first, then the exact plant.
const search = (text) => Array.from(searchPlantTypes(text), ({ type }) => type.name);
assert.ok(searchPlantTypes("").every(({ type }) => type.kinds), "Before anything is typed: the general kinds");
assert.deepEqual(search("").slice(0, 2), ["Leafy houseplant", "Succulent"]);
assert.equal(new Set(search("")).size, plantTypes.filter((type) => type.kinds).length);
for (const [text, first] of [["beg", "Begonia (any kind)"], ["Begonia", "Begonia (any kind)"], ["succulents", "Succulent"], ["leafy plant", "Leafy houseplant"],
  ["rex beg", "Rex begonia"], ["aloe vera", "Aloe vera"], ["epiprem", "Pothos"], ["monsterra", "Monstera"], ["begnia", "Begonia (any kind)"], ["Begonia maculata", "Begonia (any kind)"], ["rose", "Rose"]]) {
  assert.equal(search(text)[0], first, text);
}
assert.ok(search("begonia").includes("Rex begonia") && search("begonia").includes("Wax begonia"), "A kind is followed by its plants");
assert.ok(search("succulent").includes("Jade plant"), "Also those that do not carry its name");
for (const text of ["Triffid", "xyz"]) assert.equal(search(text).length, 0, `"${text}" found ${search(text)}`);
for (const type of plantTypes) assert.equal(search(type.name)[0], type.name, "Every plant is found by its own name");
assert.match(plantOptionsHtml("begonia", true), /data-pick="Rex begonia".*top inch or two/);
assert.match(plantOptionsHtml("begonia", true), /75–85% left \(uncertain\)/);
assert.match(plantOptionsHtml("begonia", false), /65% of a full soak \(uncertain\)/);
assert.equal(plantOptionsHtml("Monstera", true), "", "Nothing left to choose");

// The card.
const msv4 = { moistureScale: 4, autoCal: { ready: true, waterLeft: 62 } };
const guide = (plantType, reading = msv4, shown = 62) => plantGuideHtml({ plantType }, reading, shown);
assert.equal(plantGuideHtml({ plant: "Basil" }, msv4, 62), "", "The card's name is never taken for its plant type");
assert.equal(guide("Front window"), "");
assert.match(guide("basil"), /watered at about \d+\u2013\d+% left\. <span class="confidence sure">Well supported</, "Two of three labs agree");
assert.match(guide("alocasia"), /watered at about \d+\u2013\d+% left\. <span class="confidence ">Uncertain</, "One lab is not enough");
assert.match(guide("aloe vera"), /% left\. <span class="confidence ">Uncertain</, "Trials for gel yield water far wetter than growing guides allow");
assert.ok(!guide("basil").includes("now 62%"), "The number is on the card already");
assert.match(guide("basil", msv4, null), /\(now 62%\)/, "On the days reminder the reading is said beside the range");
assert.match(guide("basil", { moistureScale: 3, autoCal: { ready: true } }, 40), /of a full soak left in the soil/, "An older probe's percent is another scale");
assert.match(guide("pothos"), /Growing guides say: [^<]+ <span class="confidence sure">Well supported</);
for (const type of plantTypes) {
  const labels = guide(type.name).match(/class="confidence/g)?.length ?? 0;
  assert.equal(labels, Boolean(type.soil) + Boolean(type.guides), type.name + ": one label for each statement about when to water");
}
// Setup.
for (const type of plantTypes) assert.ok(plantTypeHtml(type.name, true).includes(type.none ?? (type.soil ? "rough conversion" : "Growing guides say")), type.name);
assert.match(plantTypeHtml("tropical", true), /Choose a plant.*data-pick="Pothos"/);
assert.ok(!plantTypeHtml('<img src=x onerror="1">', true).includes("<img"), "Typed text never becomes markup");
assert.equal(plantTypeHtml("", true), "", "Left blank, Setup says nothing");
assert.match(plantTypeHtml("basil", true), /The reminder below stays as you set it/);

console.log(`PASS: ${plantTypes.length} plant types; names, ranges, labels and card wording`);
