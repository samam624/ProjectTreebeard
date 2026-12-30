// Setup page: the plants. The plant type a person types is looked up in plant_guide.js, and only advises. The presets below are
// something else: starting levels for an older probe whose automatic learning is off.
// Dry/wet thresholds are in the oscillator sensor's raw units. The probe firmware
// now inverts its raw frequency reading (higher = wetter, matching the field name -
// see MOISTURE_INVERT_CEILING in MSV2_Moisture_BLE_Sleep.ino), so dry < wet again,
// same ordering as the original pre-oscillator scale, just different absolute
// numbers. Provisional until per-species soil calibration data replaces these.
const presets = {
  custom: { label: "Custom", dry: null, wet: null },
  herb: { label: "Herbs", dry: 120, wet: 175 },
  tropical: { label: "Tropical", dry: 125, wet: 180 },
  succulent: { label: "Succulent", dry: 110, wet: 155 },
  fern: { label: "Fern", dry: 135, wet: 190 },
  dryHouseplant: { label: "Dry houseplant", dry: 115, wet: 170 }
};
const temperatureCompensationOptions = [
  ["learning", "Learn only — keep readings unchanged"],
  ["active", "Apply after two daily checks"],
  ["off", "Off"]
];
const MAX_PLANTS = 16;

// Forces one sensor's learned range back into "learning" mode from fresh data (see
// docs/STATUS_HANDOFF.md's redesign item 3) - for cases like moving a probe to a new
// plant/pot, where the old learned range no longer means anything. Server-side, this
// just moves the calibration window's lower bound forward (msv2_reset_sensor_calibration);
// History-tab data is untouched. Same share-token pattern as loadHistory.
// Supabase returns an ISO timestamp. Migration 048 delivers it to
// the receiver in whole seconds. A different probe's reset cannot confirm this one.
function checkSavedReset(status) {
  const reading = readings[status.dataset.resetSensor];
  const saved = Number(reading?.autoCal?.receiverSlope?.savedResetAt);
  if (saved >= Number(status.dataset.resetAt)) {
    status.textContent = "Reset saved on the receiver. Learning from new readings.";
    delete status.dataset.resetAt;
  }
}

async function resetSensorCalibration(button) {
  const index = button.dataset.index;
  const sensorId = Number(button.dataset.sensor);
  const plant = button.closest(".plant-edit").querySelector("[data-name]").textContent;
  if (!confirm(`Learn this pot again for ${plant}, probe ${sensorId}? The card says "learning" until enough new readings have come in.`)) {
    return;
  }
  const status = document.querySelector(`[data-reset-status="${index}"]`);
  button.disabled = true;
  if (status) {
    delete status.dataset.resetAt;
    status.textContent = "Resetting...";
  }
  try {
    let token = await getOrMintShareToken();
    const post = (t) => fetch(SHARE_API_BASE + "/api/share-autocal-reset", {
      method: "POST",
      headers: { "Content-Type": "application/json", "Authorization": "Bearer " + t },
      body: JSON.stringify({ receiverId: claimInfo.receiverId, sensorId }),
    });
    let response = await post(token);
    if (response.status === 401) {
      token = await getOrMintShareToken(true);
      response = await post(token);
    }
    const body = await response.json();
    if (!response.ok || !body.ok) {
      throw new Error(body.error || ("HTTP " + response.status));
    }
    // The reset above went straight to Supabase - this receiver has no way to know
    // it happened otherwise, and would keep showing the stale pre-reset range for up
    // to ~10 minutes (its normal autocal poll cadence). Nudge it to refresh in ~10s
    // instead. Best-effort: the reset itself already succeeded either way, so a
    // failure here just means the usual ~10-minute wait instead of ~10 seconds.
    try {
      await fetch("/autocal-refresh", { method: "POST" });
    } catch (refreshErr) {
      // ignored - see comment above
    }
    if (status) {
      const scale = Number(readings[sensorId]?.moistureScale);
      const stamp = Math.floor(Date.parse(body.resetAt) / 1000);
      if (scale && scale !== 4) {
        status.textContent = "Reset received by the cloud. The receiver will refresh its calibration.";
      } else if (stamp > 0) {
        status.dataset.resetSensor = String(sensorId);
        status.dataset.resetAt = String(stamp);
        status.textContent = "Waiting for the receiver to save the reset. Keep it online and in range of the probe. This can take up to 10 minutes.";
      } else {
        status.textContent = "The cloud accepted the reset. Check the receiver for Learning before relying on this pot.";
      }
    }
    await loadReadings();
    renderStatus();
  } catch (err) {
    if (status) status.textContent = "Reset failed: " + err.message;
  } finally {
    button.disabled = false;
  }
}

