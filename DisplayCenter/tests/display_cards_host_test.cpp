// Runs the receiver's real card painter (CardUi.h) on the PC against a panel held in memory.
// Compiled by verify_display_card_layout.mjs, which also writes sketch_parts.h: the few functions
// and constants the painter uses from the sketch itself.
//   display_cards_host_test check <cards> ...        every state of a card in that grid
//   display_cards_host_test picture <cards> <tapped card or -1> <file.ppm>
#include <Arduino.h>
#include <string>
#include <vector>

#define TREEBEARD_ENABLE_WIFI 1
#define portENTER_CRITICAL(lock) (void)(lock)
#define portEXIT_CRITICAL(lock) (void)(lock)
int temperatureCompensationMux = 0;
uint32_t clockMs = 400000000UL;
uint32_t millis() { return clockMs; }

// The panel. sent counts pixels, so a refresh that repaints more than it should is caught.
struct Panel
{
  int w = 480, h = 320;
  std::vector<uint16_t> pixels = std::vector<uint16_t>(480 * 480, 0);
  long sent = 0;
  bool outside = false;
  int allowLeft = 0, allowTop = 0, allowRight = 480, allowBottom = 480;
  int atX = 0, atY = 0;
  int width() { return w; }
  int height() { return h; }
  void startWrite() {}
  void endWrite() {}
  void writeAddrWindow(int x, int y, int, int) { atX = x; atY = y; }
  void writePixels(uint16_t* row, uint32_t count)
  {
    for (uint32_t i = 0; i < count; i++)
    {
      const int x = atX + (int)i;
      if (x < 0 || atY < 0 || x >= w || atY >= h || x < allowLeft || x >= allowRight || atY < allowTop || atY >= allowBottom) { outside = true; continue; }
      pixels[atY * w + x] = row[i];
    }
    sent += count;
  }
  void fill(uint16_t color) { std::fill(pixels.begin(), pixels.end(), color); }
} tft;
Panel& tftBus = tft;

struct SensorReading
{
  bool seen = false, moistureSeen = false, boardTempValid = false, msv4 = false, msv4MeasuredAtLeast = false;
  bool hasRaw = false, wideRaw = false, rawCharging = false;
  uint32_t lastMoistureMs = 0, lastSeenMs = 0, msv4MeasuredMs = 0, wake = 0, received = 0, missedTotal = 0, rawFdcCounts = 0;
  uint16_t moisture = 0, rawMoistureKHz = 0;
  uint8_t batteryPercent = 255;
  int rssi = 0;
  int16_t rawBoardTempQuarterC = 0;
};
enum class WaterVerdict : uint8_t { None, Ok, WaterNow, Overdue };
struct AutoCalState
{
  WaterVerdict verdict = WaterVerdict::None;
  int16_t waterLeft = -1;
  bool ready = false, region = false, uncertain = false, outOfSoil = false, soonerThanUsual = false;
  int dryBound = 0, wetBound = 0;
  float daysSinceLastWatering = -1.0f;
  uint32_t pulledAtMillis = 0;
};
namespace water_left { inline int threshold(int line) { return line ? std::max(5, std::min(60, line)) : 10; } }
struct IPAddress { uint8_t part[4]; uint8_t operator[](int i) const { return part[i]; } };
IPAddress currentIpAddress() { return {{10, 0, 0, 35}}; }
bool wifiSetupPortalActive = false, wifiStationDesired = true, wifiStationConnected = true;
SensorReading sensors[17];
AutoCalState autoCal[17];
uint8_t cardWaterDays[17] = {}, cardWaterLinePercent[17] = {};
uint32_t staleSeconds = 3900;
bool copySensorReading(uint8_t id, SensorReading& out) { if (id == 0 || id > 16) return false; out = sensors[id]; return true; }
bool copyAutoCalState(uint8_t id, AutoCalState& out) { if (id == 0 || id > 16) return false; out = autoCal[id]; return true; }

#include "sketch_parts.h"
PlantArtSlot artSlots[MAX_ART_SLOTS];
uint8_t artSlotCount = 0;
#include "CardUi.h"

uint16_t rgb(uint32_t hex) { return (uint16_t)(((hex >> 19) & 31) << 11 | ((hex >> 10) & 63) << 5 | ((hex >> 3) & 31)); }

