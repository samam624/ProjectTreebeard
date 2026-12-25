// The plant cards and the title bar's status line (2026-12-24 redesign; layout and pictures in
// DisplayCenter/docs/DISPLAY_CARD_REDESIGN_2026-12-24.md).
//
// There is one painter. buildCard() works out everything a card shows and where it goes, and
// composeCardRow() turns any part of any row of it into finished pixels, background included. A
// full paint sends the whole card once; a refresh sends only the rectangles whose content changed.
// So the two cannot draw different things, and nothing is cleared before it is drawn (no flash).
//
// Everything runs on loopTask, the only task that draws.
#pragma once
#include "UiFont.h"
#include "UiFontData.h"
#include "PlantSpriteCatalog.h"

const char UI_DASH[] = "\xE2\x80\x93";
const char UI_DEGREE_C[] = "\xC2\xB0""C";

// ---------------------------------------------------------------------------------------------
// What a card says about its plant's water
// ---------------------------------------------------------------------------------------------

// The states, their order and their numbers are the phone page's (plantState() in MobileAppPage.h),
// so the two never disagree about a plant:
//   Waiting        nothing heard since the receiver started
//   No reading     no recent measurement
//   Not in soil    auto on, an MSV4 probe's latest readings are in air
//   Uncertain      auto on, disturbed after learning; until the next watering
//   Learning       auto on, the receiver does not know this pot yet
//   6% Water now   below the watering line ("Low" where there is no number, "Due" on a timer)
//   4 days left    a card on the watering timer that is not yet due
//   62% water left an MSV4 probe; "moisture" for the older probes' learned range
//   1234 reading   the raw number, when auto is off
struct CardMoisture
{
  char value[12];      // the big number, or a dash
  char caption[14];    // the words under it
  bool word;           // the caption says more than the value: a dense card shows it instead
  bool waterNow;
  bool heard;          // a packet has arrived since the restart
  bool advice;         // the state answers "does this plant need water?"
  bool blinks;         // overdue: the alert colour blinks (slotNeedsBlink() decides the same way)
  uint16_t tone;       // accent, warning, danger, or muted when there is nothing to say
  int16_t barFill;     // 0-100, or -1 for an empty bar
  int16_t barMark;     // where the reminder comes, or -1 for no mark
};

// Older probes: 0-100 (the learned range) fills the right part of the bar; the left
// MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT is for readings drier than any on record, which count down
// below zero without end. The mark between the two is the watering line.
int moistureBarPercent(int16_t percent)
{
  const long positiveSpan = 100L - MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT;
  return clampInt((int)(MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT + (long)percent * positiveSpan / 100L), 0, 100);
}

// The receiver's own estimate of an MSV4 pot's water left. The bounds of a card that says "Water
// now" carry only that verdict, so its number comes from here. NAN when there is none.
float cardWaterLeft(uint16_t sensorId)
{
  float left = NAN;
#if TREEBEARD_ENABLE_WIFI
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID || !slopeLocalReady || slopeSlots == nullptr) return left;
  portENTER_CRITICAL(&slopeLocalMux);
  const int s = slopeFindSlot((uint8_t)sensorId);
  if (s >= 0) left = slopeSlots[s].waterLeft;
  portEXIT_CRITICAL(&slopeLocalMux);
#endif
  return left;
}

// Hours since the last watering the receiver or the cloud detected, -1 when unknown. The answer's
// age is added because there is no wall clock.
double hoursSinceWatering(const AutoCalState& learned)
{
  if (!learned.ready || learned.daysSinceLastWatering < 0.0f || learned.pulledAtMillis == 0) return -1.0;
  return (double)learned.daysSinceLastWatering * 24.0 + (double)(uint32_t)(millis() - learned.pulledAtMillis) / 3600000.0;
}

void readCardMoisture(PlantArtSlot& slot, const SensorReading* reading, CardMoisture& m)
{
  refreshSlotMoistureBounds(slot);
  strlcpy(m.value, UI_DASH, sizeof(m.value));
  m.word = true;
  m.waterNow = m.advice = m.blinks = false;
  m.heard = reading != nullptr && reading->seen;
  m.tone = slot.mutedColor;
  m.barFill = m.barMark = -1;
  const char* nothing = !m.heard ? "waiting" : moistureStale(reading) ? "no reading" : slot.outOfSoil ? "not in soil"
    : slot.uncertain ? "uncertain" : slot.pending ? "learning" : nullptr;
  if (nothing != nullptr)
  {
    strlcpy(m.caption, nothing, sizeof(m.caption));
    return;
  }

  AutoCalState learned;
  copyAutoCalState((uint8_t)slot.sensorId, learned);
  portENTER_CRITICAL(&temperatureCompensationMux);
  const uint8_t timerDays = cardWaterDays[slot.sensorId];
  const uint8_t lineSetting = cardWaterLinePercent[slot.sensorId];
  portEXIT_CRITICAL(&temperatureCompensationMux);
  const int16_t percent = moisturePercent(reading->moisture, slot.dry, slot.wet);
  const bool timed = slot.region && timerDays != 0;
  const bool waterLeftCard = slot.region && reading->msv4 && !timed;
#if TREEBEARD_ENABLE_WIFI
  const int16_t line = (int16_t)water_left::threshold(lineSetting);
#else
  const int16_t line = lineSetting != 0 ? lineSetting : 10;
#endif

  m.word = false;
  m.advice = slot.calibrated;
  m.tone = moistureHealthColor(percent, slot.activeColor, slot.warningColor, slot.dangerColor, slot.mutedColor);
  m.waterNow = slot.region && percent < MOISTURE_WATER_LINE_PERCENT;
  m.blinks = percent <= MOISTURE_DANGER_PERCENT && !learned.soonerThanUsual;
  m.barFill = waterLeftCard ? percent : moistureBarPercent(percent);
  m.barMark = waterLeftCard ? line : MOISTURE_BAR_NEGATIVE_WIDTH_PERCENT;

  if (m.waterNow)
  {
    m.word = true;
    strlcpy(m.caption, "Water now", sizeof(m.caption));
    const float left = waterLeftCard ? cardWaterLeft(slot.sensorId) : NAN;
    if (!isnan(left))
    {
      m.barFill = (int16_t)clampInt((int)lroundf(left), 0, 100);
      snprintf(m.value, sizeof(m.value), "%d%%", (int)m.barFill);
      return;
    }
    strlcpy(m.value, timed ? "Due" : "Low", sizeof(m.value));
    if (timed || waterLeftCard) m.barFill = 0;
    if (timed) m.barMark = -1;
    return;
  }

  const double since = timed ? hoursSinceWatering(learned) : -1.0;
  const double hoursLeft = since < 0.0 ? 0.0 : (double)timerDays * 24.0 - since;
  if (hoursLeft > 0.0)
  {
    // Whole hours under a day, whole days (nearest) after.
    const bool hours = hoursLeft < 24.0;
    const long count = hours ? max(1L, (long)ceil(hoursLeft)) : (long)floor(hoursLeft / 24.0 + 0.5);
    snprintf(m.value, sizeof(m.value), "%ld", count);
    snprintf(m.caption, sizeof(m.caption), "%s%s left", hours ? "hour" : "day", count == 1 ? "" : "s");
    m.word = true;
    m.barFill = (int16_t)clampInt((int)lround(100.0 * hoursLeft / ((double)timerDays * 24.0)), 0, 100);
    m.barMark = -1;
    return;
  }
  if (slot.calibrated)
  {
    snprintf(m.value, sizeof(m.value), "%d%%", (int)percent);
    strlcpy(m.caption, reading->msv4 ? "water left" : "moisture", sizeof(m.caption));
    if (timed) m.barMark = -1;
    return;
  }
  snprintf(m.value, sizeof(m.value), "%u", (unsigned)reading->moisture);
  strlcpy(m.caption, "reading", sizeof(m.caption));
}