// The settings as last loaded or saved, as collectConfig() writes them: anything different is an unsaved change.
let savedConfigText = "";
function hasUnsavedChanges() {
  return Boolean(config) && JSON.stringify(collectConfig()) !== savedConfigText;
}

function updateSaveBar() {
  const changed = hasUnsavedChanges();
  $("saveButton").disabled = $("reloadButton").disabled = !changed;
  $("saveButton").textContent = changed ? "Save to display" : "No changes to save";
}

function renderEditors(openIndex = -1) {
  const editorList = $("editorList");
  editorList.innerHTML = "";
  config.cards.forEach((card, index) => {
    const dry = Number(card.moisture?.dry ?? card.dry ?? 120);
    const wet = Number(card.moisture?.wet ?? card.wet ?? 175);
    const presetName = presetFor(dry, wet);
    const autoEnabled = Boolean(card.moisture?.auto);
    // MSV4 estimated water left, 5 to 60 percent. Blank uses 10.
    const waterLine = Number(card.moisture?.waterLine);
    const waterLineValue = Number.isFinite(waterLine) && waterLine > 0 ? String(waterLine) : "";
    // 2026-12-17: the watering timer. Days between waterings for this pot. 2026-12-24 (maintainer: "a toggle for the
    // x amount of days or the 10% rule"): the Soil moisture / Number of days choice is saved as this field alone, set
    // for the timer and absent for the soil rule, which is how the receiver and the cloud already read it.
    const waterDaysValue = waterDaysFor(card) ? String(waterDaysFor(card)) : "";
    const temperatureCompensation = ["off", "learning", "active"].includes(
      card.moisture?.temperatureCompensation)
      ? card.moisture.temperatureCompensation
      : "learning";
    const item = document.createElement("details");
    item.className = "panel plant-edit";
    item.open = index === openIndex;
    item.innerHTML = `
      <summary>${artPreview(card.art || "sprout_pot")}<span class="panel-title"><span data-name></span><small data-about></small></span></summary>
      <div class="stack">
        <label>Card name<input data-field="plant" data-index="${index}" value="${escapeAttr(card.plant || "")}" maxlength="24" autocomplete="off">
          <span>Your own label, such as Front window.</span></label>
        <div class="stack">
          <label>Plant type (optional)<input data-field="plantType" data-index="${index}" value="${escapeAttr(card.plantType || "")}" maxlength="40"
            role="combobox" aria-expanded="false" aria-autocomplete="list" aria-controls="plant-options-${index}"
            placeholder="Search plants, e.g. Begonia" autocomplete="off" autocapitalize="none" spellcheck="false">
            <span>Choose a group like succulent or leafy plant, or search by name.</span></label>
          <div class="type-options hidden" id="plant-options-${index}" role="listbox" aria-label="Plant types" data-type-options></div>
          <div class="type-result" data-type-result></div>
        </div>
        <div class="row">
          <label>Probe number<input type="number" min="1" max="16" inputmode="numeric" data-field="sensor" data-index="${index}" value="${card.sensor || index + 1}"></label>
          <label>Picture<select data-field="art" data-index="${index}">${options(artOptions, card.art || "sprout_pot")}</select></label>
        </div>
        <div class="stack auto-settings msv4-only">
          <fieldset class="reminder-mode">
            <legend>Remind me by</legend>
            <label><input type="radio" name="reminder-${index}" value="soil" data-field="reminder" data-index="${index}" ${waterDaysValue ? "" : "checked"}>Soil moisture</label>
            <label><input type="radio" name="reminder-${index}" value="days" data-field="reminder" data-index="${index}" ${waterDaysValue ? "checked" : ""}>Number of days</label>
          </fieldset>
          <label class="days-setting">Days after watering<input type="number" min="1" max="60" step="1" inputmode="numeric" data-field="waterDays" data-index="${index}" value="${waterDaysValue}">
            <span>The count starts when the probe goes into the soil. Every watering or soaking rain restarts it by itself.</span></label>
          <div class="type-result" data-day-choices></div>
          <label class="line-setting">Remind me at this much water left (%)<input type="number" min="5" max="60" step="1" placeholder="10" inputmode="numeric" data-field="waterLine" data-index="${index}" value="${waterLineValue}">
            <span>10% unless you change it. A higher number reminds you sooner. The reminder stays on until watering.</span></label>
        </div>
        <p class="notice older-only">This older probe learns its own watering point, so there is no reminder to set.</p>
        <details class="sub">
          <summary>More settings</summary>
          <div class="stack">
            <label class="switch">Learn wet and dry levels by itself<input type="checkbox" data-field="auto" data-index="${index}" ${autoEnabled ? "checked" : ""}>
              <span>Leave this on. Watering reminders need it.</span></label>
            <div class="stack manual-settings">
              <label>Starting levels<select data-field="preset" data-index="${index}">${presetOptions(presetName)}</select><span>Fills in both readings below.</span></label>
              <div class="row">
                <label>Dry reading<input type="number" min="0" max="4095" data-field="dry" data-index="${index}" value="${dry}"></label>
                <label>Wet reading<input type="number" min="0" max="4095" data-field="wet" data-index="${index}" value="${wet}"></label>
              </div>
            </div>
            <label class="msv3-only">Temperature correction<select data-field="temperatureCompensation" data-index="${index}">${options(temperatureCompensationOptions, temperatureCompensation)}</select></label>
            <div class="stack reset-row">
              <button type="button" class="ghost" data-action="reset-cal" data-index="${index}" data-sensor="${card.sensor || index + 1}">Learn this pot again</button>
              <span class="notice" data-reset-status="${index}">Use this after moving the probe to another pot. Your history stays saved.</span>
            </div>
            <button type="button" class="danger" data-action="delete" data-index="${index}">Remove plant</button>
          </div>
        </details>
      </div>
    `;
    if (!autoEnabled) item.querySelector(".sub").open = true;
    updateEditor(item);
    editorList.appendChild(item);
  });
}