enum Kind { WAITING, NO_READING, AIR, UNCERTAIN, LEARNING, OK_MSV4, OK_OLDER, NOW_NUMBER, NOW_LOW, OVERDUE_MSV4, OVERDUE_OLDER,
  SOONER, TIMER_DAYS, TIMER_HOURS, TIMER_DUE, TIMER_WAITING, CLOUD_OK, CLOUD_NOW, RAW, RAW_DRY, KINDS };
struct State
{
  const char* name;
  const char* art;
  int quarters;          // temperature, 9999 = not reported
  int battery;
  float days;            // since watering, -1 unknown
  Kind kind;
  int percent;
};

void applyState(uint8_t id, const State& s, PlantArtSlot& slot)
{
  SensorReading r;
  AutoCalState a;
  const Kind k = s.kind;
  r.seen = k != WAITING;
  r.moistureSeen = r.seen && k != NO_READING;
  r.msv4 = k != OK_OLDER && k != OVERDUE_OLDER && k != NOW_LOW && k != RAW_DRY;
  r.hasRaw = r.wideRaw = r.seen;
  r.rawFdcCounts = r.msv4 ? 790000 : 268435455;
  r.lastSeenMs = r.lastMoistureMs = clockMs - 480000UL;
  r.msv4MeasuredMs = clockMs - 999UL * 3600UL * 100UL;
  r.msv4MeasuredAtLeast = true;
  r.wake = 4294967295UL;
  r.received = 9999999;
  r.missedTotal = 1234567;
  r.rssi = -101 + (s.battery % 50);
  r.batteryPercent = (uint8_t)s.battery;
  r.boardTempValid = r.seen && s.quarters != 9999;
  r.rawBoardTempQuarterC = (int16_t)(r.boardTempValid ? s.quarters : 0);
  int percent = s.percent;
  if (k == NOW_NUMBER || k == NOW_LOW || k == TIMER_DUE || k == CLOUD_NOW) percent = -5;
  if (k == OVERDUE_MSV4 || k == OVERDUE_OLDER || k == SOONER) percent = -40;
  r.moisture = (uint16_t)(k == RAW ? 65535 : k == RAW_DRY ? 100 : 10000 + percent * 100);
  slot.autoEnabled = k != RAW && k != RAW_DRY;
  a.ready = slot.autoEnabled && k != AIR && k != UNCERTAIN && k != LEARNING;
  a.region = a.ready;
  const bool timer = k == TIMER_DAYS || k == TIMER_HOURS || k == TIMER_DUE || k == TIMER_WAITING;
  // The receiver's own answer for an MSV4 probe, with a range that would say something else. Older probes, and the
  // CLOUD_ states (an MSV4 probe before the receiver's first answer), have only the range.
  if (a.ready && r.msv4 && k != CLOUD_OK && k != CLOUD_NOW)
  {
    a.verdict = k == OVERDUE_MSV4 || k == SOONER ? WaterVerdict::Overdue
      : k == NOW_NUMBER || k == TIMER_DUE ? WaterVerdict::WaterNow : WaterVerdict::Ok;
    a.waterLeft = (int16_t)(a.verdict != WaterVerdict::Ok ? (s.battery == 5 ? 60 : 6) : timer ? -1 : max(1, s.percent));
  }
  else
  {
    a.dryBound = 10000;
    a.wetBound = 20000;
  }
  a.outOfSoil = k == AIR;
  a.uncertain = k == UNCERTAIN;
  a.soonerThanUsual = k == SOONER;
  a.daysSinceLastWatering = k == TIMER_WAITING ? -1.0f : k == TIMER_DAYS ? 1.0f : k == TIMER_HOURS ? 59.5f : k == TIMER_DUE ? 61.0f : s.days;
  a.pulledAtMillis = clockMs;
  cardWaterDays[id] = timer ? 60 : 0;
  cardWaterLinePercent[id] = s.battery == 5 ? 60 : 0;
  sensors[id] = r;
  autoCal[id] = a;
}