// ---------------------------------------------------------------------------------------------
// Layouts: one fixed set of rows per card size. Nothing moves with the card's state.
// ---------------------------------------------------------------------------------------------

struct CardSpec
{
  uint8_t pad;
  const UiFont* nameFonts[4];   // largest first; the first one the whole name fits in is used
  uint8_t nameY;                // all Y are baselines from the card's top, except the bar's
  const UiFont* sinceFont;      // "Watered 12 days ago"; none: the days are at the bottom right
  uint8_t sinceY;
  const UiFont* valueFont;
  int16_t valueY;
  const UiFont* captionFont;
  const UiFont* captionNowFont;
  int16_t captionY;
  bool captionBeside;           // to the right of the value, not under it
  uint8_t artSize;              // index into PLANT_ART_HEIGHTS
  uint8_t artScale;             // 0: no art
  int16_t artBottom;
  bool artCentred;              // over the whole card, not in the right corner
  int16_t barY, barH;
  const UiFont* footFont;
  int16_t footY;
  uint8_t batteryW, batteryH;
  const UiFont* detailFont;     // tapped card
  uint8_t detailPitch;          // least height of one of its rows
};

//                         pad  name fonts                               y   since        value         caption                      beside  art          bar      foot                detail
const CardSpec CARD_SOLO  = {14, {&UI_B22, &UI_C22, &UI_B15, &UI_C15}, 30, &UI_R14, 49, &UI_B48, 146, &UI_R15, &UI_B21, 169, false, 0, 3, 214, false, 230, 12, &UI_R14, 267, 22, 11, &UI_R15, 19};
const CardSpec CARD_BIG   = {14, {&UI_B22, &UI_C22, &UI_B15, &UI_C15}, 30, &UI_R14, 49, &UI_B48, 218, &UI_R15, &UI_B21, 218, true,  0, 2, 172, true,  230, 12, &UI_R14, 267, 22, 11, &UI_R14, 17};
const CardSpec CARD_TALL  = {9,  {&UI_B15, &UI_C15, &UI_C13, nullptr}, 22, &UI_R12, 38, &UI_B48, 208, &UI_R14, &UI_B15, 227, false, 0, 2, 162, true,  238, 10, &UI_R12, 268, 18, 9,  &UI_R12, 16};
const CardSpec CARD_MID   = {9,  {&UI_B15, &UI_C15, &UI_C13, nullptr}, 21, &UI_R12, 36, &UI_B32, 77,  &UI_R12, &UI_B12, 93,  false, 0, 1, 97,  false, 104, 8,  &UI_R12, 128, 18, 9,  &UI_R11, 12};
const CardSpec CARD_SLIM  = {8,  {&UI_B13, &UI_B12, &UI_C13, nullptr}, 19, &UI_R11, 33, &UI_B22, 74,  &UI_R11, &UI_B11, 89,  false, 1, 1, 92,  false, 103, 7,  &UI_R11, 127, 16, 9,  &UI_R11, 12};
const CardSpec CARD_SHORT = {8,  {&UI_B13, &UI_B12, &UI_C13, nullptr}, 17, nullptr, 0,  &UI_B22, 43,  &UI_R11, &UI_B11, 56,  false, 2, 1, 57,  false, 63,  6,  &UI_R11, 82,  16, 9,  &UI_R11, 12};
const CardSpec CARD_DENSE = {8,  {&UI_B13, &UI_B12, &UI_C13, nullptr}, 17, nullptr, 0,  &UI_B20, 38,  nullptr, nullptr, 0,   false, 0, 0, 0,   false, 48,  6,  nullptr, 36,  16, 9,  &UI_R12, 12};

const CardSpec& cardSpec(int w, int h)
{
  if (h < 76) return CARD_DENSE;
  if (h < 110) return CARD_SHORT;
  if (w < 130) return CARD_SLIM;
  if (h < 200) return CARD_MID;
  return w >= 400 ? CARD_SOLO : w >= 220 ? CARD_BIG : CARD_TALL;
}

// ---------------------------------------------------------------------------------------------
// The card as a list of things to draw
// ---------------------------------------------------------------------------------------------

// Each field is one rectangle with a fingerprint of what is in it; a refresh repaints a rectangle
// when its fingerprint differs from the one last painted (PlantArtSlot::paintedFields).
enum CardField : uint8_t
{
  FIELD_BORDER,
  FIELD_NAME,
  FIELD_BATTERY,
  FIELD_CORNER,      // bottom right: temperature, or days since watering
  FIELD_BODY         // the first of the rest: since, value, art, bar; or a tapped card's rows
};
const uint8_t CARD_DETAIL_ROWS = CARD_FIELD_COUNT - FIELD_BODY;

struct CardRect
{
  int16_t left = 0, top = 0, right = 0, bottom = 0; // right and bottom are one past the end
};

struct CardText
{
  const UiFont* font;
  int16_t x, y;
  uint16_t color;
  char text[24];
};

