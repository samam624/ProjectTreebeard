/*********************************************************************
  Treebeard ESP32 BLE advertisement display runtime.

  Flash this sketch once. After that, update the screen layout by pushing
  ui.json over WiFi:

    python scripts/push_display_ui.py --file ui/display_default.json

  Arduino library requirements:
    - ESP32 board package
    - GFX Library for Arduino
    - ArduinoJson
    - XPT2046_Touchscreen

  The board starts an access point named Display-Center by default (MSV2-Display before rename-pass2-v3):
    SSID:     Display-Center
    password: none
    updater:  http://192.168.4.1/ui
    status:   http://192.168.4.1/data
*********************************************************************/

// Bring-up stage:
//   0 = serial-only safe boot
//   1 = display-only smoke test
//   2 = display + WiFi updater runtime, BLE off
//   3 = full runtime with BLE scanning
#define TREEBEARD_BRINGUP_STAGE 3

#define TREEBEARD_SAFE_BOOT (TREEBEARD_BRINGUP_STAGE == 0)
#define TREEBEARD_DISPLAY_TEST (TREEBEARD_BRINGUP_STAGE == 1)
#define TREEBEARD_ENABLE_DISPLAY (TREEBEARD_BRINGUP_STAGE >= 1)
#define TREEBEARD_ENABLE_WIFI (TREEBEARD_BRINGUP_STAGE >= 2)
#define TREEBEARD_ENABLE_BLE (TREEBEARD_BRINGUP_STAGE >= 3)
#define TREEBEARD_SAFE_BOOT_LED_PIN 2
#define TREEBEARD_SAFE_BOOT_BLINK_MS 500
// 2026-09-02: build-tag prefix changed MSV2 -> Treebeard with the project rename. Given its
// own date/suffix rather than reusing the 2026-08-31 one, so the two prefixes never describe
// the same tag - every historical record at or before 2026-08-31 legitimately reads
// "MSV2 runtime build ..." because that is what those binaries actually reported.
#define TREEBEARD_BUILD_TAG "Treebeard runtime build 2026-12-25 own-verdict-v1"

// 1 prints every accepted probe reading on the serial port, about 40 short writes each
// (arduino_display.ps1 -DebugReadings). Off in every image a receiver runs.
#ifndef TREEBEARD_DEBUG_READINGS
#define TREEBEARD_DEBUG_READINGS 0
#endif

#ifndef TREEBEARD_FORCE_WIFI_SETUP
#define TREEBEARD_FORCE_WIFI_SETUP 0
#endif

#include <Arduino.h>
#include "esp_heap_caps.h"
#include <math.h>
#if TREEBEARD_ENABLE_WIFI
#include <FS.h>
using fs::FS;
using fs::File;
#endif

#if TREEBEARD_ENABLE_DISPLAY
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include "PlantSpriteCatalog.h"
#endif

#if TREEBEARD_SAFE_BOOT || TREEBEARD_DISPLAY_TEST

void setup()
{
  pinMode(TREEBEARD_SAFE_BOOT_LED_PIN, OUTPUT);
  digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, LOW);

  Serial.begin(115200);
  uint32_t startMs = millis();
  while (millis() - startMs < 5000)
  {
    Serial.println("[Treebeard safe boot] waiting for serial");
    digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, !digitalRead(TREEBEARD_SAFE_BOOT_LED_PIN));
    delay(250);
  }

  Serial.println();
  Serial.println("[Treebeard safe boot] setup reached");
