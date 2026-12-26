// The panel itself: its pins, colors, which way up it is, and drawing text. The touch chip shares its wires.
#pragma once

#if TREEBEARD_ENABLE_DISPLAY
const int TFT_SCK = 12;
const int TFT_MOSI = 13;
const int TOUCH_IRQ = 7;
const int TOUCH_MISO = 8;
const int TOUCH_CS = 9;
const int TFT_MISO = 10; // Wired for optional ST7796S reads; runtime SPI input uses TOUCH_MISO.
const int TFT_BACKLIGHT = 11;
const int TFT_DC = 14;
const int TFT_RST = 15;
const int TFT_CS = 16;

// Arduino_GFX defaults an ESP32 SPI bus to 40MHz. That was fine when the ST7796S was the
// only device on the bus; now XPT2046 is electrically tapped onto the same SCK/MOSI traces
// (deselected via TOUCH_CS between reads, but still an extra chip's input capacitance on
// the line). Dropped 40MHz -> 20MHz -> 10MHz; neither step fixed the reported animation-art
// corruption (stray colored pixels, "two frames superimposed" look), which is evidence
// against a purely clock-speed-driven signal integrity cause. Left at 10MHz since it's still
// a reasonable margin and isn't implicated as having made anything worse. See
// docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md for the full investigation - this bug
// is UNRESOLVED, do not assume this constant is the fix.
const uint32_t DISPLAY_SPI_HZ = 10000000;