// The days a plant starts with when it is first switched to the timer.
const DEFAULT_TIMER_DAYS = 10;
function reminderByDays(item) {
  return item.querySelector('[data-field="reminder"][value="days"]').checked;
}

// Some settings apply to one probe generation only. The probe says which it is in every reading (moistureScale: 1
// MSV2, 2 and 3 MSV3, 4 MSV4). Before it has been heard, it is taken for the current one, MSV4. Hiding a setting
// never changes its saved value.
function showProbeSettings(item) {
  const field = (name) => item.querySelector('[data-field="' + name + '"]');
  const scale = Number(readings[field("sensor").value]?.moistureScale) || 4;
  const auto = field("auto").checked;
  item.querySelectorAll(".auto-settings").forEach((el) => el.classList.toggle("hidden", !auto || (el.matches(".msv4-only") && scale !== 4)));
  // The reset goes to the number the button was drawn with, so it is hidden while the box above says another one.
  const resets = Number(item.querySelector('[data-action="reset-cal"]').dataset.sensor);
  item.querySelector(".reset-row").classList.toggle("hidden", !auto || resets !== Number(field("sensor").value));
  item.querySelector(".older-only").classList.toggle("hidden", scale === 4 || !auto);
  item.querySelector(".msv3-only").classList.toggle("hidden", scale !== 2 && scale !== 3);
  const typed = field("plantType").value.trim();
  setHtml(item.querySelector("[data-type-result]"), plantTypeHtml(typed));
  const timer = reminderByDays(item);
  setHtml(item.querySelector("[data-day-choices]"), auto && timer && scale === 4 ? dayChoicesHtml(typed) : "");
  const days = Number(field("waterDays").value) || DEFAULT_TIMER_DAYS;
  const about = !auto ? "fixed levels" : scale !== 4 ? "learns its own watering point"
    : timer ? "every " + plural(days, "day")
    : "reminder at " + (Number(field("waterLine").value) || DEFAULT_REMINDER_LINE) + "% water left";
  const text = "Probe " + (field("sensor").value || "?") + ", " + about;
  const line = item.querySelector("[data-about]");
  if (line.textContent !== text) line.textContent = text;
}