#if TREEBEARD_DISPLAY_TEST
  // Backlight is gated by Q2 (2N7002) on GPIO11, non-inverted -- see
  // Treebeard_ESP32_Backlight_Test. Arduino_GFX doesn't drive this pin itself,
  // so it has to be switched on explicitly or the panel stays dark even
  // though SPI init/draw succeeds.
  Serial.println("[Treebeard display test] enabling 75% backlight PWM (GPIO11)");
  if (!ledcAttach(11, 1000, 10))
  {
    Serial.println("[Treebeard display test] backlight PWM attach failed");
  }
  ledcWrite(11, 575); // 75%^2 perceived-brightness curve, 10-bit duty

  Serial.println("[Treebeard display test] initializing Arduino_GFX");
  Arduino_DataBus* testBus = new Arduino_ESP32SPI(14, 16, 12, 13, -1);
  Arduino_GFX* testGfx = new Arduino_ST7796(testBus, 15, 1, false, 320, 480);
  if (testBus == nullptr || testGfx == nullptr)
  {
    Serial.println("[Treebeard display test] allocation failed");
    return;
  }
  Serial.println("[Treebeard display test] allocation complete");

  Serial.println("[Treebeard display test] calling begin()");
  testGfx->begin();
  Serial.println("[Treebeard display test] begin() complete");

  Serial.println("[Treebeard display test] drawing");
  testGfx->setRotation(1);
  testGfx->fillScreen(0x0000);
  testGfx->setTextColor(0xFFFF, 0x0000);
  testGfx->setCursor(8, 8);
  testGfx->setTextSize(2);
  testGfx->println("Treebeard display test");
  testGfx->setTextColor(0x07E0, 0x0000);
  testGfx->setCursor(8, 32);
  testGfx->setTextSize(1);
  testGfx->println("If you see this, display works.");
  Serial.println("[Treebeard display test] init/draw complete");
#else
  Serial.println("[Treebeard safe boot] no display, WiFi, BLE, LittleFS, or ArduinoJson loaded");
#endif
  Serial.println("[Treebeard safe boot] GPIO 2 heartbeat active if your board has that LED");
  Serial.flush();
}

void loop()
{
  static uint32_t lastPrintMs = 0;
  static uint32_t lastBlinkMs = 0;
  static bool blinkState = false;
  uint32_t now = millis();

  if (now - lastBlinkMs >= TREEBEARD_SAFE_BOOT_BLINK_MS)
  {
    lastBlinkMs = now;
    blinkState = !blinkState;
    digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, blinkState ? HIGH : LOW);
  }

  if (now - lastPrintMs >= 1000)
  {
    lastPrintMs = now;
    Serial.print("[Treebeard safe boot] alive ms=");
    Serial.println(now);
  }
}

#else

#include <ArduinoJson.h>
#if TREEBEARD_ENABLE_BLE
#include <BLEDevice.h>
#include <BLEScan.h>
#endif
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_partition.h>
#include <esp_cpu.h>
#include <soc/io_mux_reg.h>
#include <soc/gpio_reg.h>
#include <string.h>

#if TREEBEARD_ENABLE_WIFI
#include <LittleFS.h>
// 2026-08-31: for the postErrno diagnostic in runCloudSnapshotUploader() - lwIP sets errno on
// the failing socket call even though NetworkClientSecure collapses its return to -1.
#include <errno.h>
#include "MobileAppPage.h"
#include "MobileAppPageGz.h"
#include <DNSServer.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/platform.h>
#if defined(TREEBEARD_INCLUDE_WIFI_CREDENTIALS) && __has_include("WiFiCredentials.h")
#include "WiFiCredentials.h"
#endif

#endif

#include "src/Storage.h"
#include "src/ble/ProbePacket.h"
#include "src/ble/ReadingCalibration.h"
#include "src/watering/WaterVerdict.h"
#include "src/TemperatureCompensation.h"

