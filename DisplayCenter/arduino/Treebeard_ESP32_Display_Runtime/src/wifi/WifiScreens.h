// What the panel shows while there is no dashboard: joining, first setup, saved, trying again.
#pragma once

bool wifiSetupScreenDrawn = false;

// The reason line of the WiFi setup screen currently shown, so an orientation change made
// while the setup portal is up can repaint that same screen the right way up.
const char* wifiSetupScreenReason = nullptr;

// The WiFi setup screen's "Flip screen" button. One definition for both the draw in
// renderWifiSetupScreen() and the hit-test in handleTouchInput(), so they cannot drift apart.
// Bottom-right of whichever way up the screen currently is.
void setupFlipButtonRect(int& x, int& y, int& w, int& h)
{
  w = 96;
  h = 30;
  x = tft.width() - 16 - w;
  y = tft.height() - 8 - h;
}

void drawSetupStep(int y, const char* number, const char* text, uint16_t textColor, uint16_t mutedColor, uint16_t backgroundColor)
{
  tft.fillRoundRect(16, y - 2, 22, 22, 11, mutedColor);
  drawTextCenter(number, 27, y + 4, 1, backgroundColor, mutedColor);
  drawTextLeft(text, 48, y + 3, 1, textColor, backgroundColor);
}

void renderWifiConnectingScreen(const char* ssid, const char* source)
{
#if !TREEBEARD_ENABLE_DISPLAY
  (void)ssid;
  (void)source;
  return;
#else
  applyDisplayRotation(1, true);
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("Display Center", 16, 16, 2, TFT_WHITE, TFT_BLACK);
  drawTextLeft("Connecting to home WiFi...", 16, 48, 1, TFT_ACCENT, TFT_BLACK);
  drawTextLeft("Network", 16, 84, 1, TFT_MUTED, TFT_BLACK);
  drawTextLeft(ssid == nullptr || ssid[0] == '\0' ? "(none)" : ssid, 92, 84, 1, TFT_WHITE, TFT_BLACK);
  drawTextLeft("Source", 16, 106, 1, TFT_MUTED, TFT_BLACK);
  drawTextLeft(source == nullptr ? "saved setup" : source, 92, 106, 1, TFT_WHITE, TFT_BLACK);
  drawTextLeft("If this takes too long, setup help will appear here.", 16, 146, 1, TFT_MUTED, TFT_BLACK);
#endif
}

void renderWifiSetupScreen(const char* reason)
{
#if !TREEBEARD_ENABLE_DISPLAY
  (void)reason;
  return;
#else
  artSlotCount = 0;
  sensorDataDirty = false;
  displayDirty = false;
  wifiSetupScreenDrawn = true;
  wifiSetupScreenReason = reason;
  applyDisplayRotation(1, true);
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("WiFi Setup", 16, 14, 2, TFT_WHITE, TFT_BLACK);
  drawTextLeft(reason == nullptr || reason[0] == '\0' ? "Ready for first-time setup" : reason, 16, 43, 1, TFT_WARNING, TFT_BLACK);

  drawSetupStep(78, "1", "On your phone, open WiFi settings.", TFT_WHITE, TFT_ACCENT, TFT_BLACK);
  drawSetupStep(110, "2", "Join network: Display-Center", TFT_WHITE, TFT_ACCENT, TFT_BLACK);
  drawSetupStep(142, "3", "No password needed", TFT_WHITE, TFT_ACCENT, TFT_BLACK);
  drawSetupStep(174, "4", "Choose home WiFi or local-only mode.", TFT_WHITE, TFT_ACCENT, TFT_BLACK);

  drawTextLeft("If no page appears, open Safari/Chrome and type:", 16, 216, 1, TFT_MUTED, TFT_BLACK);
  drawTextLeft("192.168.4.1", 16, 238, 2, TFT_ACCENT, TFT_BLACK);
  drawTextLeft("Then tap Setup > Receiver WiFi.", 16, 268, 1, TFT_WHITE, TFT_BLACK);

  // Setup is the first screen a new enclosure shows, and the dashboard's long-press overlay is
  // not reachable from here, so the flip has to be too.
  int flipX, flipY, flipW, flipH;
  setupFlipButtonRect(flipX, flipY, flipW, flipH);
  tft.fillRoundRect(flipX, flipY, flipW, flipH, 6, TFT_SURFACE_2);
  drawTextCenter("Flip screen", flipX + flipW / 2, flipY + 11, 1, TFT_WHITE, TFT_SURFACE_2);
#endif
}

void renderWifiSavedScreen()
{
#if !TREEBEARD_ENABLE_DISPLAY
  return;
#else
  artSlotCount = 0;
  sensorDataDirty = false;
  displayDirty = false;
  applyDisplayRotation(1, true);
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("Settings Saved", 16, 16, 2, TFT_ACCENT, TFT_BLACK);
  drawTextLeft("The receiver is restarting now.", 16, 54, 1, TFT_WHITE, TFT_BLACK);
  drawTextLeft("After restart, this screen will show your plant dashboard.", 16, 86, 1, TFT_MUTED, TFT_BLACK);
#endif
}

void renderWifiRetryScreen(const char* ssid, uint8_t attempt, uint8_t maxAttempts)
{
#if !TREEBEARD_ENABLE_DISPLAY
  (void)ssid;
  (void)attempt;
  (void)maxAttempts;
  return;
#else
  applyDisplayRotation(1, true);
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("WiFi Retry", 16, 16, 2, TFT_WARNING, TFT_BLACK);
  drawTextLeft("Could not reach your home WiFi yet.", 16, 54, 1, TFT_WHITE, TFT_BLACK);
  drawTextLeft("Network", 16, 88, 1, TFT_MUTED, TFT_BLACK);
  drawTextLeft(ssid == nullptr || ssid[0] == '\0' ? "(saved network)" : ssid, 92, 88, 1, TFT_WHITE, TFT_BLACK);
  char retryText[32];
  snprintf(retryText, sizeof(retryText), "Retry %u of %u", attempt, maxAttempts);
  drawTextLeft(retryText, 16, 122, 1, TFT_ACCENT, TFT_BLACK);
  drawTextLeft("Restarting and trying again...", 16, 154, 1, TFT_MUTED, TFT_BLACK);
#endif
}