function updateEditor(item) {
  const field = name => item.querySelector('[data-field="' + name + '"]');
  const auto = field("auto").checked;
  const timer = reminderByDays(item);
  item.querySelectorAll(".manual-settings input, .manual-settings select").forEach(el => el.disabled = auto);
  field("waterDays").disabled = !auto || !timer;
  field("waterLine").disabled = !auto || timer;
  item.querySelector(".manual-settings").classList.toggle("hidden", auto);
  item.querySelector(".line-setting").classList.toggle("hidden", timer);
  item.querySelector(".days-setting").classList.toggle("hidden", !timer);
  showProbeSettings(item);
  const n = Number(field("sensor").dataset.index) + 1;
  item.querySelector("[data-name]").textContent = field("plant").value.trim() || "Plant " + n;
  item.querySelector("summary img").src = artSrc(field("art").value);
}

function options(pairs, selected) {
  return pairs.map(([value, label]) => `<option value="${value}" ${value === selected ? "selected" : ""}>${label}</option>`).join("");
}

function presetOptions(selected) {
  return Object.entries(presets).map(([value, preset]) => `<option value="${value}" ${value === selected ? "selected" : ""}>${preset.label}</option>`).join("");
}

function presetFor(dry, wet) {
  for (const [name, preset] of Object.entries(presets)) {
    if (preset.dry === dry && preset.wet === wet) return name;
  }
  return "custom";
}

function collectConfig() {
  const next = JSON.parse(JSON.stringify(config));
  next.title = $("titleInput").value.trim() || "Plant Monitoring Center";
  next.cards = Array.isArray(next.cards) ? next.cards : [];
  document.querySelectorAll("[data-field]").forEach((input) => {
    const index = Number(input.dataset.index);
    const field = input.dataset.field;
    const card = next.cards[index];
    if (!card) return;
    if (!card.moisture) card.moisture = {};
    if (field === "plant") card.plant = input.value.trim() || ("Probe " + (card.sensor || index + 1));
    if (field === "plantType") {
      if (input.value.trim()) card.plantType = input.value.trim();
      else delete card.plantType;
    }
    if (field === "sensor") card.sensor = Number(input.value || index + 1);
    if (field === "art") card.art = input.value;
    if (field === "auto") card.moisture.auto = input.checked;
    if (field === "temperatureCompensation") card.moisture.temperatureCompensation = input.value;
    if (field === "dry") card.moisture.dry = Number(input.value || 0);
    if (field === "wet") card.moisture.wet = Number(input.value || 0);
    if (field === "waterDays") {
      const days = Number(input.value);
      if (reminderByDays(input.closest(".plant-edit"))) {
        card.moisture.waterDays = days > 0 ? Math.round(Math.max(1, Math.min(60, days))) : DEFAULT_TIMER_DAYS;
      } else {
        delete card.moisture.waterDays;
      }
    }
    if (field === "waterLine") {
      const line = Number(input.value);
      if (input.value.trim() !== "" && Number.isFinite(line) && line > 0) {
        card.moisture.waterLine = Math.round(Math.max(5, Math.min(60, line)));
      } else {
        delete card.moisture.waterLine;
      }
    }
  });
  syncLayoutWithCards(next);
  return next;
}

function layoutForCardCount(count) {
  const total = Math.max(1, Math.min(MAX_PLANTS, Number(count) || 1));
  if (total === 1) return { columns: 1, rows: 1 };
  if (total === 2) return { columns: 2, rows: 1 };
  if (total === 3) return { columns: 3, rows: 1 };
  if (total === 4) return { columns: 2, rows: 2 };
  if (total <= 6) return { columns: 3, rows: 2 };
  if (total <= 8) return { columns: 4, rows: 2 };
  if (total === 9) return { columns: 3, rows: 3 };
  if (total <= 12) return { columns: 4, rows: 3 };
  return { columns: 4, rows: 4 };
}

function syncLayoutWithCards(next) {
  const layout = layoutForCardCount(next.cards.length);
  next.layout = {
    type: next.layout?.type || "grid",
    orientation: next.layout?.orientation || "landscape",
    columns: layout.columns,
    rows: layout.rows,
    gap: Number(next.layout?.gap ?? 6),
    padding: Number(next.layout?.padding ?? 6)
  };
}