void setSlot(PlantArtSlot& slot, uint8_t id, const State& s, int x, int y, int w, int h)
{
  slot = PlantArtSlot();
  slot.enabled = true;
  slot.sensorId = id;
  strlcpy(slot.plant, s.name, sizeof(slot.plant));
  strlcpy(slot.art, s.art, sizeof(slot.art));
  slot.x = x; slot.y = y; slot.w = w; slot.h = h;
  slot.backgroundColor = rgb(0x0E141B);
  slot.surfaceColor = rgb(0x17212B);
  slot.textColor = rgb(0xF5F7FA);
  slot.mutedColor = rgb(0x8FA3AD);
  slot.activeColor = rgb(0x20C997);
  slot.warningColor = rgb(0xFFB020);
  slot.dangerColor = rgb(0xFF5A5F);
  applyState(id, s, slot);
}

void geometry(int count, int index, int& x, int& y, int& w, int& h)
{
  const DashboardGrid grid = gridForCardCount(count);
  w = (tft.w - 12 - 6 * (grid.columns - 1)) / grid.columns;
  h = (tft.h - 34 - 6 - 6 * (grid.rows - 1)) / grid.rows;
  const int row = index / grid.columns, rest = count % grid.columns;
  const int items = rest > 0 && row == count / grid.columns ? rest : grid.columns;
  x = 6 + (grid.columns - items) * (w + 6) / 2 + index % grid.columns * (w + 6);
  y = 34 + row * (h + 6);
}

int problems = 0;
std::string where;
void fail(const std::string& what)
{
  if (++problems <= 12) printf("  %s: %s\n", what.c_str(), where.c_str());
}

// Where a text's letters really land, from the same routine that paints them.
CardRect inkOf(const CardText& t)
{
  CardRect ink;
  bool any = false;
  uint16_t row[560];
  for (int y = t.y - 60; y < t.y + 20; y++)
  {
    memset(row, 0, sizeof(row));
    uiComposeText(*t.font, t.text, t.x, t.y, 0xFFFF, y, -40, 520, row);
    for (int i = 0; i < 560; i++)
    {
      if (row[i] == 0) continue;
      const int x = i - 40;
      if (!any) setCardRect(ink, x, y, x + 1, y + 1);
      any = true;
      ink.left = (int16_t)min((int)ink.left, x);
      ink.right = (int16_t)max((int)ink.right, x + 1);
      ink.bottom = (int16_t)(y + 1);
    }
  }
  return ink;
}
bool within(const CardRect& a, const CardRect& b) { return a.left >= b.left && a.right <= b.right && a.top >= b.top && a.bottom <= b.bottom; }
bool touch(const CardRect& a, const CardRect& b, int gap) { return a.left < b.right + gap && b.left < a.right + gap && a.top < b.bottom && b.top < a.bottom; }
bool empty(const CardRect& r) { return r.right <= r.left || r.bottom <= r.top; }

// Nothing may touch anything else, leave the card's padding, or leave the field that erases it.
void checkLayout(PlantArtSlot& slot, bool tapped)
{
  buildCard(slot, tapped, cardView);
  const CardView& v = cardView;
  struct Item { std::string name; CardRect rect; bool text; };
  std::vector<Item> items;
  CardRect card;
  setCardRect(card, v.x + 4, v.y + 3, v.x + v.w - 4, v.y + v.h - 3);
  for (uint8_t i = 0; i < v.textCount; i++)
  {
    const CardRect ink = inkOf(v.texts[i]);
    bool owned = false;
    for (uint8_t f = FIELD_NAME; f < CARD_FIELD_COUNT; f++) owned = owned || within(ink, v.fields[f]);
    // The name never changes without a full paint, so its brackets may reach past the line's own field.
    if (!owned && i > 0) fail(std::string("a text leaves the field that repaints it: ") + v.texts[i].text);
    items.push_back({v.texts[i].text, ink, true});
  }
  if (!empty(v.bar)) items.push_back({"bar", v.bar, false});
  if (!empty(v.signal)) items.push_back({"signal bars", v.signal, false});
  if (!empty(v.battery))
  {
    CardRect battery = v.battery;
    battery.right += CARD_BATTERY_TERMINAL_W;
    items.push_back({"battery", battery, false});
  }
  if (v.art != nullptr)
  {
    CardRect art;
    setCardRect(art, v.artX, v.artY, v.artX + v.artW, v.artY + v.artH);
    if (!within(art, v.fields[FIELD_BODY + 2])) fail("the art leaves its box");
    items.push_back({"art", art, false});
  }
  for (size_t i = 0; i < items.size(); i++)
  {
    if (!within(items[i].rect, card)) fail("too close to the card's edge: " + items[i].name);
    for (size_t j = i + 1; j < items.size(); j++)
      if (touch(items[i].rect, items[j].rect, 2)) fail(items[i].name + " touches " + items[j].name);
  }
}