// 2026-08-13: back down from 3900s (65 min). That value was sized for a 30-minute
// probe wake/advertise cadence that's since been superseded (see 2026-08-09 in
// docs/STATUS_HANDOFF.md) - probes are back on the same ~10s-measure/60s-advertise
// bench cadence 90s was originally tuned for, with immediate advertises on a big
// moisture swing making steady-state gaps typically shorter than 60s, not longer.
// 180s tolerates two fully missed 60s advertises (packet loss or a bad scan window)
// plus margin before a card actually goes stale, while still flagging a truly
// dead/dead-battery probe within a few minutes instead of over an hour.
const uint32_t DEFAULT_STALE_SECONDS = 180;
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
#include "src/cloud/CloudState.h"
// Cloud HTTP/TLS and BLE scanning intentionally stay off the render/WebServer core.
// BLE gets the higher application-task priority so a due cloud request cannot delay the
// next scan window. The ESP32 BLE host/controller tasks retain their own higher priorities.
const UBaseType_t CLOUD_SYNC_TASK_PRIORITY = 1;
const UBaseType_t BLE_SCAN_TASK_PRIORITY = 2;
// 2026-09-02: stack sizes named rather than inlined at the xTaskCreate call sites, so
// /device can report size alongside high-water and a reader can see the real margin
// instead of having to cross-reference two places. Values unchanged from what was already
// being passed - only the loopTask size below is actually new.
const uint32_t CLOUD_SYNC_TASK_STACK_BYTES = 16384;
const uint32_t BLE_SCAN_TASK_STACK_BYTES = 8192;
// Arduino's loopTask default. It runs the WebServer, display rendering, touch handling and
// WiFi maintenance, and was the only task with no stack telemetry until 2026-09-02.
// Briefly raised to 12288 that day on the theory that sensorDataJson()'s
// StaticJsonDocument<8192> sat on this stack. It does not: ArduinoJson 7 (7.4.3 here)
// allocates JsonDocument on the HEAP, and StaticJsonDocument is only a deprecated alias.
// Measurement then showed loopTask peaking at 3,608 bytes with the default 8192 already
// giving ~56% headroom, so this was reverted - task stacks come out of the same heap that is
// this receiver's real constraint. Left as a named constant so /device can report it.
const uint32_t TREEBEARD_LOOP_TASK_STACK_BYTES = 8192;
#include "src/SensorStore.h"

#include "src/HistoryStore.h"


#include "src/display/Panel.h"
#include "src/touch/TouchState.h"
#include "src/touch/TouchCalibration.h"
#if TREEBEARD_ENABLE_WIFI
WebServer* serverPtr = nullptr;
DNSServer* dnsServerPtr = nullptr;
#endif
#include "src/BootDiagnostics.h"
#if TREEBEARD_ENABLE_WIFI
#include "src/watering/SlopeLocal.h"
#endif

#include "src/LiveClock.h"
#include "src/watering/CardAnswer.h"
#include "src/ble/Beacons.h"
#include "src/ble/BenchProbes.h"
#include "src/ble/BleReceiver.h"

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

// Arduino's auto-generated prototypes are inserted before these struct definitions, so any
// function using DashboardGrid/PlantArtSlot in its signature needs a manual prototype here
// (after the struct exists) or the sketch fails with "'DashboardGrid' does not name a type".
DashboardGrid gridForCardCount(size_t count);
void restoreCardsFromCache();
void expandPlantCardInPlace(PlantArtSlot& slot);
void collapsePlantCardInPlace(PlantArtSlot& slot);
void refreshSlotMoistureBounds(PlantArtSlot& slot);
bool slotNeedsBlink(PlantArtSlot& slot);

#if TREEBEARD_ENABLE_WIFI
#define server (*serverPtr)
#define dnsServer (*dnsServerPtr)
#endif

// volatile: both written from applyCloudUiConfig() on the cloud-sync task (pinned to
// core 0) and read/cleared from loop() on the main render task (core 1) - same
// producer/consumer shape as sensorDataDirty just below, which already had volatile.
volatile bool displayDirty = true;
volatile bool sensorDataDirty = false;
uint32_t lastSensorRenderMs = 0;
volatile uint32_t staleSeconds = DEFAULT_STALE_SECONDS;
// USB-serial bench commands (see handleSerialCommand()). Serial only, so nothing on the network
// can reach them.
char serialCommandBuffer[48];
uint8_t serialCommandLength = 0;
uint32_t lastArtFrameMs = 0;
const uint16_t ART_FRAME_DEFAULT_MS = 500;
const uint32_t ART_RENDER_POLL_MS = 25;
const uint8_t ART_FRAME_STEP = 1;
#include "src/SoundController.h"

#include "src/cloud/CloudSettings.h"

#include "src/UiConfig.h"
#include "src/DeviceIdentity.h"

#include "src/wifi/WifiSettings.h"
#include "src/wifi/WifiScreens.h"

#include "src/display/DisplaySettings.h"
#include "src/display/BacklightTest.h"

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