struct CardView
{
  int16_t x, y, w, h;
  uint16_t background, fill, border;
  uint8_t borderW;
  uint8_t paintAs;                     // see PlantArtSlot::paintedAs
  CardRect body;                       // everything a tap replaces
  CardRect fields[CARD_FIELD_COUNT];
  uint32_t prints[CARD_FIELD_COUNT];
  CardText texts[4 + 2 * CARD_DETAIL_ROWS];
  uint8_t textCount;
  CardRect bar;                        // empty: no bar
  int16_t barFillW, barMarkX;
  uint16_t barColor, barTrack, markColor;
  CardRect battery;
  int16_t batteryFillW;
  uint16_t batteryColor, outlineColor;
  CardRect signal;
  uint8_t signalBars;
  uint16_t signalColor;
  const uint16_t* art;                 // null: none
  int16_t artX, artY, artW, artH;
  uint8_t artScale;
};

// One, reused for every card: about 1.3 KB, too much for loopTask's 8 KB stack.
CardView cardView;
uint16_t cardRow[480];

const int CARD_RADIUS = 8;
const int CARD_BATTERY_TERMINAL_W = 2;
const int CARD_BATTERY_GAP = 5;
const int CARD_SIGNAL_W = 15;          // four 3 px bars, 1 px apart
const uint8_t CARD_TAPPED = 2;         // PlantArtSlot::paintedAs: 0 nothing yet, 1 normal, 2 + rows tapped

uint32_t cardPrint(uint32_t print, uint32_t value)
{
  print = (print ^ value) * 16777619UL;
  return print ^ (print >> 15);
}

void addCardText(CardView& v, uint8_t field, const UiFont& font, int x, int y, uint16_t color, const char* text)
{
  if (text[0] == '\0' || v.textCount >= sizeof(v.texts) / sizeof(v.texts[0])) return;
  CardText& item = v.texts[v.textCount++];
  item.font = &font;
  item.x = (int16_t)x;
  item.y = (int16_t)y;
  item.color = color;
  strlcpy(item.text, text, sizeof(item.text));
  uint32_t print = cardPrint(cardPrint(v.prints[field], ((uint32_t)(uint16_t)x << 16) | color), font.ascent);
  for (const char* c = item.text; *c != '\0'; c++) print = cardPrint(print, (uint8_t)*c);
  v.prints[field] = print;
}

void setCardRect(CardRect& rect, int left, int top, int right, int bottom)
{
  rect.left = (int16_t)left;
  rect.top = (int16_t)top;
  rect.right = (int16_t)max(left, right);
  rect.bottom = (int16_t)max(top, bottom);
}

// 565 color at a percentage of its brightness plus a percentage of another's.
uint16_t mixColors(uint16_t a, int aPercent, uint16_t b, int bPercent)
{
  const int r = ((a >> 11) * aPercent + (b >> 11) * bPercent + 50) / 100;
  const int g = (((a >> 5) & 63) * aPercent + ((b >> 5) & 63) * bPercent + 50) / 100;
  const int blue = ((a & 31) * aPercent + (b & 31) * bPercent + 50) / 100;
  return (uint16_t)((min(r, 31) << 11) | (min(g, 63) << 5) | min(blue, 31));
}

// The first font in the list that fits; the last one otherwise.
const UiFont& fitCardFont(const UiFont* const* fonts, int count, const char* text, int width)
{
  const UiFont* font = fonts[0];
  for (int i = 0; i < count && fonts[i] != nullptr; i++)
  {
    font = fonts[i];
    if (uiTextWidth(*font, text) <= width) break;
  }
  return *font;
}

// "Watered 12 days ago", or as much of it as fits. No wall clock, so these are rolling 24 h days,
// never "today" or "yesterday". A watering sooner than this pot's usual interval says so.
void cardWateredText(uint16_t sensorId, const UiFont& font, int width, bool brief, char* out, size_t outSize)
{
  out[0] = '\0';
  AutoCalState learned;
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID || !copyAutoCalState((uint8_t)sensorId, learned) || !learned.region) return;
  const double hours = hoursSinceWatering(learned);
  if (hours < 0.0) return;
  const bool days = hours >= 24.0;
  const long count = (long)(days ? hours / 24.0 : hours);
  char ago[20];
  char agoShort[12];
  snprintf(ago, sizeof(ago), "%ld %s%s ago", count, days ? "day" : "hour", count == 1 ? "" : "s");
  snprintf(agoShort, sizeof(agoShort), "%ld%c ago", count, days ? 'd' : 'h');
  char candidate[24];
  for (uint8_t i = brief ? 1 : 0; i < 3; i++)
  {
    if (learned.soonerThanUsual && i == 0) snprintf(candidate, sizeof(candidate), "Only %ld%c since water", count, days ? 'd' : 'h');
    else if (learned.soonerThanUsual && i == 1) snprintf(candidate, sizeof(candidate), "Only %s", agoShort);
    else if (i == 0) snprintf(candidate, sizeof(candidate), "Watered %s", ago);
    else strlcpy(candidate, i == 1 ? ago : agoShort, sizeof(candidate));
    if (uiTextWidth(font, candidate) <= width)
    {
      strlcpy(out, candidate, outSize);
      return;
    }
  }
}

// Board (MSV3) or soil tip (MSV4) temperature, "" for a probe that does not report one. The range is
// the nRF52840 sensor's own; a corrupted packet outside it shows a dash, not a believable number.
void cardTemperatureText(const SensorReading* reading, char* out, size_t outSize)
{
  out[0] = '\0';
  if (reading == nullptr || !reading->boardTempValid) return;
  const int16_t quarters = reading->rawBoardTempQuarterC;
  if (quarters < -160 || quarters > 340) snprintf(out, outSize, "%s%s", UI_DASH, UI_DEGREE_C);
  else snprintf(out, outSize, "%d%s", (int)(quarters / 4), UI_DEGREE_C);
}

void formatAgeText(uint32_t ms, char* out, size_t outSize)
{
  const unsigned long seconds = ms / 1000UL;
  if (seconds < 60) snprintf(out, outSize, "%lus", seconds);
  else if (seconds < 3600) snprintf(out, outSize, "%lum", seconds / 60UL);
  else snprintf(out, outSize, "%luh", seconds / 3600UL);
}