typedef std::vector<uint16_t> Pixels;
Pixels grab(const PlantArtSlot& s)
{
  Pixels out;
  for (int y = s.y; y < s.y + s.h; y++) out.insert(out.end(), &tft.pixels[y * tft.w + s.x], &tft.pixels[y * tft.w + s.x] + s.w);
  return out;
}

int checkCount(int count)
{
  int x, y, w, h;
  geometry(count, 0, x, y, w, h);
  tft.allowLeft = x; tft.allowRight = x + w; tft.allowTop = y; tft.allowBottom = y + h;
  std::vector<State> states;
  int turn = 0;
  const char* arts[] = {"monstera", "wide_planter", "color_vine_pot", "cup_plant", "no such art"};
  for (const char* name : {"Hoya", "Thaumatophyllum", "Sixteen letters!", "Twenty-three letters (j)", "Monstera d\xC3\xA9lici\xC3\xB6sa"})
    for (int kind = 0; kind < KINDS; kind++)
      for (int battery : {255, 5, 40, 100})
      {
        turn++;
        const float days[] = {-1.0f, 0.04f, 0.98f, 1.2f, 12.0f, 99.0f, 365.0f};
        const int temps[] = {9999, 85, -160, 400, 0};
        const int percents[] = {100, 62, 0, 9};
        states.push_back({name, arts[turn % 5], temps[turn % 5], battery, days[turn % 7], (Kind)kind, percents[turn % 4]});
      }

  PlantArtSlot slot;
  auto paintedFull = [&](const State& s, bool tapped, uint8_t frame) {
    tft.fill(rgb(0x0E141B));
    PlantArtSlot fresh;
    setSlot(fresh, 1, s, x, y, w, h);
    fresh.frame = frame;
    paintCard(fresh, tapped, true);
    return grab(fresh);
  };
  State previous = states.back();
  for (const State& s : states)
  {
    for (uint32_t phase : {0U, 500U})
    {
      clockMs = 400000000UL + phase;
      char text[160];
      snprintf(text, sizeof(text), "%d cards, \"%s\", state %d, battery %d, %.2f days, %d quarter degrees", count, s.name, (int)s.kind, s.battery, s.days, s.quarters);
      where = text;
      const Pixels normal = paintedFull(s, false, 0);
      const Pixels normalNext = paintedFull(s, false, 1);
      const Pixels detail = paintedFull(s, true, 0);
      setSlot(slot, 1, s, x, y, w, h);
      checkLayout(slot, false);
      checkLayout(slot, true);

      // The same card reached from another state, by refreshes only.
      for (bool tapped : {false, true})
      {
        setSlot(slot, 1, previous, x, y, w, h);
        strlcpy(slot.plant, s.name, sizeof(slot.plant));   // name and art change only with a full paint
        strlcpy(slot.art, s.art, sizeof(slot.art));
        tft.fill(rgb(0x0E141B));
        paintCard(slot, tapped, true);
        applyState(1, s, slot);
        paintCard(slot, tapped, false);
        if (grab(slot) != (tapped ? detail : normal)) fail(tapped ? "a refresh of a tapped card differs from a full paint" : "a refresh differs from a full paint");
        tft.sent = 0;
        paintCard(slot, tapped, false);
        if (tft.sent != 0) fail("a refresh with nothing new still paints");
      }
      collapsePlantCardInPlace(slot);
      if (grab(slot) != normal) fail("closing a tapped card differs from a full paint");
      tft.sent = 0;
      expandPlantCardInPlace(slot);
      if (grab(slot) != detail) fail("opening a card differs from a full paint");
      if (tft.sent >= (long)w * h) fail("a tap repaints the whole card");
      expandPlantCardInPlace(slot);                        // the periodic resync
      if (grab(slot) != detail) fail("the resync of a tapped card differs");
      collapsePlantCardInPlace(slot);
      slot.frame = 1;
      if (cardShowsArt(slot)) paintCardArt(slot);
      if (grab(slot) != normalNext) fail("the next art pose differs from a full paint");
      tft.sent = 0;
      paintCard(slot, false, false);
      if (tft.sent != 0) fail("a refresh after an art pose still paints");
    }
    // A blink: only the border, the words and the bar.
    clockMs = 400000000UL;
    setSlot(slot, 1, s, x, y, w, h);
    paintCard(slot, false, true);
    clockMs += 500;
    applyState(1, s, slot);
    tft.sent = 0;
    paintCard(slot, false, false);
    const bool blinks = s.kind == OVERDUE_MSV4 || s.kind == OVERDUE_OLDER || s.kind == RAW_DRY;
    if (blinks != (tft.sent > 0)) fail(blinks ? "an overdue card does not blink" : "a card blinks that should not");
    if (tft.sent > (long)w * h / 2) fail("a blink repaints most of the card");
    previous = s;
  }
  if (tft.outside) { where = "at any time"; fail("something was painted outside the card"); }
  printf("%2d cards (%dx%d): %d states, %d problems\n", count, w, h, (int)states.size() * 2, problems);
  return problems;
}

