// The dashboard: laying the cards out from /ui.json, repainting only what changed, the moving art, and putting back
// whichever full screen was showing.
#pragma once

bool layoutWantsLandscape(JsonObject layout)
{
  const char* orientation = layout["orientation"] | "landscape";
  return strcmp(orientation, "portrait") != 0;
}

DashboardGrid gridForCardCount(size_t count)
{
  size_t total = count == 0 ? 1 : count;
  if (total == 1)
  {
    return {1, 1};
  }
  if (total == 2)
  {
    return {2, 1};
  }
  if (total == 3)
  {
    return {3, 1};
  }
  if (total == 4)
  {
    return {2, 2};
  }
  if (total <= 6)
  {
    return {3, 2};
  }
  if (total <= 8)
  {
    return {4, 2};
  }
  if (total == 9)
  {
    return {3, 3};
  }
  if (total <= 12)
  {
    return {4, 3};
  }
  return {4, 4};
}

const char* firstString(JsonObject object, const char* key)
{
  JsonVariant value = object[key];
  if (value.is<const char*>())
  {
    const char* text = value.as<const char*>();
    if (text != nullptr && text[0] != '\0')
    {
      return text;
    }
  }
  return nullptr;
}

// A card's name, kept on its PlantArtSlot by cachePlantArtSlot(): later paints no longer have the JSON.
void resolvePlantName(JsonObject card, uint16_t sensorId, char* out, size_t outSize)
{
  const char* plant = firstString(card, "plant");
  if (plant == nullptr)
  {
    plant = firstString(card, "label");
  }
  if (plant == nullptr)
  {
    plant = firstString(card, "name");
  }
  if (plant == nullptr)
  {
    plant = firstString(card, "title");
  }
  if (plant == nullptr)
  {
    snprintf(out, outSize, "Probe %u", sensorId);
  }
  else
  {
    strlcpy(out, plant, outSize);
  }
}

// The dry and wet readings a card's percent is worked out from: the learned ones when the card is on
// automatic and they are ready, otherwise the manual (or preset) range from ui.json, which the slot
// keeps. autoCal[] is live, updated by a background task and by the receiver's own rule, so this runs
// before every use and not only when the layout is rebuilt.
//
// Since 2026-12-07 an automatic card that has not learned shows no percent and gives no advice
// (pending, or uncertain after a disturbance): a manual range is not this pot's, and an MSV4 number
// against the 120-175 preset read tens of thousands of percent.
void refreshSlotMoistureBounds(PlantArtSlot& slot)
{
  bool validSensor = slot.sensorId > 0 && slot.sensorId <= MAX_SENSOR_ID;
  AutoCalState learned;
  const bool hasLearnedState = validSensor && copyAutoCalState(slot.sensorId, learned);
  if (slot.autoEnabled && hasLearnedState && learned.ready)
  {
    slot.dry = learned.dryBound;
    slot.wet = learned.wetBound;
    slot.verdict = learned.verdict;
    slot.waterLeft = learned.waterLeft;
    slot.calibrated = true;
    slot.region = learned.region;
    slot.pending = false;
    slot.uncertain = false;
    slot.outOfSoil = false;
    return;
  }
  slot.dry = slot.manualDry;
  slot.wet = slot.manualWet;
  slot.verdict = WaterVerdict::None;
  slot.waterLeft = -1;
  slot.calibrated = false;
  slot.region = false;
  slot.uncertain = slot.autoEnabled && hasLearnedState && learned.uncertain;
  slot.pending = slot.autoEnabled && !slot.uncertain;
  slot.outOfSoil = slot.autoEnabled && hasLearnedState && learned.outOfSoil;
}

uint16_t batteryHealthColor(uint8_t percent, uint16_t accentColor, uint16_t warningColor, uint16_t dangerColor, uint16_t mutedColor)
{
  if (percent == BATTERY_UNKNOWN)
  {
    return mutedColor;
  }
  if (percent < 25)
  {
    return dangerColor;
  }
  if (percent < 50)
  {
    return warningColor;
  }
  return accentColor;
}

uint16_t artFrameInterval(const char* art, uint8_t frame)
{
  const PlantSprite* sprite = findPlantSpriteByKey(art);
  if (sprite == nullptr || sprite->durationsMs == nullptr || sprite->frameCount == 0)
  {
    return ART_FRAME_DEFAULT_MS;
  }
  return pgm_read_word(&sprite->durationsMs[frame % sprite->frameCount]);
}