void addCardArt(const PlantArtSlot& slot, const CardSpec& spec, CardView& v)
{
  const PlantSprite* sprite = findPlantSpriteByKey(slot.art);
  if (sprite == nullptr) sprite = findPlantSpriteByKey(nullptr);
  const PlantArtSize& size = sprite->sizes[spec.artSize];
  const uint8_t pose = pgm_read_byte(&sprite->sequence[slot.frame % sprite->frameCount]);
  const int box = PLANT_ART_HEIGHTS[spec.artSize] * spec.artScale;
  const int boxLeft = spec.artCentred ? slot.x + (slot.w - box) / 2 : slot.x + slot.w - spec.pad - box;
  v.art = (const uint16_t*)pgm_read_ptr(&size.frames[pose]);
  v.artScale = spec.artScale;
  v.artW = size.w * spec.artScale;
  v.artH = size.h * spec.artScale;
  v.artX = (int16_t)(boxLeft + (box - v.artW) / 2);
  v.artY = (int16_t)(slot.y + spec.artBottom - v.artH);   // every pot stands on the same line
  setCardRect(v.fields[FIELD_BODY + 2], boxLeft, slot.y + spec.artBottom - box, boxLeft + box, slot.y + spec.artBottom);
  v.prints[FIELD_BODY + 2] = cardPrint(v.prints[FIELD_BODY + 2], (uint32_t)(uintptr_t)v.art);
}

// Whether a card this size has room for its art beside the number (always, on the landscape grid).
bool cardShowsArt(const PlantArtSlot& slot)
{
  const CardSpec& spec = cardSpec(slot.w, slot.h);
  return slot.artEnabled && spec.artScale > 0 && slot.w - spec.pad * 2 >= PLANT_ART_HEIGHTS[spec.artSize] * spec.artScale + (spec.artCentred ? 0 : 50);
}

struct CardSignal
{
  char text[12];
  uint8_t bars;      // 0 (nothing heard) to 4
  uint16_t color;
};

void readCardSignal(const PlantArtSlot& slot, const SensorReading* reading, CardSignal& s)
{
  const bool heard = reading != nullptr && reading->seen;
  const int rssi = heard ? reading->rssi : 0;
  if (heard) snprintf(s.text, sizeof(s.text), "%d dBm", rssi);
  else strlcpy(s.text, UI_DASH, sizeof(s.text));
  s.bars = !heard ? 0 : rssi >= -65 ? 4 : rssi >= -75 ? 3 : rssi >= -90 ? 2 : 1;
  s.color = !heard ? slot.mutedColor : rssi >= -75 ? slot.activeColor : rssi >= -90 ? slot.warningColor : slot.dangerColor;
}

// Four bars rising left to right on a text baseline, ending at right.
void addCardSignalBars(CardView& v, uint8_t field, const CardSignal& s, int right, int baseline)
{
  setCardRect(v.signal, right - CARD_SIGNAL_W, baseline - 8, right, baseline);
  v.signalBars = s.bars;
  v.signalColor = s.color;
  v.prints[field] = cardPrint(v.prints[field], ((uint32_t)s.bars << 16) | s.color);
}

// A tapped card: the probe's own numbers in place of everything between the name and the battery
// line, most useful first, as many as fit.
void addCardDetailRows(const PlantArtSlot& slot, const SensorReading* reading, const CardMoisture& m, uint16_t valueColor, const CardSpec& spec, CardView& v)
{
  const UiFont& font = *spec.detailFont;
  CardSignal signal;
  readCardSignal(slot, reading, signal);
  const bool heard = reading != nullptr && reading->seen;
  char text[CARD_DETAIL_ROWS][16];
  const char* label[CARD_DETAIL_ROWS];
  uint8_t count = 0;
  char stateLabel[14];
  strlcpy(stateLabel, m.caption, sizeof(stateLabel));
  stateLabel[0] = (char)toupper((unsigned char)stateLabel[0]);
  auto add = [&](const char* name) { label[count] = name; return text[count++]; };

  strlcpy(add(stateLabel), m.value, 16);
  strlcpy(add("Signal"), signal.text, 16);
  if (heard) formatAgeText(millis() - reading->lastSeenMs, add("Age"), 16);
  else strlcpy(add("Age"), UI_DASH, 16);
  if (heard && reading->msv4 && reading->moistureSeen)
  {
    char* measured = add("Measured");
    // ">": only repeats heard since the restart, so the true age is larger.
    if (reading->msv4MeasuredAtLeast) *measured++ = '>';
    formatAgeText(millis() - reading->msv4MeasuredMs, measured, 15);
  }
  snprintf(add("Wake"), 16, "%lu", heard ? (unsigned long)reading->wake : 0UL);
  const uint32_t expected = heard ? reading->received + reading->missedTotal : 0;
  if (expected > 0) snprintf(add("Loss"), 16, "%lu%%", (unsigned long)((uint64_t)reading->missedTotal * 100U / expected));
  else strlcpy(add("Loss"), UI_DASH, 16);
  snprintf(add("Probe"), 16, "%u", (unsigned)slot.sensorId);
  if (heard && reading->hasRaw)
  {
    char* raw = add("Raw");
    if (reading->wideRaw && reading->msv4)
    {
      // Soil resistance as sent (0.1 ohm, not temperature-corrected). The saturated value means
      // nothing is conducting, which a number would misrepresent.
      if (reading->rawFdcCounts >= MSV4_RSOIL_DECIOHM_MAX) strlcpy(raw, "open", 16);
      else snprintf(raw, 16, "%lu.%lu ohm", (unsigned long)(reading->rawFdcCounts / 10UL), (unsigned long)(reading->rawFdcCounts % 10UL));
    }
    else if (reading->wideRaw) snprintf(raw, 16, "%lu", (unsigned long)reading->rawFdcCounts);
    else snprintf(raw, 16, "%u kHz", (unsigned)reading->rawMoistureKHz);
    strlcpy(add("Charging"), reading->rawCharging ? "Yes" : "No", 16);
  }
  snprintf(add("Received"), 16, "%lu", heard ? (unsigned long)reading->received : 0UL);
  snprintf(add("Missed"), 16, "%lu", heard ? (unsigned long)reading->missedTotal : 0UL);

  const int left = slot.x + spec.pad;
  const int width = slot.w - spec.pad * 2;
  const int columns = width >= 200 && (v.body.bottom - v.body.top) / spec.detailPitch < count ? 2 : 1;
  const int gap = columns == 2 ? 14 : 0;
  const int columnW = (width - gap) / columns;
  const int rows = max(1, min((count + columns - 1) / columns, (v.body.bottom - v.body.top) / spec.detailPitch));
  const int pitch = min((v.body.bottom - v.body.top) / rows, spec.detailPitch + 6);
  count = (uint8_t)min((int)count, rows * columns);
  v.paintAs = CARD_TAPPED + count;     // more or fewer rows move the others: repaint the body
  for (uint8_t i = 0; i < count; i++)
  {
    const uint8_t field = FIELD_BODY + i;
    const int x = left + (i % columns) * (columnW + gap);
    const int right = x + columnW;
    const int top = v.body.top + (i / columns) * pitch;
    const int baseline = top + (pitch - font.ascent - font.descent) / 2 + font.ascent;
    setCardRect(v.fields[field], x, top, right, top + pitch);
    const int valueX = right - uiTextWidth(font, text[i]);
    const char* name = label[i];
    if (i == 1)
    {
      const int barsRight = valueX - 4;
      addCardSignalBars(v, field, signal, barsRight, baseline);
      if (x + uiTextWidth(font, name) + 4 > barsRight - CARD_SIGNAL_W) name = "RSSI";
    }
    addCardText(v, field, font, x, baseline, slot.mutedColor, name);
    addCardText(v, field, font, valueX, baseline, i == 0 ? valueColor : i == 1 ? signal.color : slot.textColor, text[i]);
  }
}