// What a card says in each state, and that an MSV4 card says it from the receiver's own answer.
void checkWords()
{
  struct Case { const char* name; Kind kind; const char* value; const char* caption; int fill, mark; uint32_t tone; bool now, blinks; } cases[] = {
    {"water left", OK_MSV4, "62%", "water left", 62, 10, 0x20C997, false, false},
    {"older probe", OK_OLDER, "62%", "moisture", 73, 30, 0x20C997, false, false},
    {"reminder", NOW_NUMBER, "6%", "Water now", 6, 10, 0xFFB020, true, false},
    {"older probe, dry", NOW_LOW, "Low", "Water now", 27, 30, 0xFFB020, true, false},
    {"overdue", OVERDUE_MSV4, "6%", "Water now", 6, 10, 0xFF5A5F, true, true},
    {"older probe, overdue", OVERDUE_OLDER, "Low", "Water now", 2, 30, 0xFF5A5F, true, true},
    {"sooner than usual", SOONER, "6%", "Water now", 6, 10, 0xFF5A5F, true, false},
    {"timer", TIMER_DAYS, "59", "days left", 98, -1, 0x20C997, false, false},
    {"timer due", TIMER_DUE, "Due", "Water now", 0, -1, 0xFFB020, true, false},
    {"timer after a restart", TIMER_WAITING, UI_DASH, "waiting", -1, -1, 0x20C997, false, false},
    {"range from the cloud", CLOUD_OK, "62%", "water left", 62, 10, 0x20C997, false, false},
    {"range from the cloud, dry", CLOUD_NOW, "Low", "Water now", 0, 10, 0xFFB020, true, false}};
  for (const Case& c : cases)
  {
    PlantArtSlot slot;
    setSlot(slot, 1, {"Hoya", "monstera", 85, 100, 1.0f, c.kind, 62}, 0, 34, 231, 280);
    CardMoisture m;
    SensorReading reading = sensors[1];
    readCardMoisture(slot, &reading, m);
    char got[120];
    snprintf(got, sizeof(got), "%s / %s, bar %d mark %d%s%s", m.value, m.caption, m.barFill, m.barMark, m.waterNow ? ", water now" : "", m.blinks ? ", blinks" : "");
    where = std::string("card words, ") + c.name;
    if (strcmp(m.value, c.value) != 0 || strcmp(m.caption, c.caption) != 0 || m.barFill != c.fill || m.barMark != c.mark ||
        m.tone != rgb(c.tone) || m.waterNow != c.now || m.blinks != c.blinks) fail(std::string("reads ") + got);
  }
}