function nextSensorId(cards) {
  const used = new Set((cards || []).map((card) => Number(card.sensor || 0)).filter(Boolean));
  for (let sensor = 1; sensor <= MAX_PLANTS; sensor += 1) {
    if (!used.has(sensor)) return sensor;
  }
  return Math.min(MAX_PLANTS, (cards || []).length + 1);
}

function addPlantCard() {
  if (!config) return;
  const saved = config;
  config = collectConfig();
  if (config.cards.length >= MAX_PLANTS) {
    config = saved;
    $("setupNotice").textContent = "The display holds up to 16 plants.";
    return;
  }
  const sensor = nextSensorId(config.cards);
  config.cards.push({
    sensor,
    plant: "Plant " + sensor,
    art: "sprout_pot",
    moisture: { dry: 120, wet: 175, auto: true, temperatureCompensation: "learning" }
  });
  syncLayoutWithCards(config);
  renderEditors(config.cards.length - 1);
  $("editorList").lastElementChild.querySelector("[data-field=plant]").focus();
  $("setupNotice").textContent = "Set the probe number to the one on the probe in this pot, then save.";
  updateSaveBar();
}

// The search under the plant type box. Any other text is fine too.
function showTypeOptions(item, open) {
  const box = item.querySelector("[data-type-options]");
  const input = item.querySelector('[data-field="plantType"]');
  const options = open ? plantOptionsHtml(input.value, box.id) : "";
  setHtml(box, options);
  // Consecutive prefixes can have identical results, in which case setHtml keeps the previous buttons.
  box.querySelector('[aria-selected="true"]')?.setAttribute("aria-selected", "false");
  input.removeAttribute("aria-activedescendant");
  box.scrollTop = 0;
  box.classList.toggle("hidden", !options);
  input.setAttribute("aria-expanded", String(Boolean(options)));
}

function pickPlantType(button) {
  const item = button.closest(".plant-edit");
  item.querySelector('[data-field="plantType"]').value = button.dataset.pick;
  showTypeOptions(item, false);
  updateEditor(item);
  updateSaveBar();
}

async function saveConfig(event) {
  event.preventDefault();
  // The browser's own check cannot point at a box inside a closed plant: it would refuse to save without a word.
  const wrong = [...$("editorList").querySelectorAll("input:invalid")].find((input) => !input.closest(".hidden"));
  if (wrong) {
    for (let el = wrong.closest("details"); el; el = el.parentElement.closest("details")) el.open = true;
    wrong.reportValidity();
    $("setupNotice").textContent = "Not saved. One number is out of range.";
    return;
  }
  // Collect into a local candidate, not the shared `config` - mutating the shared
  // one before the save is confirmed made a failed/rejected save (e.g. an expired
  // admin session) look like it took effect: the Status tab reads `config` too, so
  // it would show the new range even though the receiver's file never changed.
  const candidate = collectConfig();
  if (candidate.cards.length > MAX_PLANTS) {
    $("setupNotice").textContent = "The display holds up to 16 plants. Remove some before saving.";
    return;
  }
  const sensorIds = candidate.cards.map((card) => Number(card.sensor || 0));
  const duplicateSensorId = sensorIds.find((id, index) => sensorIds.indexOf(id) !== index);
  if (duplicateSensorId) {
    $("setupNotice").textContent = `Two plants use probe ${duplicateSensorId}. Give each plant its own probe number.`;
    return;
  }
  $("saveButton").disabled = true;
  $("saveButton").textContent = "Saving...";
  try {
    await postJson("/ui", candidate);
    config = candidate;
    savedConfigText = JSON.stringify(candidate);
    $("setupNotice").textContent = "Saved. The display changes within a few seconds.";
    await loadConfig().catch(() => {});   // the save went through, whether or not this re-read does
  } catch (err) {
    $("setupNotice").textContent = "Not saved. " + err.message;
  }
  updateSaveBar();
}