void cachePlantArtSlot(
  int x,
  int y,
  int w,
  int h,
  JsonObject card,
  bool artEnabled,
  uint16_t backgroundColor,
  uint16_t surfaceColor,
  uint16_t textColor,
  uint16_t activeColor,
  uint16_t mutedColor,
  uint16_t warningColor,
  uint16_t dangerColor
)
{
  if (artSlotCount >= MAX_ART_SLOTS)
  {
    return;
  }

  PlantArtSlot& slot = artSlots[artSlotCount++];
  slot.enabled = true;
  slot.artEnabled = artEnabled;
  slot.sensorId = card["sensor"] | 0;
  resolvePlantName(card, slot.sensorId, slot.plant, sizeof(slot.plant));
  strlcpy(slot.art, card["art"] | "sprout_pot", sizeof(slot.art));
  JsonObject moistureConfig = card["moisture"].as<JsonObject>();
  slot.autoEnabled = moistureConfig["auto"] | false;
  // Clamped to the reading's own range (uint16_t), so moisturePercent() cannot overflow.
  slot.manualDry = clampInt(moistureConfig["dry"] | card["dry"] | 120, 0, 65535);
  slot.manualWet = clampInt(moistureConfig["wet"] | card["wet"] | 175, 0, 65535);
  refreshSlotMoistureBounds(slot);
  slot.x = x;
  slot.y = y;
  slot.w = w;
  slot.h = h;
  slot.backgroundColor = backgroundColor;
  slot.surfaceColor = surfaceColor;
  slot.textColor = textColor;
  slot.activeColor = activeColor;
  slot.mutedColor = mutedColor;
  slot.warningColor = warningColor;
  slot.dangerColor = dangerColor;
  slot.frame = 0;
  slot.paintedAs = 0; // a reused slot may describe another card
  slot.frameIntervalMs = artFrameInterval(slot.art, slot.frame);
  // Randomize only the starting phase so multiple cards do not switch on the same SPI
  // tick. Once started, every pose keeps the source GIF's own deterministic duration.
  slot.nextFrameMs = millis() + random(0, (uint32_t)slot.frameIntervalMs + 1U);
}

// The cards themselves: what they say, their layouts, and the one painter behind every path below.
#include "CardUi.h"

// Puts every card back after something else painted over the dashboard while the render loop was
// paused (the brightness window closing): no ui.json re-read, no full-screen clear, no title redraw.
// The window's rectangle does not line up with the grid, so the gaps between cards are filled first.
void restoreCardsFromCache()
{
  if (artSlotCount > 0)
  {
    const int panelX = 34;
    const int panelY = 54;
    const int panelW = tft.width() - panelX * 2;
    const int panelH = tft.height() - panelY - 24;
    tft.fillRect(panelX, panelY, panelW, panelH, artSlots[0].backgroundColor);
  }
  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    if (artSlots[i].enabled)
    {
      paintCard(artSlots[i], i == expandedCardSlot, true);
    }
  }
}

// Shared by anyLowMoistureCardVisible() (does ANY card need the fast blink cadence) and
// renderDashboardDataOnly(true) (which cards does that redraw actually need to touch).
bool slotNeedsBlink(PlantArtSlot& slot)
{
  if (!slot.enabled || slot.sensorId == 0 || slot.sensorId > MAX_SENSOR_ID)
  {
    return false;
  }
  SensorReading reading;
  if (!copySensorReading(slot.sensorId, reading))
  {
    return false;
  }
  if (moistureStale(&reading))
  {
    return false;
  }
  refreshSlotMoistureBounds(slot);
  if (slot.pending || slot.uncertain)
  {
    return false;
  }
  // The soft failsafe (2026-12-07): an overdue reading this soon after a watering is shown, but
  // does not blink or buzz.
  if (sensorSoonerThanUsual(slot.sensorId))
  {
    return false;
  }
  return waterVerdict(slot.verdict, reading.moisture, slot.dry, slot.wet) == WaterVerdict::Overdue;
}