void buildCard(PlantArtSlot& slot, bool tapped, CardView& v)
{
  SensorReading snapshot;
  const SensorReading* reading = copySensorReading((uint8_t)min((int)slot.sensorId, 255), snapshot) ? &snapshot : nullptr;
  CardMoisture m;
  readCardMoisture(slot, reading, m);
  const CardSpec& spec = cardSpec(slot.w, slot.h);
  const bool dense = spec.artScale == 0;
  const int x = slot.x;
  const int y = slot.y;
  const int left = x + spec.pad;
  const int right = x + slot.w - spec.pad;
  const int width = right - left;

  v.x = (int16_t)x;
  v.y = (int16_t)y;
  v.w = (int16_t)slot.w;
  v.h = (int16_t)slot.h;
  v.textCount = 0;
  v.paintAs = tapped ? CARD_TAPPED : 1;
  v.art = nullptr;
  v.bar = v.battery = v.signal = CardRect();
  v.outlineColor = slot.mutedColor;
  v.markColor = slot.textColor;
  for (uint8_t i = 0; i < CARD_FIELD_COUNT; i++)
  {
    v.fields[i] = CardRect();
    v.prints[i] = 2166136261UL;
  }

  // Below the watering line the whole card takes the alert's colour, faintly. While it blinks only
  // the border, the words and the bar alternate.
  const bool alert = m.tone == slot.warningColor || m.tone == slot.dangerColor;
  const uint16_t tone = m.blinks && (millis() / 500) % 2 != 0 ? slot.mutedColor : m.tone;
  const uint16_t valueColor = alert ? tone : slot.textColor;
  v.background = slot.backgroundColor;
  v.fill = alert ? mixColors(m.tone, 20, slot.surfaceColor, 28) : slot.surfaceColor;
  v.border = alert ? tone : mixColors(slot.mutedColor, 14, slot.surfaceColor, 86);
  v.borderW = alert ? 2 : 1;
  v.prints[FIELD_BORDER] = cardPrint(v.prints[FIELD_BORDER], v.border);
  setCardRect(v.fields[FIELD_BORDER], x, y, x + slot.w, y + slot.h);
  setCardRect(v.body, left - 1, y + spec.nameY + 4, right, y + (dense ? spec.barY - 2 : spec.barY + spec.barH));

  char name[sizeof(CardText::text)];
  strlcpy(name, slot.plant, sizeof(name));
  const UiFont& nameFont = fitCardFont(spec.nameFonts, 4, name, width);
  uiTruncate(nameFont, name, sizeof(name), width);
  setCardRect(v.fields[FIELD_NAME], left, y + spec.nameY - nameFont.ascent, right, y + spec.nameY + nameFont.descent);
  addCardText(v, FIELD_NAME, nameFont, left, y + spec.nameY, slot.textColor, name);

  // Battery: the phone page's icon, and the percentage beside it on every card but the smallest.
  const uint8_t battery = reading == nullptr ? BATTERY_UNKNOWN : reading->batteryPercent;
  const int batteryX = dense ? right - spec.batteryW - CARD_BATTERY_TERMINAL_W : left;
  const int batteryTop = y + spec.footY - spec.batteryH + (dense ? 1 : 0);
  setCardRect(v.battery, batteryX, batteryTop, batteryX + spec.batteryW, batteryTop + spec.batteryH);
  v.batteryColor = batteryHealthColor(battery, slot.activeColor, slot.warningColor, slot.dangerColor, slot.mutedColor);
  v.batteryFillW = battery == BATTERY_UNKNOWN ? 0 : (int16_t)max(1, ((spec.batteryW - 4) * min((int)battery, 100) + 50) / 100);
  v.prints[FIELD_BATTERY] = cardPrint(v.prints[FIELD_BATTERY], ((uint32_t)v.batteryFillW << 16) | v.batteryColor);
  int footLeft = batteryX + spec.batteryW + CARD_BATTERY_TERMINAL_W;
  if (!dense)
  {
    char text[8];
    if (battery == BATTERY_UNKNOWN) strlcpy(text, UI_DASH, sizeof(text));
    else snprintf(text, sizeof(text), "%u%%", (unsigned)battery);
    const int textX = footLeft + CARD_BATTERY_GAP;
    addCardText(v, FIELD_BATTERY, *spec.footFont, textX, y + spec.footY, battery < 25 ? slot.dangerColor : slot.mutedColor, text);
    footLeft = textX + uiTextWidth(*spec.footFont, "100%");
  }
  const int footTop = dense ? batteryTop : y + spec.footY - spec.footFont->ascent - 1;
  const int footBottom = dense ? batteryTop + spec.batteryH : y + spec.footY + spec.footFont->descent;
  setCardRect(v.fields[FIELD_BATTERY], batteryX, footTop, footLeft, footBottom);

  if (!dense)
  {
    const int cornerLeft = footLeft + 6;
    char text[24];
    if (spec.sinceFont == nullptr) cardWateredText(slot.sensorId, *spec.footFont, right - cornerLeft, slot.w < 130, text, sizeof(text));
    else cardTemperatureText(reading, text, sizeof(text));
    const int textX = right - uiTextWidth(*spec.footFont, text);
    setCardRect(v.fields[FIELD_CORNER], cornerLeft, footTop, right, footBottom);
    if (textX >= cornerLeft) addCardText(v, FIELD_CORNER, *spec.footFont, textX, y + spec.footY, slot.mutedColor, text);
  }

  // The bar. A tapped card gives its place to the rows, except on the smallest.
  if (dense || !tapped)
  {
    const uint8_t field = FIELD_BODY + 3;
    setCardRect(v.bar, left, y + spec.barY, right, y + spec.barY + spec.barH);
    v.fields[field] = v.bar;
    v.barTrack = mixColors(slot.backgroundColor, 85, 0, 0);
    v.barColor = tone;
    v.barFillW = m.barFill < 0 ? 0 : (int16_t)max(2, (width * m.barFill + 50) / 100);
    v.barMarkX = m.barMark < 0 ? -1 : (int16_t)(left + (width * m.barMark + 50) / 100);
    v.prints[field] = cardPrint(cardPrint(cardPrint(v.prints[field], v.barFillW), (uint16_t)v.barMarkX), tone);
  }

  if (tapped && dense)
  {
    // No room for rows: the signal takes the number's place.
    CardSignal signal;
    readCardSignal(slot, reading, signal);
    v.fields[FIELD_BODY] = v.body;
    v.fields[FIELD_BODY].right = (int16_t)(batteryX - 2);
    addCardSignalBars(v, FIELD_BODY, signal, left + CARD_SIGNAL_W, y + 36);
    addCardText(v, FIELD_BODY, *spec.detailFont, left + CARD_SIGNAL_W + 5, y + 36, signal.color, signal.text);
    return;
  }
  if (tapped)
  {
    addCardDetailRows(slot, reading, m, valueColor, spec, v);
    return;
  }

  if (spec.sinceFont != nullptr)
  {
    char text[24];
    cardWateredText(slot.sensorId, *spec.sinceFont, width, slot.w < 130, text, sizeof(text));
    setCardRect(v.fields[FIELD_BODY], left, y + spec.sinceY - spec.sinceFont->ascent, right, y + spec.sinceY + spec.sinceFont->descent);
    addCardText(v, FIELD_BODY, *spec.sinceFont, left, y + spec.sinceY, slot.mutedColor, text);
  }

  const bool art = cardShowsArt(slot);
  if (art) addCardArt(slot, spec, v);

  const uint8_t valueField = FIELD_BODY + 1;
  const int valueRight = dense ? batteryX - 4 : art && !spec.artCentred ? v.fields[FIELD_BODY + 2].left - 1 : right;
  const int valueLeft = left - 1;         // the digits' own left margin
  if (dense && m.word)
  {
    // One line only: the words, or a timer's "4 days".
    char words[20];
    strlcpy(words, m.caption, sizeof(words));
    if (m.tone != slot.mutedColor && !m.waterNow)
    {
      snprintf(words, sizeof(words), "%s %s", m.value, m.caption);
      char* tail = strstr(words, " left");
      if (tail != nullptr) *tail = '\0';
    }
    words[0] = (char)toupper((unsigned char)words[0]);
    static const UiFont* const wordFonts[] = {&UI_B15, &UI_C15, &UI_C13};
    const UiFont& font = fitCardFont(wordFonts, 3, words, valueRight - left);
    addCardText(v, valueField, font, left, y + 36, valueColor, words);
    setCardRect(v.fields[valueField], valueLeft, v.body.top, batteryX - 2, v.body.bottom);
    return;
  }

  const UiFont* const valueFonts[] = {spec.valueFont, spec.valueFont == &UI_B48 ? &UI_B32 : &UI_B20, &UI_B20, &UI_B15};
  const UiFont& valueFont = fitCardFont(valueFonts, 4, m.value, valueRight - valueLeft);
  addCardText(v, valueField, valueFont, valueLeft, y + spec.valueY, valueColor, m.value);
  int valueBottom = y + spec.valueY + 2;
  if (!dense)
  {
    const UiFont& captionFont = m.waterNow ? *spec.captionNowFont : *spec.captionFont;
    const int captionX = spec.captionBeside ? left + uiTextWidth(valueFont, m.value) + 8 : left;
    addCardText(v, valueField, captionFont, captionX, y + spec.captionY, m.waterNow ? tone : slot.mutedColor, m.caption);
    valueBottom = y + spec.captionY + captionFont.descent + 1;
  }
  setCardRect(v.fields[valueField], valueLeft, y + spec.valueY - spec.valueFont->ascent, dense ? batteryX - 2 : valueRight, valueBottom);
}

