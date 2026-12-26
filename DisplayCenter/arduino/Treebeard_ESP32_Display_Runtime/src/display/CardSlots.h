// One slot per plant card on the panel: what it shows, its colors, and what of it is already painted.
#pragma once

const uint8_t MAX_ART_SLOTS = 16;
const uint32_t SENSOR_RENDER_INTERVAL_MS = 2000;
// 2026-08-30: self-healing backstop for the tap-to-expand diagnostic view. Confirmed live
// (real hardware, real photo): a touch-triggered draw can occasionally leave a stuck, partial
// repaint (observed: only the "Age" stat visible, rest of the card otherwise normal) that
// persists indefinitely - by design, the data-only redraw path never revisits pixels it
// believes are already correct, so a one-off corrupted write never self-corrects. Confirmed
// user-side that tapping the card again (which forces collapsePlantCardInPlace's full clear)
// fixes it immediately and the corruption itself is intermittent, not a state-machine bug -
// consistent with a transient SPI-bus timing issue on hardware with a documented history of
// touch/display bus contention, not a logic error in expandedCardSlot tracking. This doesn't
// fix the root SPI-timing cause (see the 2026-08-30 touch-gesture-redesign comments for the
// mitigation already applied there); it bounds the damage: while a card is expanded, a full
// (not data-only) redraw of the detail view fires periodically regardless of whether anything
// is known to have changed, so any stuck corruption clears itself within this window instead
// of lasting until someone happens to tap it.
const uint32_t DETAIL_FULL_RESYNC_MS = 15000;

// Separately refreshed parts of one plant card: CardField in CardUi.h, up to 11 rows of a tapped one included.
const uint8_t CARD_FIELD_COUNT = 15;

struct PlantArtSlot
{
  bool enabled = false;
  bool artEnabled = true;
  uint16_t sensorId = 0;
  char art[24] = "sprout_pot";
  char plant[24] = "";
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  uint16_t surfaceColor = 0;
  uint16_t backgroundColor = 0;
  uint16_t textColor = 0;
  uint16_t activeColor = 0;
  uint16_t mutedColor = 0;
  uint16_t warningColor = 0;
  uint16_t dangerColor = 0;
  int dry = 120;
  int wet = 175;
  WaterVerdict verdict = WaterVerdict::None; // the receiver's own answer for an MSV4 probe on automatic
  int16_t waterLeft = -1;  // ...and its water left, -1 unknown
  bool calibrated = false; // bounds are auto-cal-derived (ready), not manual/preset
  bool region = false; // ...and they are the cloud's water-now region (AutoCalState::region)
  bool pending = false; // auto mode on but not enough history yet: LEARNING, no percent or advice
  bool uncertain = false; // auto mode on, disturbed after learning: UNCERTAIN, no percent or advice
  bool outOfSoil = false; // auto mode on, the probe reads air: NOT IN SOIL, no percent or advice
  // Inputs to refreshSlotMoistureBounds(), cached once from ui.json since they can't
  // change without a full renderUi() rebuild anyway. autoCal[] itself (read using these)
  // is live, updated by a background cloud task - see refreshSlotMoistureBounds().
  bool autoEnabled = false;
  int manualDry = 120;
  int manualWet = 175;
  uint8_t frame = 0;
  uint16_t frameIntervalMs = 200;
  uint32_t nextFrameMs = 0;
  // What is on the panel for this card, so that a refresh sends only what changed (paintCard() in
  // CardUi.h): how it was painted last (0 = not yet), its background tint, and one fingerprint per field.
  uint8_t paintedAs = 0;
  uint16_t paintedFill = 0;
  uint32_t paintedFields[CARD_FIELD_COUNT] = {};
  // See DETAIL_FULL_RESYNC_MS's own comment - set whenever this slot's detail view is
  // (re)opened, checked by renderDashboardDataOnly() to periodically force a full (not
  // data-only) redraw as a self-healing backstop against a stuck partial repaint.
  uint32_t nextDetailFullResyncMs = 0;
};

struct DashboardGrid
{
  int columns = 4;
  int rows = 2;
};

PlantArtSlot artSlots[MAX_ART_SLOTS];
uint8_t artSlotCount = 0;

// volatile: both written from applyCloudUiConfig() on the cloud-sync task (pinned to
// core 0) and read/cleared from loop() on the main render task (core 1) - same
// producer/consumer shape as sensorDataDirty just below, which already had volatile.
volatile bool displayDirty = true;
volatile bool sensorDataDirty = false;
uint32_t lastSensorRenderMs = 0;

uint32_t lastArtFrameMs = 0;
const uint16_t ART_FRAME_DEFAULT_MS = 500;
const uint32_t ART_RENDER_POLL_MS = 25;
const uint8_t ART_FRAME_STEP = 1;

// CardRenderer.h and CardUi.h, for the code above them that opens a card or repaints the screen.
void renderUi();
void repaintCurrentScreen();
void setDisplayFlippedLocal(bool flipped);
void restoreCardsFromCache();
void expandPlantCardInPlace(PlantArtSlot& slot);
void collapsePlantCardInPlace(PlantArtSlot& slot);