//   flip on | flip off      local screen flip, same as the overlay / setup-screen button
//   ble-beacon <1-600>      advertise "MSV2-DISPLAY" for that many seconds
void handleSerialCommand(const char* line)
{
  if (strcmp(line, "flip on") == 0 || strcmp(line, "flip off") == 0)
  {
    setDisplayFlippedLocal(strcmp(line, "flip on") == 0);
    Serial.print("[Treebeard cmd] flipped=");
    Serial.println(displayFlipped ? "true" : "false");
    return;
  }
  if (strncmp(line, "ble-beacon", 10) == 0)
  {
    long seconds = atol(line + 10);
    if (seconds < 1 || seconds > 600)
    {
      Serial.println("[Treebeard cmd] usage: ble-beacon <1-600>");
      return;
    }
    startRssiBeacon((uint32_t)seconds);
    return;
  }
  Serial.println("[Treebeard cmd] unknown; commands: flip on | flip off | ble-beacon <1-600>");
}

void serviceSerialCommands()
{
  while (Serial.available() > 0)
  {
    int c = Serial.read();
    if (c < 0)
    {
      return;
    }
    if (c == '\r' || c == '\n')
    {
      if (serialCommandLength == 0)
      {
        continue;
      }
      serialCommandBuffer[serialCommandLength] = '\0';
      serialCommandLength = 0;
      handleSerialCommand(serialCommandBuffer);
      continue;
    }
    if (serialCommandLength < sizeof(serialCommandBuffer) - 1)
    {
      serialCommandBuffer[serialCommandLength++] = (char)c;
    }
  }
}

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

#include "src/touch/BrightnessWindow.h"
#include "src/touch/TouchInput.h"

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

// The normal redraw gate only fires when new sensor data arrives (sensorDataDirty),
// which - now that the probe only advertises every ~60s or on a big swing instead of
// every wake - would make a "blinking" low-moisture alert change color only once a
// minute rather than actually blink. This checks whether any currently-visible,
// non-stale card is low enough to need that blink, so the caller can force a much
// faster redraw cadence just while it's needed (see buildCard()'s 500ms phase
// and the render-gate call site in loop()).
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

#include "src/cloud/SnapshotJson.h"

#include "src/cloud/CloudClient.h"
#include "src/web/StatusJson.h"
#include "src/web/LocalWebServer.h"



#include "src/wifi/WifiConnection.h"