// ---------------------------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------------------------

// How much of pixel (column, row) lies inside a w x h rectangle with rounded corners, 0-15.
uint8_t roundedCoverage(int column, int row, int w, int h, float radius)
{
  if (column < 0 || row < 0 || column >= w || row >= h) return 0;
  const float px = column + 0.5f;
  const float py = row + 0.5f;
  const float dx = px < radius ? radius - px : px > w - radius ? px - (w - radius) : 0.0f;
  const float dy = py < radius ? radius - py : py > h - radius ? py - (h - radius) : 0.0f;
  if (dx == 0.0f || dy == 0.0f) return 15;
  const float inside = radius + 0.5f - sqrtf(dx * dx + dy * dy);
  return inside >= 1.0f ? 15 : inside <= 0.0f ? 0 : (uint8_t)(inside * 15.0f + 0.5f);
}

// Panel row y from column left up to (not including) right, finished.
void composeCardRow(const CardView& v, int y, int left, int right, uint16_t* out)
{
  const int row = y - v.y;
  const bool cornerRow = row < CARD_RADIUS || row >= v.h - CARD_RADIUS;
  for (int x = left; x < right; x++)
  {
    const int column = x - v.x;
    uint16_t color = v.fill;
    if (column < CARD_RADIUS || column >= v.w - CARD_RADIUS || cornerRow)
    {
      const uint8_t inner = roundedCoverage(column - v.borderW, row - v.borderW, v.w - 2 * v.borderW, v.h - 2 * v.borderW, CARD_RADIUS - v.borderW);
      if (inner < 15) color = uiBlend(v.fill, uiBlend(v.border, v.background, roundedCoverage(column, row, v.w, v.h, CARD_RADIUS)), inner);
    }
    out[x - left] = color;
  }

  if (y >= v.bar.top && y < v.bar.bottom)
  {
    const int barH = v.bar.bottom - v.bar.top;
    for (int x = max(left, (int)v.bar.left); x < min(right, (int)v.bar.right); x++)
    {
      const int column = x - v.bar.left;
      uint16_t color = column < v.barFillW ? v.barColor : v.barTrack;
      const uint8_t inside = roundedCoverage(column, y - v.bar.top, v.bar.right - v.bar.left, barH, barH / 2.0f);
      color = uiBlend(color, v.fill, inside);
      if (v.barMarkX >= 0 && x >= v.barMarkX - 2 && x <= v.barMarkX + 1)
      {
        color = x == v.barMarkX - 2 || x == v.barMarkX + 1 ? v.fill : v.markColor;
      }
      out[x - left] = color;
    }
  }

  if (y >= v.battery.top && y < v.battery.bottom)
  {
    const int top = y - v.battery.top;
    const int bottom = v.battery.bottom - 1 - y;
    for (int x = max(left, (int)v.battery.left); x < min(right, v.battery.right + CARD_BATTERY_TERMINAL_W); x++)
    {
      const int column = x - v.battery.left;
      const int fromRight = v.battery.right - 1 - x;
      if (fromRight < 0)
      {
        if (top >= 3 && bottom >= 3) out[x - left] = v.outlineColor;
        continue;
      }
      const bool edgeColumn = column == 0 || fromRight == 0;
      const bool edgeRow = top == 0 || bottom == 0;
      if (edgeColumn && edgeRow) continue;                       // rounded: the corner pixels stay out
      if (edgeColumn || edgeRow) out[x - left] = v.outlineColor;
      else if (top >= 2 && bottom >= 2 && column >= 2 && column < 2 + v.batteryFillW) out[x - left] = v.batteryColor;
    }
  }

  if (y >= v.signal.top && y < v.signal.bottom)
  {
    for (int x = max(left, (int)v.signal.left); x < min(right, (int)v.signal.right); x++)
    {
      const int column = x - v.signal.left;
      const int bar = column / 4;
      if (column % 4 != 3 && v.signal.bottom - y <= 2 * (bar + 1)) out[x - left] = bar < v.signalBars ? v.signalColor : v.outlineColor;
    }
  }

  if (v.art != nullptr && y >= v.artY && y < v.artY + v.artH)
  {
    const uint16_t* source = v.art + (y - v.artY) / v.artScale * (v.artW / v.artScale);
    for (int x = max(left, (int)v.artX); x < min(right, v.artX + v.artW); x++)
    {
      const uint16_t color = pgm_read_word(&source[(x - v.artX) / v.artScale]);
      if (color != PLANT_TRANSPARENT) out[x - left] = color;
    }
  }

  for (uint8_t i = 0; i < v.textCount; i++)
  {
    const CardText& item = v.texts[i];
    // Two rows more than the font's own reach: brackets and accents.
    if (y < item.y - item.font->ascent - 2 || y >= item.y + item.font->descent + 2 || item.x >= right) continue;
    uiComposeText(*item.font, item.text, item.x, item.y, item.color, y, left, right, out);
  }
}