// blinkOnly redraws only the card(s) driving the 500ms blink cadence, instead of every
// visible card. Without this, one low-moisture card forced a full-board redraw twice a
// second - every healthy card's border/bars got repainted over SPI even though nothing
// about them had changed, which is both wasted shared-bus traffic (see DISPLAY_SPI_HZ)
// and the "random parts of the display update every cycle" a user would actually notice.
// Real sensor updates (sensorDataDirty) still redraw everything, since a single dirty
// flag doesn't track which specific card's data changed.
void renderDashboardDataOnly(bool blinkOnly)
{
#if !TREEBEARD_ENABLE_DISPLAY
  return;
#endif

  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    if (!artSlots[i].enabled)
    {
      continue;
    }
    if (i == expandedCardSlot)
    {
      // See DETAIL_FULL_RESYNC_MS's own comment - periodically force a full repaint of the
      // diagnostic info band instead of the usual data-only diff, so a stuck partial/corrupted
      // write from a touch-triggered draw self-heals within a bounded window instead of
      // persisting until the card happens to be tapped again.
      uint32_t nowMs = millis();
      if ((int32_t)(nowMs - artSlots[i].nextDetailFullResyncMs) >= 0)
      {
        expandPlantCardInPlace(artSlots[i]);
      }
      else
      {
        paintCard(artSlots[i], true, false);
      }
      continue;
    }
    if (blinkOnly && !slotNeedsBlink(artSlots[i]))
    {
      continue;
    }
    paintCard(artSlots[i], false, false);
  }
  paintHeaderStatus(false);
  if (artSlotCount > 0)
  {
    paintHeaderAddress(false, artSlots[0].mutedColor, artSlots[0].backgroundColor);
  }
}

// 2026-12-11 review: a card's reading goes stale by the clock alone (moistureStale()), but the
// render gate only ran on new sensor data, a blink or an open detail view. With no other traffic a
// card kept showing its last number, blinking or not, long after it should have read "--". This
// compares every sensor's stale state once a second and asks for a data-only redraw when one flips.
bool sensorStaleStateChanged(uint32_t nowMs)
{
  static uint32_t lastCheckMs = 0;
  static uint32_t lastStaleMask = 0;
  static bool haveMask = false;
  if (haveMask && nowMs - lastCheckMs < 1000)
  {
    return false;
  }
  lastCheckMs = nowMs;
  uint32_t mask = 0;
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    SensorReading reading;
    const bool have = copySensorReading(sensorId, reading);
    if (moistureStale(have ? &reading : nullptr))
    {
      mask |= 1UL << sensorId;
    }
  }
  const bool changed = haveMask && mask != lastStaleMask;
  lastStaleMask = mask;
  haveMask = true;
  return changed;
}

// The normal redraw gate only fires when new sensor data arrives (sensorDataDirty),
// which - now that the probe only advertises every ~60s or on a big swing instead of
// every wake - would make a "blinking" low-moisture alert change color only once a
// minute rather than actually blink. This checks whether any currently-visible,
// non-stale card is low enough to need that blink, so the caller can force a much
// faster redraw cadence just while it's needed (see buildCard()'s 500ms phase
// and the render-gate call site in loop()).
bool anyLowMoistureCardVisible()
{
  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    if (slotNeedsBlink(artSlots[i]))
    {
      return true;
    }
  }
  return false;
}

void drawLegacyRow(
  int y,
  const char* label,
  uint16_t sensorId,
  uint16_t textColor,
  uint16_t mutedColor,
  uint16_t accentColor,
  uint16_t warningColor,
  uint16_t backgroundColor,
  int warnBelow
)
{
  const bool validSensor = sensorId > 0 && sensorId <= MAX_SENSOR_ID;
  SensorReading readingSnapshot;
  const SensorReading* reading = validSensor && copySensorReading(sensorId, readingSnapshot) ? &readingSnapshot : nullptr;
  const bool stale = moistureStale(reading);
  const uint16_t valueColor = stale ? mutedColor : (reading->moisture < warnBelow ? warningColor : accentColor);

  tft.fillRect(0, y, tft.width(), 42, backgroundColor);
  drawTextLeft(label == nullptr ? "Probe" : label, 8, y + 2, 1, textColor, backgroundColor);

  char value[12];
  if (stale)
  {
    strlcpy(value, "--", sizeof(value));
  }
  else
  {
    snprintf(value, sizeof(value), "%u", reading->moisture);
  }
  drawTextRight(value, tft.width() - 8, y, 2, valueColor, backgroundColor);
  (void)mutedColor;
}

