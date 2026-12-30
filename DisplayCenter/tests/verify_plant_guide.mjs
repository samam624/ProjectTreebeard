// The plant type list and its lookup: the list is up to date with data/plant_moisture, a typed name finds the right plant or none,
// and plant advice never sets a moisture target.   Run: node DisplayCenter/tests/verify_plant_guide.mjs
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
  assert.ok(!("soil" in type || "probe" in type), "Trial moisture numbers stay out of the phone data");
  if (type.check) {
    const [low, high] = type.check.days;
    assert.ok(low >= 1 && low <= high && high <= 60 && type.check.source && type.check.url.startsWith("https://"));
  }
  const said = type.guides;
  if (said) {
    assert.ok(said.why, type.name + " gives a label without a reason");
    assert.ok(!said.sure || type.kinds || type.from.length >= 2, type.name + " is called well supported without the sources for it");
  }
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
assert.match(plantOptionsHtml("begonia"), /data-pick="Rex begonia".*Check after 5\u20137 days/);
assert.doesNotMatch(plantOptionsHtml("begonia"), /top inch or two|Growing guides/);
assert.equal(plantOptionsHtml("Monstera"), "", "Nothing left to choose");

const guide = (plantType, waterDays) => plantGuideHtml({ plantType, moisture: { waterDays } });
assert.equal(plantGuideHtml({ plant: "Basil" }), "", "The card name is independent of the type");
assert.equal(guide("Front window"), "");
for (const name of ["scindapsis", "Scindapsus", "Scindapsus treubii"]) {
  assert.deepEqual(search(name), ["Aroid", "Satin pothos"]);
  assert.match(plantTypeHtml(name), /Scindapsus.*General aroid advice.*Check after 7 days.*let only the surface dry/s);
  assert.match(guide(name, 7), /General aroid advice.*Check after 7 days/s);
  assert.doesNotMatch(guide(name, 7), /Satin pothos|evenly moist/);
}
assert.match(plantOptionsHtml("scindapsis"), /data-pick="Scindapsus".*Aroid.*data-pick="Satin pothos".*Scindapsus pictus/s);
assert.match(plantTypeHtml("scindapsis"), /Likely Scindapsus/);
assert.doesNotMatch(plantTypeHtml("Scindapsus"), /Likely/);
assert.match(guide("Scindapsus pictus", 7), /Satin pothos.*evenly moist/s);
assert.match(guide("nephrolepis", 7), /General fern advice/i);
assert.equal(guide("desert rose", 7), "");
assert.match(guide("begonia", 7), /Check after 5\u20137 days/);
assert.match(guide("rex begonia"), /Growing guides say: [^<]+ <span class="confidence sure">Well supported/);
assert.match(guide("succulent", 14), /14\u201321 days/);
assert.match(guide("pothos", 10), /Check after 7 days/);
for (const type of plantTypes) {
  const setup = plantTypeHtml(type.name);
  assert.ok(setup.startsWith('<details class="sub type-care"><summary>'), "Care details start closed");
  const summary = setup.split("</summary>")[0];
  assert.doesNotMatch(summary, /data-pick|href=|confidence|Growing guides/);
  if (type.check) assert.match(summary, /Check after/);
  assert.doesNotMatch(setup + guide(type.name, 10) + guide(type.name) + plantOptionsHtml(type.name), /%|full soak|guide-range/);
  assert.doesNotMatch(guide(type.name), /Check after/, "No calendar recommendation on a soil reminder");
  assert.equal(guide(type.name, 10).includes("Check after"), !!type.check, type.name);
  assert.equal(setup.includes("No day interval"), !type.check, type.name);
  assert.equal(setup.includes("Growing guides say"), !!type.guides, type.name);
  if (type.check) assert.ok(setup.includes(type.check.source));
}
assert.match(plantTypeHtml("tropical"), /Choose a plant.*data-pick="Pothos"/);
assert.ok(!plantTypeHtml('<img src=x onerror="1">').includes("<img"));
assert.equal(plantTypeHtml(""), "");
console.log("PASS: plant search, sources and day guidance stay separate from probe percentages");