$("reloadButton").addEventListener("click", async () => {
  try {
    await loadConfig();
    $("setupNotice").textContent = "Changes undone.";
  } catch (error) {
    $("setupNotice").textContent = "Could not reach the receiver. Your changes are still here, not saved.";
  }
});
$("addPlantButton").addEventListener("click", addPlantCard);
$("configForm").addEventListener("submit", saveConfig);
$("titleInput").addEventListener("input", updateSaveBar);
$("editorList").addEventListener("focusin", (event) => {
  if (event.target.dataset.field === "plantType") showTypeOptions(event.target.closest(".plant-edit"), true);
});
$("editorList").addEventListener("focusout", (event) => {
  if (event.target.dataset.field === "plantType") showTypeOptions(event.target.closest(".plant-edit"), false);
});
// Pressing a suggestion must not take the focus first: that would close the list before the tap counts.
$("editorList").addEventListener("mousedown", (event) => {
  if (event.target.closest("[data-type-options]")) event.preventDefault();
});
$("editorList").addEventListener("keydown", (event) => {
  const input = event.target;
  if (input.dataset.field !== "plantType" || event.isComposing) return;
  const arrow = event.key === "ArrowDown" || event.key === "ArrowUp";
  if (!arrow && event.key !== "Enter" && event.key !== "Escape") return;
  // Even an exact match with no suggestions must not submit the entire settings form.
  event.preventDefault();
  const item = input.closest(".plant-edit");
  if (event.key === "Escape") return showTypeOptions(item, false);
  if (arrow && item.querySelector("[data-type-options]").classList.contains("hidden")) showTypeOptions(item, true);
  const options = [...item.querySelectorAll("[data-type-options] [data-pick]")];
  if (!options.length) return;
  const current = item.querySelector('[data-type-options] [aria-selected="true"]');
  if (event.key === "Enter") return current ? pickPlantType(current) : showTypeOptions(item, false);
  current?.setAttribute("aria-selected", "false");
  const at = options.indexOf(current);
  const next = event.key === "ArrowDown" ? options[at + 1] ?? options[0] : options[at - 1] ?? options.at(-1);
  next.setAttribute("aria-selected", "true");
  input.setAttribute("aria-activedescendant", next.id);
  next.scrollIntoView({ block: "nearest" });
});
$("editorList").addEventListener("input", event => {
  if (event.target.dataset.field === "plantType") showTypeOptions(event.target.closest(".plant-edit"), true);
  if (event.target.dataset.field) updateEditor(event.target.closest(".plant-edit"));
  updateSaveBar();
});
$("editorList").addEventListener("change", (event) => {
  const input = event.target;
  const item = input.closest(".plant-edit");
  if ((input.dataset.field === "waterDays" || input.dataset.field === "waterLine") && Number(input.value) > 0) {
    input.value = Math.round(Math.max(input.min, Math.min(input.max, Number(input.value))));   // what will be saved
  }
  if (input.dataset.field === "reminder" || input.dataset.field === "waterDays") {
    // Never leave the timer without a number. On "change", not "input", so the box can be cleared to retype it.
    const days = item.querySelector('[data-field="waterDays"]');
    if (reminderByDays(item) && !(Number(days.value) > 0)) days.value = DEFAULT_TIMER_DAYS;
  }
  const preset = input.dataset.field === "preset" ? presets[input.value] : null;
  if (preset && preset.dry != null) {
    item.querySelector('[data-field="dry"]').value = preset.dry;
    item.querySelector('[data-field="wet"]').value = preset.wet;
  }
  if (input.dataset.field) updateEditor(item);
  updateSaveBar();
});
$("editorList").addEventListener("click", (event) => {
  const pick = event.target.closest("[data-pick]");
  if (pick) return pickPlantType(pick);
  const useDays = event.target.closest("[data-use-days]");
  if (useDays) {
    const item = useDays.closest(".plant-edit");
    item.querySelector('[data-field="waterDays"]').value = useDays.dataset.useDays;
    updateEditor(item);
    updateSaveBar();
    return;
  }
  const resetButton = event.target.closest("button[data-action='reset-cal']");
  if (resetButton) {
    resetSensorCalibration(resetButton);
    return;
  }
  const button = event.target.closest("button[data-action='delete']");
  if (!button) return;
  const index = Number(button.dataset.index);
  if (!confirm("Remove this plant from the display? It goes away when you save.")) return;
  config = collectConfig();
  config.cards.splice(index, 1);
  syncLayoutWithCards(config);
  renderEditors();
  $("setupNotice").textContent = "Plant removed. Save to update the display.";
  updateSaveBar();
});