// One address window and one pixel burst per row, so a glitch on the bus can shift one row at most
// (docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md).
void sendRow(int x, int y, uint16_t* row, int width)
{
  tftBus.writeAddrWindow(x, y, width, 1);
  tftBus.writePixels(row, width);
}

void paintCardRect(const CardView& v, const CardRect& rect)
{
  const int left = max((int)rect.left, max((int)v.x, 0));
  const int right = min((int)rect.right, min(v.x + v.w, min((int)tft.width(), left + (int)(sizeof(cardRow) / sizeof(cardRow[0])))));
  const int bottom = min((int)rect.bottom, min(v.y + v.h, (int)tft.height()));
  if (right <= left) return;
  tft.startWrite();
  for (int y = max((int)rect.top, max((int)v.y, 0)); y < bottom; y++)
  {
    composeCardRow(v, y, left, right, cardRow);
    sendRow(left, y, cardRow, right - left);
  }
  tft.endWrite();
}

// The four corners and the four edges between them, not the rows of text they enclose.
void paintCardBorder(const CardView& v)
{
  const int x[] = {v.x, v.x + CARD_RADIUS, v.x + v.w - CARD_RADIUS, v.x + v.w};
  const int y[] = {v.y, v.y + CARD_RADIUS, v.y + v.h - CARD_RADIUS, v.y + v.h};
  for (uint8_t row = 0; row < 3; row++)
  {
    for (uint8_t column = 0; column < 3; column++)
    {
      if (row == 1 && column == 1) continue;
      CardRect part;
      setCardRect(part, x[column], y[row], x[column + 1], y[row + 1]);
      if (column == 1 && row == 0) part.bottom = (int16_t)(v.y + v.borderW);
      if (column == 1 && row == 2) part.top = (int16_t)(v.y + v.h - v.borderW);
      if (row == 1 && column == 0) part.right = (int16_t)(v.x + v.borderW);
      if (row == 1 && column == 2) part.left = (int16_t)(v.x + v.w - v.borderW);
      paintCardRect(v, part);
    }
  }
}

// Brings a card on screen up to date. Everything is sent only on its first paint, when asked
// (something else painted over it) or when its background tint changes; a tap sends the body once;
// otherwise only the fields that changed are sent, which is usually none.
void paintCard(PlantArtSlot& slot, bool tapped, bool everything)
{
  CardView& v = cardView;
  buildCard(slot, tapped, v);
  if (everything || slot.paintedAs == 0 || slot.paintedFill != v.fill)
  {
    paintCardRect(v, v.fields[FIELD_BORDER]);
  }
  else
  {
    if (v.prints[FIELD_BORDER] != slot.paintedFields[FIELD_BORDER]) paintCardBorder(v);
    const bool body = slot.paintedAs != v.paintAs;
    if (body) paintCardRect(v, v.body);
    for (uint8_t i = FIELD_NAME; i < CARD_FIELD_COUNT; i++)
    {
      if (v.prints[i] == slot.paintedFields[i]) continue;
      if (body && v.fields[i].bottom <= v.body.bottom && i >= FIELD_BODY) continue;
      paintCardRect(v, v.fields[i]);
    }
  }
  slot.paintedAs = v.paintAs;
  slot.paintedFill = v.fill;
  memcpy(slot.paintedFields, v.prints, sizeof(slot.paintedFields));
}