int checkHeader()
{
  checkWords();
  tft.allowTop = 0; tft.allowBottom = 34; tft.allowLeft = 0; tft.allowRight = tft.w;
  const State fine = {"Hoya", "monstera", 85, 100, 3.0f, OK_MSV4, 62};
  struct Case { const char* name; Kind first, second; const char* want; } cases[] = {
    {"Hoya", OK_MSV4, OK_MSV4, "all fine"}, {"Hoya", NOW_NUMBER, OK_MSV4, "one"}, {"Twenty-three letters WW", NOW_NUMBER, OK_MSV4, "one, long name"},
    {"Hoya", NOW_LOW, TIMER_DUE, "two"}, {"Hoya", AIR, OK_MSV4, "partly known"}, {"Hoya", LEARNING, AIR, "no advice"}, {"Hoya", WAITING, WAITING, "nothing heard"}};
  std::vector<Pixels> seen;
  for (const Case& c : cases)
  {
    where = std::string("title bar, ") + c.want;
    State a = fine, b = fine;
    a.name = c.name; a.kind = c.first; b.kind = c.second;
    artSlotCount = 2;
    setSlot(artSlots[0], 1, a, 0, 34, 231, 280);
    setSlot(artSlots[1], 2, b, 240, 34, 231, 280);
    tft.fill(rgb(0x0E141B));
    paintHeaderTitle("A dashboard title that is far too long for the panel", 0xFFFF, rgb(0x0E141B));
    paintHeaderAddress(true, 0xFFFF, rgb(0x0E141B));
    paintHeaderStatus(true);
    Pixels now(tft.pixels.begin(), tft.pixels.begin() + 480 * 34);
    for (const Pixels& other : seen) if (other == now) fail("two different states read the same");
    seen.push_back(now);
    tft.sent = 0;
    paintHeaderStatus(false);
    paintHeaderAddress(false, 0xFFFF, rgb(0x0E141B));
    if (tft.sent != 0) fail("a refresh with nothing new still paints");
  }
  if (tft.outside) fail("painted outside the title bar");
  printf("title bar: %d states, %d problems\n", (int)seen.size(), problems);
  return problems;
}

void picture(int count, int tapped, const char* path)
{
  const State six[] = {{"Thaumatophyllum", "cactus_cluster", 68, 47, 12.5f, OK_OLDER, 38}, {"MSV4 1", "monstera", 84, 100, 11.2f, OK_MSV4, 62},
    {"MSV4 2", "cup_plant", 84, 100, 9.1f, OK_MSV4, 70}, {"MSV4 3", "sprout_pot", 85, 18, 9.0f, NOW_NUMBER, 6},
    {"MSV4 unsealed", "color_hanging_vine", 88, 100, 1.1f, OK_MSV4, 100}, {"Hoya", "color_vine_pot", 88, 255, -1.0f, AIR, 0}};
  const State others[] = {{"Plant 1", "color_vine_pot", 56, 100, 0.9f, TIMER_DAYS, 64}, {"Plant 2", "monstera", 52, 83, 8.1f, OVERDUE_MSV4, 9},
    {"Fern", "wide_planter", 52, 83, 8.1f, LEARNING, 9}, {"Aloe", "spindly", 52, 83, 0.4f, SOONER, 9}};
  tft.fill(rgb(0x0E141B));
  artSlotCount = (uint8_t)count;
  for (int i = 0; i < count; i++)
  {
    int x, y, w, h;
    geometry(count, i, x, y, w, h);
    setSlot(artSlots[i], (uint8_t)(i + 1), count < 4 ? others[i] : i < 6 ? six[i] : others[(i - 6) % 4], x, y, w, h);
    paintCard(artSlots[i], i == tapped, true);
  }
  paintHeaderTitle("Plant Monitoring Center", rgb(0xF5F7FA), rgb(0x0E141B));
  paintHeaderAddress(true, rgb(0x8FA3AD), rgb(0x0E141B));
  paintHeaderStatus(true);
  FILE* f = fopen(path, "wb");
  fprintf(f, "P6 %d %d 255\n", tft.w, tft.h);
  for (int i = 0; i < tft.w * tft.h; i++)
  {
    const uint16_t c = tft.pixels[i];
    const uint8_t out[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)};
    fwrite(out, 1, 3, f);
  }
  fclose(f);
}

int main(int argc, char** argv)
{
  if (argc == 5 && strcmp(argv[1], "picture") == 0) { picture(atoi(argv[2]), atoi(argv[3]), argv[4]); return 0; }
  if (argc == 3 && strcmp(argv[1], "check") == 0) return (strcmp(argv[2], "header") == 0 ? checkHeader() : checkCount(atoi(argv[2]))) > 0;
  return 2;
}