void setup()
{
  // Stops the boot watchdog on every way out of setup(), including its early error returns.
  struct BootWatchdogGuard
  {
    ~BootWatchdogGuard() { stopBootWatchdog(); }
  } bootWatchdogGuard;
  startBootWatchdog();
  Serial.begin(115200);
  delay(2000);
  Serial.println();
  esp_reset_reason_t resetReason = esp_reset_reason();
  restoreKeptClock(resetReason);
  Serial.println(TREEBEARD_BUILD_TAG);
  // Before WiFi or any TLS session exists.
  installTlsPsramAllocator();
  Serial.print("[Treebeard boot] previous checkpoint before reset: ");
  Serial.println(lastCheckpoint);
  Serial.print("[Treebeard boot] reset reason: ");
  Serial.println(resetReasonName(resetReason));

  // 2026-08-23 telemetry: snapshot the prior boot's RTC-held state before this boot's own
  // setCheckpoint()/bootLog() calls below overwrite it, so it can be persisted to LittleFS
  // (see the one-time boot record after LittleFS mounts). RTC memory survives any reset but
  // not a full power loss, which is exactly the gap that LittleFS record covers.
  char prevCheckpointMain[48];
  char prevCheckpointBle[48];
  char prevCheckpointCloud[48];
  strlcpy(prevCheckpointMain, lastCheckpoint, sizeof(prevCheckpointMain));
  strlcpy(prevCheckpointBle, lastCheckpointBle, sizeof(prevCheckpointBle));
  strlcpy(prevCheckpointCloud, lastCheckpointCloud, sizeof(prevCheckpointCloud));
  bool wasIntentionalRestart = intentionalRestartPending;
  intentionalRestartPending = false;
  bootWasCloudStallRestart = rtcCloudStallRestartMagic == CLOUD_STALL_RESTART_MAGIC;
  rtcCloudStallRestartMagic = 0;
  if (bootWasCloudStallRestart)
  {
    rtcCloudStallError[sizeof(rtcCloudStallError) - 1] = '\0';
    strlcpy(bootCloudStallError, rtcCloudStallError, sizeof(bootCloudStallError));
  }

  randomSeed(esp_random());
  historyQueueBootId = esp_random();
  if (historyQueueBootId == 0)
  {
    historyQueueBootId = 1;
  }
  restoreHistoryStagingFromRtc();
  bootLog("serial ready");

  adminUnlockUntilMs = adminClockMs() + (int64_t)ADMIN_GRACE_WINDOW_MS;
  displaySettingsFileMutex = xSemaphoreCreateMutex();

  bootLog("mounting LittleFS");
  bool littleFsMounted = mountLittleFsKeepingData();
  littleFsMountFailed = !littleFsMounted;
  if (!littleFsMounted)
  {
    bootLog("LittleFS mount failed; data kept, POST /format-storage to erase");
  }
  else
  {
    // One compact record per boot, overwritten each time (not a periodic heartbeat, which
    // would wear the flash for no benefit) - captures what the PREVIOUS boot's RTC state
    // was, so a full power loss (which clears RTC memory, unlike a plain reset) still
    // leaves one prior data point instead of none.
    StaticJsonDocument<384> bootRecord;
    bootRecord["resetReason"] = resetReasonName(resetReason);
    bootRecord["wasIntentionalRestart"] = wasIntentionalRestart;
    bootRecord["wasCloudStallRestart"] = bootWasCloudStallRestart;
    bootRecord["prevCheckpointMain"] = prevCheckpointMain;
    bootRecord["prevCheckpointBle"] = prevCheckpointBle;
    bootRecord["prevCheckpointCloud"] = prevCheckpointCloud;
    File bootRecordFile = LittleFS.open("/boot-record.json", "w");
    if (bootRecordFile)
    {
      serializeJson(bootRecord, bootRecordFile);
      bootRecordFile.close();
    }
  }
  if (littleFsMounted)
  {
    bootLog("recovering durable history outbox");
    if (!initializeHistoryJournal())
    {
      bootLog("history outbox recovery failed; using RAM ingress until retry");
    }
  }
  ensureDefaultUi();
  ensureUiMetadata();
  loadTemperatureCompensationModes();
  loadDeviceIdentity();
  loadCloudConfig();
  if (littleFsMounted)
  {
    loadAutoCalCache();
    loadTemperatureCompensationModels();
    slopeLocalBegin();
  }
  loadDisplaySettings();
  loadTouchCalibration();
  loadSoundSettings();
  loadOrientationSettings();
  bootLog("LittleFS ready");

  bootLog("initializing buzzer PWM (GPIO38)");
  buzzerReady = buzzerBegin();
  if (!buzzerReady)
  {
    bootLog("buzzer carrier/timer setup failed");
  }

#if TREEBEARD_ENABLE_DISPLAY
  bootLog("initializing backlight PWM (GPIO11)");
  if (!ledcAttach(TFT_BACKLIGHT, BACKLIGHT_PWM_FREQUENCY_HZ, BACKLIGHT_PWM_RESOLUTION_BITS))
  {
    bootLog("backlight PWM attach failed");
  }
  applyBacklightFromSettings();

  // Both SPI devices have 10K CS pull-ups on the PCB. Drive them high before
  // initializing the shared bus as an additional guard against contention.
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);
  pinMode(TOUCH_IRQ, INPUT_PULLUP);

  bootLog("initializing display");
  // Arduino_HWSPI deliberately shares one SPIClass with XPT2046_Touchscreen.
  // The ST7796S is write-only at runtime, so the shared peripheral's input is
  // routed to T_MISO/GPIO8; wired TFT_MISO/GPIO10 remains available but unused.
  busPtr = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TOUCH_MISO, &displaySpi, true);
  if (busPtr == nullptr)
  {
    bootLog("display bus allocation failed");
    return;
  }
  gfxPtr = new Arduino_ST7796(busPtr, TFT_RST, 1, false, 320, 480);
  if (gfxPtr == nullptr)
  {
    bootLog("display allocation failed");
    return;
  }
  if (!tft.begin(DISPLAY_SPI_HZ))
  {
    bootLog("display begin failed");
    return;
  }
  applyDisplayRotation(1, true);
  Serial.print("[Treebeard display] rotation=");
  Serial.print(currentRotation);
  Serial.print(displayFlipped ? " flipped" : "");
  Serial.print(" size=");
  Serial.print(tft.width());
  Serial.print("x");
  Serial.println(tft.height());
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("Treebeard booting", 8, 8, 1, TFT_WHITE, TFT_BLACK);
  {
    // A panic or watchdog here means a boot loop, which looks identical to a hang otherwise.
    char resetLine[48];
    snprintf(resetLine, sizeof(resetLine), "reset: %s", resetReasonName(resetReason));
    drawTextLeft(resetLine, 8, 40, 1, TFT_MUTED, TFT_BLACK);
  }
  bootScreenActive = true;
  bootLog("display ready");

  bootLog("initializing XPT2046 touch");
  touchReady = touchScreen.begin(displaySpi);
  touchScreen.setRotation(0); // Persisted affine calibration handles display rotation.
  Serial.print("[Treebeard touch] mode=polling cs=GPIO");
  Serial.print(TOUCH_CS);
  Serial.print(" irq=GPIO");
  Serial.print(TOUCH_IRQ);
  Serial.print(" irqIdle=");
  Serial.println(digitalRead(TOUCH_IRQ));
  if (!touchReady)
  {
    bootLog("XPT2046 touch init failed");
  }
  else
  {
    bool recalibrateHeld = false;
    if (touchScreen.touched())
    {
      uint32_t holdStart = millis();
      while (touchScreen.touched() && millis() - holdStart < 1200UL)
      {
        delay(10);
      }
      recalibrateHeld = millis() - holdStart >= 1000UL;
    }
    if (!touchCalibration.valid || recalibrateHeld)
    {
      bootLog(recalibrateHeld ? "touch held at boot; starting calibration" : "touch calibration missing; waiting for first target");
      // Calibration must remain visible even if screen-off was persisted before
      // this reboot. This preview does not alter the stored on/off setting.
      ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty(max((int)DEFAULT_BRIGHTNESS_PERCENT, (int)displaySettings.brightnessPercent)));
      runTouchCalibration(30000UL);
      applyBacklightFromSettings();
    }
    bootLog(touchCalibration.valid ? "touch ready/calibrated" : "touch ready with fallback calibration");
  }