uint16_t color565(uint8_t r, uint8_t g, uint8_t b)
{
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Every full-screen state (WiFi setup/calibration/error screens) and the touch overlay
// draw against this fixed palette instead of the ui.json theme, since it renders before
// - or on top of - ui.json is loaded. Values are the exact web dashboard tokens
// (web/plant-dashboard/index.html :root) so the physical display never looks like a
// different app from the PWA and the themed plant cards in renderUi().
const uint16_t TFT_BLACK = color565(0x0E, 0x14, 0x1B);    // --bg
const uint16_t TFT_SURFACE = color565(0x17, 0x21, 0x2B);  // --panel
const uint16_t TFT_SURFACE_2 = color565(0x1D, 0x2A, 0x35); // --panel-2, nested controls
const uint16_t TFT_MUTED = color565(0x8F, 0xA3, 0xAD);    // --muted
const uint16_t TFT_WHITE = color565(0xF5, 0xF7, 0xFA);    // --ink
const uint16_t TFT_DANGER = color565(0xFF, 0x5A, 0x5F);   // --danger
const uint16_t TFT_ACCENT = color565(0x20, 0xC9, 0x97);   // --accent
const uint16_t TFT_WARNING = color565(0xFF, 0xB0, 0x20);  // --warn

Arduino_DataBus* busPtr = nullptr;
Arduino_GFX* gfxPtr = nullptr;
SPIClass displaySpi(FSPI);
// Poll pressure over SPI instead of allowing the library to gate all reads behind T_IRQ.
// This board exposes T_IRQ for diagnostics, but a missed/floating IRQ edge otherwise leaves
// XPT2046_Touchscreen's isrWake false forever and makes every later touch look absent.
XPT2046_Touchscreen touchScreen(TOUCH_CS);
#endif

#if TREEBEARD_ENABLE_DISPLAY
#define tft (*gfxPtr)
// gfxPtr's declared type is the base Arduino_GFX, which doesn't expose writeAddrWindow()/
// writePixels() (those are added by the Arduino_TFT subclass); gfxPtr is always actually
// constructed as an Arduino_ST7796, which derives from Arduino_TFT, so this cast is safe.
#define tftBus (*static_cast<Arduino_TFT*>(gfxPtr))
#endif

// currentRotation is the PHYSICAL rotation last set on the panel; mapRawTouchToScreen() keys on
// it. logicalRotation is what the layout asked for (ui.json "rotation", forced landscape).
// They differ by 180 degrees when displayFlipped is set - a per-device mounting choice (the
// build-two enclosure holds the panel upside down relative to the board), kept local like the
// sound mute and never part of the cloud-synced ui.json, which is shared between receivers.
uint8_t currentRotation = 1;
uint8_t logicalRotation = 1;
bool displayFlipped = false;

// True only while the plain "Treebeard booting" screen is up. bootLog() mirrors each boot step onto
// it, so a receiver that stops there says on its own face which step it stopped at - a unit
// on a wall charger has no serial to ask. Every full-screen paint starts with
// applyDisplayRotation(), which clears this.
bool bootScreenActive = false;

uint16_t parseColor(const char* value, uint16_t fallback)
{
  if (value == nullptr || value[0] != '#')
  {
    return fallback;
  }

  char* end = nullptr;
  uint32_t rgb = strtoul(value + 1, &end, 16);
  if (end == value + 1)
  {
    return fallback;
  }

  uint8_t r = (rgb >> 16) & 0xFF;
  uint8_t g = (rgb >> 8) & 0xFF;
  uint8_t b = rgb & 0xFF;
  return color565(r, g, b);
}

int clampInt(int value, int low, int high)
{
  if (value < low)
  {
    return low;
  }
  if (value > high)
  {
    return high;
  }
  return value;
}

// Screen flip is local receiver config for the same reason the sound mute is: it describes how
// THIS board is mounted, so it is never written into the cloud-synced ui.json "rotation", which
// is shared configuration and would flip every other receiver too.
void persistOrientationSettings()
{
  StaticJsonDocument<64> doc;
  doc["flipped"] = displayFlipped;
  writeJsonFileAtomically(ORIENTATION_SETTINGS_PATH, doc);
}

void loadOrientationSettings()
{
  displayFlipped = false;
  if (!LittleFS.exists(ORIENTATION_SETTINGS_PATH))
  {
    return;
  }
  File file = LittleFS.open(ORIENTATION_SETTINGS_PATH, "r");
  if (!file)
  {
    return;
  }
  StaticJsonDocument<64> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (!error)
  {
    displayFlipped = doc["flipped"] | false;
  }
}

// Logical rotation -> physical panel rotation. XOR 2 is the 180-degree partner (0<->2, 1<->3),
// which keeps the same width/height, so landscape stays landscape.
uint8_t physicalRotationFor(uint8_t logical)
{
  return displayFlipped ? (uint8_t)(logical ^ 2) : logical;
}

void applyDisplayRotation(uint8_t requestedRotation, bool forceLandscape)
{
  // Every full-screen paint calls this first, so the boot screen is about to be replaced.
  bootScreenActive = false;
  requestedRotation = (uint8_t)clampInt(requestedRotation, 0, 3);
  logicalRotation = requestedRotation;
  currentRotation = physicalRotationFor(requestedRotation);
  tft.setRotation(currentRotation);

  if (forceLandscape && tft.width() < tft.height())
  {
    const uint8_t rotations[] = { 1, 3, 0, 2 };
    for (uint8_t i = 0; i < sizeof(rotations); i++)
    {
      tft.setRotation(physicalRotationFor(rotations[i]));
      if (tft.width() > tft.height())
      {
        logicalRotation = rotations[i];
        currentRotation = physicalRotationFor(rotations[i]);
        return;
      }
    }

    tft.setRotation(currentRotation);
  }
}

int textPixelWidth(const char* text, uint8_t size)
{
  if (text == nullptr)
  {
    return 0;
  }
  return (int)strlen(text) * 6 * size;
}

void drawTextLeft(const char* text, int x, int y, uint8_t size, uint16_t color, uint16_t backgroundColor)
{
  tft.setTextSize(size);
  tft.setTextColor(color, backgroundColor);
  tft.setCursor(x, y);
  tft.print(text == nullptr ? "" : text);
}

void drawTextRight(const char* text, int rightX, int y, uint8_t size, uint16_t color, uint16_t backgroundColor)
{
  drawTextLeft(text, rightX - textPixelWidth(text, size), y, size, color, backgroundColor);
}

void drawTextCenter(const char* text, int centerX, int y, uint8_t size, uint16_t color, uint16_t backgroundColor)
{
  drawTextLeft(text, centerX - textPixelWidth(text, size) / 2, y, size, color, backgroundColor);
}
