// What published research says about when to water, for the plant type entered in Setup. The Status cards and Setup use it.
// The list itself, plantTypes, is generated: plant_types.js. How it is made: data/plant_moisture/README.md.
// This is advice beside the reading. It never changes a reminder, an alert or the probe's LED.

// "Begonia rex 'Escargot'" and "BEGONIA  REX" are the same plant: no case, accents, cultivar in quotes, hybrid sign or punctuation.
function plainPlantName(text) {
  return String(text ?? "").toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "")
    .replace(/(^|\s)(['"\u2018\u201c])[^'"\u2019\u201d]+['"\u2019\u201d](?=\s|$)/g, " ")
    .replace(/['\u2019]/g, "").replace(/\u00d7/g, " ").replace(/[^a-z0-9]+/g, " ").replace(/ x /g, " ").trim();
}

const PLANT_LIST_URL = "https://github.com/samam624/ProjectTreebeard/blob/main/data/plant_moisture/PLANT_LIST.md";

let plantNameIndex = null;
function plantNames() {
  if (!plantNameIndex) {
    plantNameIndex = new Map();
    for (const type of plantTypes) for (const name of [type.name, type.sci, ...type.also]) if (name) plantNameIndex.set(plainPlantName(name), type);
  }
  return plantNameIndex;
}

// The entry a typed plant type means, or null. Only a whole name counts: "desert rose" is not a rose. A scientific name whose
// species is not listed falls back to its genus where the list has one entry for the whole genus.
function findPlantType(text) {
  const typed = plainPlantName(text);
  if (!typed) return null;
  const names = plantNames();
  for (const form of [typed, typed.replace(/ (plant|plants)$/, ""), typed.replace(/s$/, ""), typed.replace(/es$/, "")]) {
    if (names.has(form)) return names.get(form);
  }
  const genus = typed.split(" ")[0];
  return plantTypes.find((type) => type.genus?.includes(genus)) ?? null;
}

// For a name that is not on the list: the longest listed name inside it, as a question and never as an answer.
function similarPlantType(text) {
  const typed = " " + plainPlantName(text) + " ";
  let best = null;
  for (const [name, type] of plantNames()) {
    if (name.length > 2 && typed.includes(" " + name + " ") && name.length > (best?.length ?? 0)) best = { length: name.length, type };
  }
  return best?.type ?? null;
}

// How many letters to add, drop or change to get from one word to the other.
function lettersApart(a, b) {
  let row = Array.from({ length: b.length + 1 }, (_, j) => j);
  for (let i = 1; i <= a.length; i++) {
    const next = [i];
    for (let j = 1; j <= b.length; j++) next[j] = Math.min(row[j] + 1, next[j - 1] + 1, row[j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
    row = next;
  }
  return row[b.length];
}

// The search behind the plant type box: [{ type, as }], best first. as is the other name that matched, if it was not the plant's own.
// Nothing typed gives the general kinds. A typed kind comes first, then the plants of that name, then the other plants of that kind.
const MOST_FOUND = 12;
function searchPlantTypes(text) {
  const typed = plainPlantName(text);
  if (!typed) {
    // Put the examples from the field hint within reach on a small phone.
    const examples = [findPlantType("leafy plant"), findPlantType("succulent")];
    const groups = plantTypes.filter((type) => type.kinds && !examples.includes(type)).sort((a, b) => b.kinds.length - a.kinds.length);
    return [...examples, ...groups].map((type) => ({ type }));
  }
  const look = (words) => plantTypes.flatMap((type) => {
    let best = null;
    [type.name, type.sci, ...type.also].forEach((name, order) => {
      const plain = plainPlantName(name), parts = plain.split(" ");
      if (!plain || !words.every((word) => parts.some((part) => part.startsWith(word) || part === word.replace(/s$/, "")))) return;
      const rank = plain === words.join(" ") ? 0 : (type.kinds ? 1 : 2) + (plain.startsWith(words[0]) ? 0 : 0.5) + (order ? 0.2 : 0);
      if (!best || rank < best.rank) best = { type, rank, as: order ? name : "" };
    });
    return best ? [best] : [];
  }).sort((a, b) => a.rank - b.rank);
  const words = typed.split(" ");
  let found = look(words);
  if (!found.length && words.length > 1) found = look(words.filter((word) => !/^plants?$/.test(word)));
  if (!found.length) {
    const other = findPlantType(text) ?? similarPlantType(text);      // "Begonia maculata" is a begonia
    if (other) found = [{ type: other }];
  }
  if (!found.length && typed.length > 3) {
    const slips = typed.length > 6 ? 2 : 1;
    const near = new Map();
    for (const [name, type] of plantNames()) {
      const apart = Math.min(...[name, ...name.split(" ")].map((word) => lettersApart(typed, word)));
      if (apart <= slips && apart < (near.get(type) ?? 9)) near.set(type, apart);
    }
    found = [...near].sort((a, b) => a[1] - b[1] || Boolean(b[0].kinds) - Boolean(a[0].kinds)).map(([type]) => ({ type }));
  }
  if (found[0]?.type.kinds) {
    const listed = new Set(found.map(({ type }) => type));
    for (const kind of found[0].type.kinds) {
      const type = findPlantType(kind);
      if (type && !listed.has(type)) found.push({ type });
    }
  }
  return found.slice(0, MOST_FOUND).map(({ type, as }) => ({ type, as }));
}

// The suggestions under the box, each with its watering advice in short.
function plantOptionsHtml(typed, comparable, listId = "plant-options") {
  const found = searchPlantTypes(typed);
  if (found.length === 1 && found[0].type === findPlantType(typed)) return "";
  return found.map(({ type, as }, index) => {
    const level = type.soil ? (comparable ? percentRange(type.probe) + " left" : percentRange(type.soil) + " of a full soak") : "";
    const advice = [type.guides?.text, level && level + (type.sure ? " (trial estimate)" : " (uncertain)")].filter(Boolean).join(" \u00b7 ") || "no watering point published";
    return `<button type="button" role="option" id="${listId}-${index}" tabindex="-1" aria-selected="false" data-pick="${escapeAttr(type.name)}"><b>${escapeHtml(type.name)}</b>` +
      `${as && !type.kinds ? " " + escapeHtml(as) : ""}${type.kinds && !type.name.includes("(") ? " (any kind)" : ""}<small>${escapeHtml(advice)}</small></button>`;
  }).join("");
}

const percentRange = ([low, high]) => low === high ? low + "%" : low + "\u2013" + high + "%";

// What trials found, in the words that fit the probe, or "" without a number. Only an MSV4 probe's "water left" can be compared
// with research at all, and only roughly. Older probes count between their own driest and wettest reading, so they get the soil's figure.
function trialRange(type, comparable) {
  if (!type.soil) return "";
  const lead = type.kinds ? "Trials suggest watering this group at about " : "In trials it grew best when watered at about ";
  return lead + (comparable ? percentRange(type.probe) + " left" : percentRange(type.soil) + " of a full soak left in the soil");
}

const confidenceLabel = (sure) => `<span class="confidence ${sure ? "sure" : ""}">${sure ? "Well supported" : "Uncertain"}</span>`;

// What the list says about when and how much, as paragraphs. Every statement about when to water carries its own label.
// why adds the reason for each label: Setup has the room, a card does not.
function plantAdvice(type, comparable, now, why) {
  const line = (text, sure, reason) => `<p>${escapeHtml(text)}. ${confidenceLabel(sure)}${why ? " " + escapeHtml(reason) + "." : ""}</p>`;
  return (type.soil ? line(trialRange(type, comparable) + now, type.sure, type.why) : "") +
    (type.guides ? line("Growing guides say: " + type.guides.text, type.guides.sure, type.guides.why) : "") +
    [type.amount, type.note].filter(Boolean).map((text) => `<p>${escapeHtml(text)}</p>`).join("");
}

// The lines on a plant's card, or "" without a plant type the list can say something about.
function plantGuideHtml(card, reading, shownPercent) {
  const type = findPlantType(card.plantType);
  if (!type || type.none) return "";
  const comparable = (Number(reading.moistureScale) || 4) === 4;
  const left = reading.autoCal?.ready && !reading.moistureStale ? reading.autoCal.waterLeft : null;
  // On the days reminder the card shows days, so the reading to compare with is said here.
  const now = type.soil && comparable && left != null && shownPercent == null ? " (now " + left + "%)" : "";
  return `<div class="guide"><p><b>${escapeHtml(type.name)}</b></p>${plantAdvice(type, comparable, now, false)}</div>`;
}

// Setup, under the plant type: what the list says, how sure that is and why, and who says so.
function plantTypeHtml(typed, comparable) {
  if (!typed) return "";
  const type = findPlantType(typed);
  if (!type) {
    const similar = similarPlantType(typed);
    return `<p class="type-miss">Not on the list, so the card shows no range. Reminders work as usual.${similar ? " Did you mean <b>" + escapeHtml(similar.name) + "</b>?" : ""}</p>`;
  }
  const trials = type.soil ? "<p>" + (comparable ? `The probe's number is a rough conversion from ${percentRange(type.soil)} of a full soak. ` : "") +
    "Trials look for the most growth, usually in a bright greenhouse, so a plant indoors can often wait longer.</p>" : "";
  const sources = type.from.map(([who, says]) => `<li>${escapeHtml(who)}: ${escapeHtml(says)}</li>`).join("");
  return `<p><b>${escapeHtml(type.name)}</b>${!type.kinds && type.sci && type.sci !== type.name ? " (" + escapeHtml(type.sci) + ")" : ""}</p>` +
    (type.kinds ? `<p>Choose a plant for more specific advice.</p><div class="type-kinds">${type.kinds.map((name) => `<button type="button" class="ghost" data-pick="${escapeAttr(name)}">${escapeHtml(name)}</button>`).join(" ")}</div>` : "") +
    (type.none ? `<p>${escapeHtml(type.none)}, so the card shows no range.</p>` : plantAdvice(type, comparable, "", true)) + trials +
    (sources ? `<details class="sub"><summary>${plural(type.from.length, "source")}</summary><ul>${sources}</ul><a href="${PLANT_LIST_URL}" target="_blank" rel="noopener">Links to every source</a></details>` : "") +
    "<p>The reminder below stays as you set it.</p>";
}