#else
  bootLog("display disabled");
#endif

#if TREEBEARD_ENABLE_WIFI
  setupWifi();
  serverPtr = new WebServer(80);
  if (serverPtr == nullptr)
  {
    bootLog("web server allocation failed");
    return;
  }
  setupServer();
  bootLog("WiFi/server ready");
  if (xTaskCreatePinnedToCore(cloudSyncTask, "tb_cloud_sync", CLOUD_SYNC_TASK_STACK_BYTES, nullptr, CLOUD_SYNC_TASK_PRIORITY, &cloudSyncTaskHandle, 0) == pdPASS)
  {
    bootLog("cloud sync task running");
  }
  else
  {
    bootLog("cloud sync task failed");
  }
  // The receiver's own MSV4 slope rule (SlopeLocal.h): on its own low-priority task so its
  // 10-minute run never stalls the render/touch loop or the cloud task's HTTP calls.
  if (xTaskCreatePinnedToCore(slopeLocalTask, "tb_slope", SLOPE_LOCAL_TASK_STACK_BYTES, nullptr, 1, nullptr, 0) == pdPASS)
  {
    bootLog("slope rule task running");
  }
  else
  {
    bootLog("slope rule task failed");
  }
#else
  bootLog("WiFi disabled");
#endif

#if TREEBEARD_ENABLE_BLE
#if TREEBEARD_ENABLE_WIFI
  if (wifiSetupPortalActive && !wifiPortalRetryingSavedNetwork)
  {
    bootLog("BLE scanner deferred until WiFi setup is finished");
  }
  else