void renderUi()
{
#if !TREEBEARD_ENABLE_DISPLAY
  return;
#endif

  setCheckpoint("render: read json");
  String json = readUiJson();
  setCheckpoint("render: allocate json doc");
  DynamicJsonDocument doc(8192);
  setCheckpoint("render: parse json");
  DeserializationError error = deserializeJson(doc, json);

  if (error)
  {
    setCheckpoint("render: parse error draw");
    tft.fillScreen(TFT_BLACK);
    drawTextLeft("ui.json parse error", 8, 8, 1, TFT_DANGER, TFT_BLACK);
    return;
  }

  setCheckpoint("render: colors");
  JsonObject theme = doc["theme"];
  uint16_t backgroundColor = parseColor(theme["background"] | "#101820", TFT_BLACK);
  uint16_t surfaceColor = parseColor(theme["surface"] | "#17212B", TFT_SURFACE);
  uint16_t textColor = parseColor(theme["text"] | "#F2F5F7", TFT_WHITE);
  uint16_t mutedColor = parseColor(theme["muted"] | "#8FA3AD", TFT_MUTED);
  uint16_t accentColor = parseColor(theme["accent"] | "#20C997", TFT_ACCENT);
  uint16_t warningColor = parseColor(theme["warning"] | "#FFB020", TFT_WARNING);
  uint16_t dangerColor = parseColor(theme["danger"] | "#FF5A5F", TFT_DANGER);
  staleSeconds = doc["staleSeconds"] | DEFAULT_STALE_SECONDS;
  JsonObject layout = doc["layout"];
  // logicalRotation, not currentRotation: the latter is already flipped when displayFlipped is
  // set, and feeding it back in would flip it a second time.
  uint8_t requestedRotation = doc["rotation"] | logicalRotation;
  applyDisplayRotation(requestedRotation, layoutWantsLandscape(layout));

  setCheckpoint("render: header draw");
  tft.fillScreen(backgroundColor);
  const char* title = doc["title"] | DEFAULT_UI_TITLE;
  paintHeaderTitle(title, textColor, backgroundColor);
  paintHeaderAddress(true, mutedColor, backgroundColor);
  setCheckpoint("render: cards draw");
  JsonArray cards = doc["cards"].as<JsonArray>();
  artSlotCount = 0;
  if (cards.isNull() || expandedCardSlot >= (int)cards.size())
  {
    // A reconfigure (fewer cards, or none) can leave a stale index pointing at a slot
    // that either no longer exists or now belongs to a different card - drop it rather
    // than have an unrelated card appear "expanded" the next time the count grows back.
    expandedCardSlot = -1;
  }
  if (!cards.isNull() && cards.size() > 0)
  {
    DashboardGrid grid = gridForCardCount(cards.size());
    int columns = grid.columns;
    int rows = grid.rows;
    int gap = clampInt(layout["gap"] | 6, 2, 12);
    int padding = clampInt(layout["padding"] | 6, 2, 16);
    int top = 34;
    int cardW = (tft.width() - padding * 2 - gap * (columns - 1)) / columns;
    int cardH = (tft.height() - top - padding - gap * (rows - 1)) / rows;
    int visibleCount = min((int)cards.size(), columns * rows);
    int index = 0;

    for (JsonVariant cardValue : cards)
    {
      if (index >= columns * rows)
      {
        break;
      }
      JsonObject card = cardValue.as<JsonObject>();
      if (card.isNull())
      {
        continue;
      }
      int col = index % columns;
      int row = index / columns;
      int rowItems = columns;
      int lastRowRemainder = visibleCount % columns;
      if (lastRowRemainder > 0 && row == visibleCount / columns)
      {
        rowItems = lastRowRemainder;
      }
      int rowOffset = ((columns - rowItems) * (cardW + gap)) / 2;
      int x = padding + rowOffset + col * (cardW + gap);
      int y = top + row * (cardH + gap);
      cachePlantArtSlot(x, y, cardW, cardH, card, true, backgroundColor, surfaceColor, textColor, accentColor, mutedColor, warningColor, dangerColor);
      paintCard(artSlots[index], index == expandedCardSlot, true);
      index++;
    }
    paintHeaderStatus(true);
  }
  else
  {
    tft.drawFastHLine(8, 40, tft.width() - 16, mutedColor);
    int y = 50;
    JsonArray fields = doc["fields"].as<JsonArray>();
    for (JsonVariant fieldValue : fields)
    {
      JsonObject field = fieldValue.as<JsonObject>();
      if (field.isNull())
      {
        continue;
      }
      uint16_t sensorId = field["sensor"] | 0;
      const char* label = field["label"] | nullptr;
      int warnBelow = field["warnBelow"] | 450;
      char fallbackLabel[16];
      if (label == nullptr || label[0] == '\0')
      {
        snprintf(fallbackLabel, sizeof(fallbackLabel), "Probe %u", sensorId);
        label = fallbackLabel;
      }

      drawLegacyRow(
        y,
        label,
        sensorId,
        textColor,
        mutedColor,
        accentColor,
        warningColor,
        backgroundColor,
        warnBelow
      );
      y += 44;
      if (y > tft.height() - 36)
      {
        break;
      }
    }
  }

  setCheckpoint("render: footer draw");
  (void)mutedColor;
  setCheckpoint("render: done");
}

