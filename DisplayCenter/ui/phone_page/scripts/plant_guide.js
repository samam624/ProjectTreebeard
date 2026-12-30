// What published research says about when to water, for the plant type entered in Setup. The Status cards and Setup use it.
// The list itself, plantTypes, is generated: plant_types.js. How it is made: data/plant_moisture/README.md.
// This is advice beside the reading. Only a deliberate timer choice followed by Save changes a reminder.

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

// A genus can point to a listed species without identifying it. Use the broader group's advice until
// the user picks that species. Allow one spelling slip in a long genus only if the match is unique.
function plantMatch(text) {
  const typed = plainPlantName(text);
  const type = findPlantType(typed);
  const genus = typed.split(" ")[0];
  if (!typed || type?.kinds) return { type };
  if (type && (plainPlantName(type.name) === typed || (typed !== genus && plantNames().has(typed)))) return { type };
  let candidate = type;
  let spelling = genus;
  if (!candidate && genus.length >= 6) {
    for (const entry of plantTypes) for (const name of entry.genus ?? []) {
      if (Math.abs(genus.length - name.length) > 1 || lettersApart(genus, name) !== 1) continue;
      if (candidate) return { type };
      candidate = entry;
      spelling = name;
    }
  }
  if (!candidate?.genus?.includes(spelling)) return { type };
  // Never resolve overlapping groups by their order in the file.
  const groups = candidate.kinds ? [candidate] : plantTypes.filter(g => g.kinds?.includes(candidate.name) && (g.guides || g.check));
  if (groups.length !== 1) return { type };
  const group = groups[0];
  const name = spelling[0].toUpperCase() + spelling.slice(1);
  return { type: group, genus: name, tentative: spelling !== genus, species: candidate === group ? null : candidate };
}

function matchTitle(match) {
  const { type, genus, tentative } = match;
  if (!genus) return type.name;
  return (tentative ? "Likely " : "") + genus + " \u00b7 General " + type.name.toLowerCase() + " advice";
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
  const match = plantMatch(typed);
  if (match.species) return [match, { type: match.species, as: match.species.sci }];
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
function plantOptionsHtml(typed, listId = "plant-options") {
  const found = searchPlantTypes(typed);
  if (found.length === 1 && found[0].type === findPlantType(typed)) return "";
  return found.map(({ type, as, genus }, index) => {
    const advice = type.check ? checkInterval(type.check) : type.guides?.text;
    const name = genus || type.name;
    const hint = genus ? type.name : type.kinds ? (type.name.includes("(") ? "" : "any kind") : as;
    return `<button type="button" role="option" id="${listId}-${index}" tabindex="-1" aria-selected="false" data-pick="${escapeAttr(name)}"><b>${escapeHtml(name)}</b>` +
      `${hint ? " (" + escapeHtml(hint) + ")" : ""}${advice ? "<small>" + escapeHtml(advice) + "</small>" : ""}</button>`;
  }).join("");
}

// An interval tells someone when to check the soil. It has no relationship to the reading or the alert threshold.
function checkInterval({ days: [low, high] }) {
  const days = low === high ? plural(low, "day") : low + "\u2013" + high + " days";
  return "Check after " + days;
}

function plantAdvice(type, { showDays, details }) {
  const { check, guides } = type;
  let html = "";
  if (details && check) {
    html += `<p><b>${escapeHtml(check.scope)}</b> &middot; ${escapeHtml(check.note)} <a href="${escapeAttr(check.url)}" target="_blank" rel="noopener">${escapeHtml(check.source)}</a></p>`;
  } else if (showDays && check) {
    html += `<p><b>${escapeHtml(check.scope)} \u00b7 ${checkInterval(check)}</b> from the last watering. Feel the soil first.</p>`;
  } else if (details) html += "<p>No day interval on file. Check the soil before watering.</p>";
  if (guides) {
    const label = guides.sure ? "Well supported" : "Uncertain";
    html += `<p>Growing guides say: ${escapeHtml(guides.text)}. <span class="confidence ${guides.sure ? "sure" : ""}">${label}</span>` +
      (details ? " " + escapeHtml(guides.why) + "." : "") + "</p>";
  }
  return html + [type.amount, type.note].filter(Boolean).map((text) => `<p>${escapeHtml(text)}</p>`).join("");
}

function plantGuideHtml(card) {
  const match = plantMatch(card.plantType);
  const { type } = match;
  if (!type) return "";
  const advice = plantAdvice(type, { showDays: Boolean(waterDaysFor(card)) });
  return advice ? `<div class="guide"><p><b>${escapeHtml(matchTitle(match))}</b></p>${advice}</div>` : "";
}

// Only the days editor offers these buttons. Picking a plant never changes the reminder.
function dayChoicesHtml(typed, currentDays) {
  const check = plantMatch(typed).type?.check;
  if (!check) return "";
  const choices = [...new Set(check.days)].filter(days => days !== currentDays).map(days =>
    `<button class="ghost" type="button" data-use-days="${days}">Use ${plural(days, "day")}</button>`);
  return choices.length ? `<div class="type-kinds">${choices.join("")}</div>` : "";
}

function plantTypeHtml(typed) {
  if (!typed) return "";
  const match = plantMatch(typed);
  const { type, species } = match;
  if (!type) {
    const similar = similarPlantType(typed);
    return `<p class="type-miss">Not on the list. Reminders work as usual.${similar ? " Did you mean <b>" + escapeHtml(similar.name) + "</b>?" : ""}</p>`;
  }
  const sources = type.from.map(([who, says]) => `<li>${escapeHtml(who)}: ${escapeHtml(says)}</li>`).join("");
  const choices = species ? [species.name] : type.kinds;
  const brief = type.check ? checkInterval(type.check) : type.guides?.text || "No day interval on file";
  return `<details class="sub type-care"><summary><span><b>${escapeHtml(matchTitle(match))}</b><span>${escapeHtml(brief)}</span></span></summary>` +
    '<div class="care-details">' +
    (!type.kinds && type.sci && type.sci !== type.name ? `<p><i>${escapeHtml(type.sci)}</i></p>` : "") +
    (choices ? `<p>Choose a plant for more specific advice.</p><div class="type-kinds">${choices.map((name) => `<button type="button" class="ghost" data-pick="${escapeAttr(name)}">${escapeHtml(name)}${species ? " (" + escapeHtml(species.sci) + ")" : ""}</button>`).join(" ")}</div>` : "") +
    plantAdvice(type, { details: true }) +
    (sources ? `<details class="sub"><summary>${plural(type.from.length, "guide")}</summary><ul>${sources}</ul></details>` : "") +
    `<a href="${PLANT_LIST_URL}" target="_blank" rel="noopener">Links to every source</a></div></details>`;
}