#endif
  {
    bootLog("initializing BLE scanner");
    BLEDevice::init("TREEBEARD-DISPLAY");
    bleScan = BLEDevice::getScan();
    bleScanCallbacks = new Msv2AdvertisedDeviceCallbacks();
    bleScan->setAdvertisedDeviceCallbacks(bleScanCallbacks, true);
    // Active since 2026-10-15, so MSV4 probes' scan responses (their raw sweeps) are requested.
    // NimBLE then holds a scannable advertiser's report until its scan response arrives, or
    // until the 30 s session ends if it never does; see Msv2AdvertisedDeviceCallbacks::onResult().
    bleScan->setActiveScan(true);
    bleScan->setInterval(120);
    bleScan->setWindow(40);
    if (xTaskCreatePinnedToCore(bleScanTask, "tb_ble_scan", BLE_SCAN_TASK_STACK_BYTES, nullptr, BLE_SCAN_TASK_PRIORITY, &bleScanTaskHandle, 0) == pdPASS)
    {
      bootLog("BLE scanner task running");
    }
    else
    {
      bootLog("BLE scanner task failed");
    }
  }
#else
  bootLog("BLE disabled");
#endif

#if TREEBEARD_ENABLE_WIFI
  Serial.print("Treebeard display runtime ready at http://");
  Serial.println(currentIpAddress());
#else
  Serial.println("Treebeard display runtime ready");
#endif
  bootLog("initial render");
  displayDirty = false;
#if TREEBEARD_ENABLE_WIFI
  if (wifiStationConnected)
  {
    renderUi();
  }
  else if (!wifiSetupPortalActive)
  {
    renderUi();
  }
  else if (!wifiSetupScreenDrawn)
  {
    renderWifiSetupScreen("Setup page ready");
  }
#else
  renderUi();
#endif
  // Once per successful boot/reset - setup() runs on every real power-cycle and every
  // ESP.restart() (WiFi retry-exhausted reboot, config-change reboot), and "the
  // receiver came alive" is still an accurate chime in each of those cases. The WiFi
  // self-heal radio-reset path (maintainWifiConnection) does not call ESP.restart() and
  // does not replay this. A cloud stall restart (serviceCloudStallRestart) is unattended and
  // can come at night, so it stays silent.
  if (!bootWasCloudStallRestart)
  {
    startupSoundPending = true;
  }
  bootLog("setup complete");
}