void expandPlantCardInPlace(PlantArtSlot& slot)
{
  // Also the periodic repaint of an open card (DETAIL_FULL_RESYNC_MS), which must send every pixel.
  const bool resync = slot.paintedAs >= CARD_TAPPED;
  slot.nextDetailFullResyncMs = millis() + DETAIL_FULL_RESYNC_MS;
  paintCard(slot, true, resync);
}

void collapsePlantCardInPlace(PlantArtSlot& slot)
{
  paintCard(slot, false, false);
  slot.nextFrameMs = millis() + slot.frameIntervalMs;
}

// The next pose of a card's art, and nothing else of the card.
void paintCardArt(PlantArtSlot& slot)
{
  CardView& v = cardView;
  v.textCount = 0;
  v.bar = v.battery = v.signal = CardRect();
  v.x = (int16_t)slot.x;
  v.y = (int16_t)slot.y;
  v.w = (int16_t)slot.w;
  v.h = (int16_t)slot.h;
  v.borderW = 0;
  v.fill = slot.paintedFill;
  v.prints[FIELD_BODY + 2] = 2166136261UL;
  addCardArt(slot, cardSpec(slot.w, slot.h), v);
  if (slot.paintedFields[FIELD_BODY + 2] == v.prints[FIELD_BODY + 2]) return;
  paintCardRect(v, v.fields[FIELD_BODY + 2]);
  slot.paintedFields[FIELD_BODY + 2] = v.prints[FIELD_BODY + 2];
}

// ---------------------------------------------------------------------------------------------
// Title bar
// ---------------------------------------------------------------------------------------------

const int HEADER_MARGIN = 9;
uint32_t headerStatusPrint = 0;
uint32_t headerAddressPrint = 0;

// One line of text on a solid background; the rectangle and the text are sent together.
void paintHeaderText(const CardRect& rect, const UiFont& font, const char* text, int x, int baseline, uint16_t color, uint16_t background)
{
  const int width = min(rect.right - rect.left, (int)(sizeof(cardRow) / sizeof(cardRow[0])));
  tft.startWrite();
  for (int y = rect.top; y < rect.bottom; y++)
  {
    for (int i = 0; i < width; i++) cardRow[i] = background;
    uiComposeText(font, text, x, baseline, color, y, rect.left, rect.left + width, cardRow);
    sendRow(rect.left, y, cardRow, width);
  }
  tft.endWrite();
}

int headerStatusLeft()
{
  return tft.width() - HEADER_MARGIN - min(200, tft.width() * 42 / 100);
}

void paintHeaderTitle(const char* title, uint16_t color, uint16_t background)
{
  static const UiFont* const fonts[] = {&UI_B18, &UI_B15, &UI_C15};
  char text[64];
  strlcpy(text, title, sizeof(text));
  CardRect rect;
  setCardRect(rect, HEADER_MARGIN, 4, headerStatusLeft() - 6, 30);
  const UiFont& font = fitCardFont(fonts, 3, text, rect.right - rect.left);
  uiTruncate(font, text, sizeof(text), rect.right - rect.left);
  paintHeaderText(rect, font, text, rect.left, 23, color, background);
}

void paintHeaderRight(uint32_t& painted, bool everything, const UiFont& font, const char* text, int baseline, uint16_t color, uint16_t background)
{
  uint32_t print = cardPrint(2166136261UL, color);
  for (const char* c = text; *c != '\0'; c++) print = cardPrint(print, (uint8_t)*c);
  if (!everything && print == painted) return;
  painted = print;
  const int right = tft.width() - HEADER_MARGIN;
  CardRect rect;
  setCardRect(rect, headerStatusLeft(), baseline - font.ascent, right, baseline + font.descent);
  paintHeaderText(rect, font, text, right - uiTextWidth(font, text), baseline, color, background);
}

// Which plants need water, over the address of the phone page.
void paintHeaderStatus(bool everything)
{
  uint8_t thirsty = 0;
  uint8_t advice = 0;
  uint8_t heard = 0;
  uint8_t cards = 0;
  const PlantArtSlot* first = nullptr;
  const PlantArtSlot* any = nullptr;
  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    if (!artSlots[i].enabled) continue;
    SensorReading reading;
    CardMoisture m;
    const bool have = copySensorReading((uint8_t)min((int)artSlots[i].sensorId, 255), reading);
    readCardMoisture(artSlots[i], have ? &reading : nullptr, m);
    cards++;
    any = &artSlots[i];
    heard += m.heard;
    advice += m.advice;
    if (m.waterNow && thirsty++ == 0) first = &artSlots[i];
  }
  if (cards == 0) return;

  const uint16_t background = any->backgroundColor;
  const int width = tft.width() - HEADER_MARGIN - headerStatusLeft();
  static const UiFont* const fonts[] = {&UI_B13, &UI_C13};
  char text[40];
  uint16_t color = any->activeColor;
  if (thirsty > 0)
  {
    color = any->warningColor;
    if (thirsty == 1) snprintf(text, sizeof(text), "Water %s", first->plant);
    if (thirsty > 1 || uiTextWidth(UI_C13, text) > width) snprintf(text, sizeof(text), "%u plant%s water", thirsty, thirsty == 1 ? " needs" : "s need");
  }
  else if (advice == cards) strlcpy(text, cards == 1 ? "Your plant is fine" : "All plants are fine", sizeof(text));
  else if (advice > 0) strlcpy(text, "Nothing needs water", sizeof(text));
  else
  {
    color = any->mutedColor;
    strlcpy(text, heard > 0 ? "No watering advice yet" : "Waiting for the probes", sizeof(text));
  }
  paintHeaderRight(headerStatusPrint, everything, fitCardFont(fonts, 2, text, width), text, 15, color, background);
}

// Second line of the title bar: where to open the phone page.
void paintHeaderAddress(bool everything, uint16_t color, uint16_t background)
{
#if TREEBEARD_ENABLE_WIFI
  if (wifiSetupPortalActive) return;
  char text[24];
  if (wifiStationDesired && !wifiStationConnected) strlcpy(text, "WiFi reconnecting", sizeof(text));
  else
  {
    const IPAddress address = currentIpAddress();
    snprintf(text, sizeof(text), "%u.%u.%u.%u", address[0], address[1], address[2], address[3]);
  }
  paintHeaderRight(headerAddressPrint, everything, UI_R11, text, 28, color, background);
#endif
}