// Returns whether any card actually drew a frame, so loop() stamps lastDisplaySpiActivityMs only
// for a real transfer (2026-12-11 review: stamping every 25 ms poll, drawn or not, could keep the
// history journal's 100 ms display-quiet window from ever opening).
bool renderAnimatedPlantArt()
{
#if !TREEBEARD_ENABLE_DISPLAY
  return false;
#endif
  bool drew = false;

  uint32_t now = millis();
  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    PlantArtSlot& slot = artSlots[i];
    if (!slot.enabled || i == expandedCardSlot)
    {
      continue;
    }
    if (slot.paintedAs == 0 || !cardShowsArt(slot) || (int32_t)(now - slot.nextFrameMs) < 0)
    {
      continue;
    }
    slot.frame += ART_FRAME_STEP;
    slot.frameIntervalMs = artFrameInterval(slot.art, slot.frame);
    slot.nextFrameMs = now + slot.frameIntervalMs;
    paintCardArt(slot);
    drew = true;
  }
  return drew;
}

// Repaints whichever full screen is current. Two callers, both one-time events rather than a
// periodic path (see the display-surgical-redraw rule: full draws are for "layout just
// changed"): a 180-degree flip, which moves every pixel, and serviceBootRepaint(). Must run on
// loopTask - the flip arrives from the touch release handler, the /orientation POST handler and
// the serial command handler, all reached from loop().
void repaintCurrentScreen()
{
#if TREEBEARD_ENABLE_DISPLAY
#if TREEBEARD_ENABLE_WIFI
  if (pendingRestartMs != 0)
  {
    renderWifiSavedScreen();
    lastDisplaySpiActivityMs = millis();
    return;
  }
  if (wifiSetupPortalActive)
  {
    renderWifiSetupScreen(wifiSetupScreenReason);
    lastDisplaySpiActivityMs = millis();
    return;
  }
#endif
  renderUi();
  if (brightnessOverlayOpen)
  {
    drawBrightnessOverlay();
  }
  lastDisplaySpiActivityMs = millis();
#endif
}

void setDisplayFlippedLocal(bool flipped)
{
  if (flipped == displayFlipped)
  {
    return;
  }
  displayFlipped = flipped;
  Serial.print("[Treebeard display] flipped=");
  Serial.println(displayFlipped ? "true" : "false");
  // Repaint first: the flash write can take up to 240 ms and only delayed what the user sees.
  repaintCurrentScreen();
  persistOrientationSettings();
}

// Boot recovery repaint (2026-11-20). After the board has been unpowered for a while, the panel
// can ignore every write for a window that starts at the first XPT2046 read in setup(). The
// firmware keeps running, but a static screen (the WiFi setup portal) is never redrawn, so the
// stale "MSV2 booting" image stays up indefinitely. Measured three times on the build-two
// receiver: writes were landing again in under 2 minutes, and a full repaint brought the screen
// back every time. The cause is not established (see docs/ESP32_DISPLAY_FLASHING.md), so this
// repaints blindly, once, at 10 s of uptime (the maintainer's choice; a window longer than that
// would still leave the screen stale). If a finger is down at 10 s it waits for the release.
const uint32_t BOOT_REPAINT_AT_MS = 10000UL;
bool bootRepaintDone = false;

void serviceBootRepaint(uint32_t now)
{
  if (bootRepaintDone || now < BOOT_REPAINT_AT_MS)
  {
    return;
  }
  // Same guard as loop()'s periodic writers, plus a finger still down: never repaint under a
  // gesture or across a touch read.
  if (touchWasDown || touchPendingConfirm || touchAcquisitionPending)
  {
    return;
  }
  bootRepaintDone = true;
  Serial.printf("[Treebeard display] boot repaint at %lu ms\n", (unsigned long)now);
  repaintCurrentScreen();
}