void loop()
{
  uint32_t now = millis();
  uint32_t freeHeapNow = ESP.getFreeHeap();
  if (freeHeapNow < minFreeHeapEverBytes)
  {
    minFreeHeapEverBytes = freeHeapNow;
  }
  recordLoopTaskStackFree();
  serviceKeptClock(now);
  serviceStartupSound(now);
  serviceBuzzer(now);
  // Takes an identify command back off air once its window closes. Unconditional and outside the
  // display guard: the command is triggered over HTTP now, so nothing about it depends on the
  // panel being present or awake. Returns immediately when no command is in flight.
  serviceBenchCommandBroadcast();
  serviceRssiBeacon();
  serviceWaterBeacon(now);
  serviceSerialCommands();

#if TREEBEARD_ENABLE_WIFI
  serviceSavedWifiRetryFromPortal(now);
  maintainWifiConnection(now);
  if (dnsServerPtr != nullptr && !wifiStationConnected)
  {
    dnsServer.processNextRequest();
  }
  server.handleClient();
  if (pendingRestartMs != 0 && (int32_t)(now - pendingRestartMs) >= 0)
  {
    Serial.println("[Treebeard wifi] restarting after WiFi config change");
    flushDeferredDisplaySettings();
    Serial.flush();
    delay(50);
    intentionalRestartPending = true;
    ESP.restart();
  }
  // Cloud bootstrap/config-pull/auto-cal-pull/snapshot-upload now run on their own task
  // (cloudSyncTask, created in setup()) instead of inline here - see that function's
  // comment for why: these are blocking HTTPClient calls that were stalling this shared
  // render/WebServer loop every time they fired, most noticeably the ~30s config pull.
#endif

#if TREEBEARD_ENABLE_DISPLAY
  handleTouchInput(now);
  // Fresh clock: handleTouchInput() may have just stamped lastDisplaySpiActivityMs past `now`.
  serviceDeferredDisplaySettingsPersist(millis());
  // Ahead of the overlay and setup-portal early returns below: those are exactly the screens
  // that otherwise never repaint.
  serviceBootRepaint(now);
  serviceBacklightFrequencyCycle(now);
  // A low-moisture card needs to actually blink (see buildCard()), which
  // needs redraws roughly every 500ms - much faster than the normal dirty-data-gated
  // cadence, since the probe's new adaptive advertising means sensorDataDirty can go a
  // full minute between updates otherwise. 2026-12-11 review: evaluated (and the water alert
  // served) ahead of the hold window's early return, which used to keep a plant that crossed
  // the line silent for as long as the window stayed open. slotNeedsBlink() reads live sensor
  // data and serviceWaterAlert() only plays a sound; nothing here draws.
  const bool blinkNeeded = anyLowMoistureCardVisible();
  serviceWaterAlert(now, blinkNeeded);
  if (brightnessOverlayOpen)
  {
    // Keep the modal stable. Sensor data remains cached and triggers its normal redraw as soon
    // as the overlay closes.
    delay(1);
    return;
  }
#if TREEBEARD_ENABLE_WIFI
  if (pendingRestartMs != 0)
  {
    displayDirty = false;
    sensorDataDirty = false;
    delay(1);
    return;
  }

  if (wifiSetupPortalActive)
  {
    displayDirty = false;
    sensorDataDirty = false;
    delay(1);
    return;
  }
#endif

  if (sensorStaleStateChanged(now))
  {
    sensorDataDirty = true;
  }
  bool detailOpen = expandedCardSlot >= 0;
  uint32_t renderIntervalMs = blinkNeeded ? 500 : SENSOR_RENDER_INTERVAL_MS;
  // touchAcquisitionPending gates all three periodic display writers below - see its own
  // comment. A gesture in the middle of acquiring its one coordinate read needs a genuinely
  // quiet bus, so these just wait their turn for a few ms rather than racing the touch read.
  if (!touchAcquisitionPending && (sensorDataDirty || blinkNeeded || detailOpen) && now - lastSensorRenderMs >= renderIntervalMs)
  {
    bool realDataChanged = sensorDataDirty;
    sensorDataDirty = false;
    lastSensorRenderMs = now;
    if (artSlotCount > 0)
    {
      renderDashboardDataOnly(!realDataChanged);
      // Re-read the clock - `now` is loop()'s top-of-iteration snapshot, taken before this
      // blocking call ran. Stamping with it instead of the actual completion time understates
      // how recently the display bus was active and can let handleTouchInput() spend its touch
      // SPI read while a slow render is still finishing on the wire.
      lastDisplaySpiActivityMs = millis();
    }
    else
    {
      displayDirty = true;
    }
  }

  if (!touchAcquisitionPending && now - lastArtFrameMs >= ART_RENDER_POLL_MS)
  {
    lastArtFrameMs = now;
    if (!displayDirty && renderAnimatedPlantArt())
    {
      // See the comment on the renderDashboardDataOnly() stamp above - same stale-`now` risk.
      lastDisplaySpiActivityMs = millis();
    }
  }

  if (!touchAcquisitionPending && displayDirty)
  {
    displayDirty = false;
    setCheckpoint("loop: render start");
    renderUi();
    // See the comment on the renderDashboardDataOnly() stamp above - same stale-`now` risk,
    // and renderUi() is the slowest of the three (full JSON reparse + full-screen rebuild).
    lastDisplaySpiActivityMs = millis();
    setCheckpoint("loop: render done");
  }
#endif

  delay(1);
}

#endif

// --- 2026-09-02 loopTask stack instrumentation -------------------------------------------
// Deliberately at the END of this file. Both definitions below (SET_LOOP_TASK_STACK_SIZE
// expands to a function definition too) were first placed up beside the task constants,
// which broke the build: the Arduino .ino preprocessor inserts every auto-generated
// prototype immediately before the file's FIRST function definition, so putting one above
// a struct pushes prototypes that name the struct above it ("does not name a type"). Keep
// new file-scope function definitions below the existing ones.

SET_LOOP_TASK_STACK_SIZE(TREEBEARD_LOOP_TASK_STACK_BYTES);
