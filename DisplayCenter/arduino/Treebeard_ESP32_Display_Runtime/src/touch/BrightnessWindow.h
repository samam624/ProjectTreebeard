// The window a long press opens: brightness, screen off, mute and flip.
#pragma once

// The brightness hold window's geometry, shared by its paint and its touch hit-tests (see
// brightnessOverlayLayout()).
struct BrightnessOverlayLayout
{
  int panelX, panelY, panelW, panelH;
  int stepY, stepW, stepH, minusX, plusX;
  int levelX, levelW, meterY;
  int flipX, flipY, flipW, flipH;
  int buttonY, buttonW, buttonH, screenX, soundX, closeX;
};

// 2026-12-11 (maintainer): the brightness slider was hard to drag on this resistive panel, so
// the hold window now steps brightness with two large - and + buttons instead. The value and a
// 10-segment level bar sit between them; the percentage used to share the top-right corner with
// the Flip button and was drawn over it. One layout function (brightnessOverlayLayout())
// feeds both the paint and the touch hit-tests, so the two cannot drift.
BrightnessOverlayLayout brightnessOverlayLayout()
{
  BrightnessOverlayLayout l;
  l.panelX = 34;
  l.panelY = 54;
  l.panelW = tft.width() - l.panelX * 2;
  l.panelH = tft.height() - l.panelY - 24;
  l.stepY = l.panelY + 72;
  l.stepW = 76;
  l.stepH = 60;
  l.minusX = l.panelX + 16;
  l.plusX = l.panelX + l.panelW - 16 - l.stepW;
  l.levelX = l.minusX + l.stepW + 14;
  l.levelW = l.plusX - 14 - l.levelX;
  l.meterY = l.stepY + 40;
  l.flipW = 88;
  l.flipH = 30;
  l.flipX = l.panelX + l.panelW - 16 - l.flipW;
  l.flipY = l.panelY + 10;
  l.buttonY = l.panelY + l.panelH - 50;
  // Three equal buttons across the bottom, evenly spaced between the panel's 16 px margins.
  l.buttonW = 116;
  l.buttonH = 34;
  const int buttonGap = (l.panelW - 32 - 3 * l.buttonW) / 2;
  l.screenX = l.panelX + 16;
  l.soundX = l.screenX + l.buttonW + buttonGap;
  l.closeX = l.soundX + l.buttonW + buttonGap;
  return l;
}

const uint8_t BRIGHTNESS_STEPS[] = { 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100 };

// The next step below (down) or above (up) the current value. A value set between steps from the
// phone app moves to the neighbouring step; at either end it stays where it is.
uint8_t steppedBrightness(uint8_t current, bool up)
{
  const size_t count = sizeof(BRIGHTNESS_STEPS) / sizeof(BRIGHTNESS_STEPS[0]);
  if (up)
  {
    for (size_t i = 0; i < count; i++)
      if (BRIGHTNESS_STEPS[i] > current) return BRIGHTNESS_STEPS[i];
    return current;
  }
  for (size_t i = count; i-- > 0;)
    if (BRIGHTNESS_STEPS[i] < current) return BRIGHTNESS_STEPS[i];
  return current;
}

// Redraws only the value text and the level bar - not the buttons or the rest of the modal.
// drawBrightnessOverlay() calls it once for the first paint and handleTouchInput() calls it after
// each - / + step (see pressActionPending and the display-surgical-redraw skill).
void drawBrightnessLevelRow(uint8_t brightness, bool screenOn)
{
  const BrightnessOverlayLayout l = brightnessOverlayLayout();
  const uint16_t litColor = screenOn ? TFT_ACCENT : TFT_MUTED;

  char value[8];
  snprintf(value, sizeof(value), "%u%%", brightness);
  // Fixed-width clear for the widest value ("100%") so a narrower one never leaves a digit behind.
  const int valueMaxWidth = textPixelWidth("100%", 3);
  const int centerX = l.levelX + l.levelW / 2;
  tft.fillRect(centerX - valueMaxWidth / 2 - 2, l.stepY + 4, valueMaxWidth + 4, 24, TFT_SURFACE);
  drawTextCenter(value, centerX, l.stepY + 4, 3, litColor, TFT_SURFACE);

  const int gap = 4;
  const int segW = (l.levelW - gap * 9) / 10;
  const int meterW = segW * 10 + gap * 9;
  const int meterX = l.levelX + (l.levelW - meterW) / 2;
  const int lit = brightness == 0 ? 0 : max(1, ((int)brightness + 5) / 10);
  for (int i = 0; i < 10; i++)
  {
    tft.fillRoundRect(meterX + i * (segW + gap), l.meterY, segW, 14, 3, i < lit ? litColor : TFT_SURFACE_2);
  }
}

// Redraws only the "Screen on/off" button - not the rest of the modal. drawBrightnessOverlay()
// calls this once for the initial paint, handleTouchInput()'s screen-button release handler calls
// it after toggling instead of repainting the whole panel.
void drawBrightnessScreenButtonRow(bool screenOn)
{
  const BrightnessOverlayLayout l = brightnessOverlayLayout();
  // Button text is size 1 (8px glyph height) in a 34px-tall button, so the vertical offset
  // that centers it is (34 - 8) / 2 = 13.
  tft.fillRoundRect(l.screenX, l.buttonY, l.buttonW, l.buttonH, 6, screenOn ? TFT_WARNING : TFT_ACCENT);
  drawTextCenter(screenOn ? "Screen off" : "Screen on", l.screenX + l.buttonW / 2, l.buttonY + 13, 1, TFT_BLACK, screenOn ? TFT_WARNING : TFT_ACCENT);
}

// Redraws only the "Sound on/off" button - see drawBrightnessScreenButtonRow()'s comment,
// same split for the same reason.
void drawBrightnessSoundButtonRow(bool soundOn)
{
  const BrightnessOverlayLayout l = brightnessOverlayLayout();
  // Same tap-target-describes-action convention as the screen button (the label names what
  // tapping it will do).
  tft.fillRoundRect(l.soundX, l.buttonY, l.buttonW, l.buttonH, 6, soundOn ? TFT_WARNING : TFT_ACCENT);
  drawTextCenter(soundOn ? "Sound off" : "Sound on", l.soundX + l.buttonW / 2, l.buttonY + 13, 1, TFT_BLACK, soundOn ? TFT_WARNING : TFT_ACCENT);
}

void drawBrightnessStepButton(int x, int y, int w, int h, const char* symbol)
{
  tft.fillRoundRect(x, y, w, h, 8, TFT_SURFACE_2);
  // Size 4 glyphs are 24 x 28 px of ink in a 32 px cell; centre the ink, not the cell.
  drawTextCenter(symbol, x + w / 2, y + (h - 28) / 2, 4, TFT_WHITE, TFT_SURFACE_2);
}

void drawBrightnessOverlay()
{
  uint8_t brightness;
  bool screenOn;
  portENTER_CRITICAL(&displaySettingsMux);
  brightness = displaySettings.brightnessPercent;
  screenOn = displaySettings.screenOn;
  portEXIT_CRITICAL(&displaySettingsMux);

  const BrightnessOverlayLayout l = brightnessOverlayLayout();
  tft.fillRoundRect(l.panelX, l.panelY, l.panelW, l.panelH, 10, TFT_SURFACE);
  tft.drawRoundRect(l.panelX, l.panelY, l.panelW, l.panelH, 10, TFT_SURFACE_2);
  drawTextLeft("Brightness", l.panelX + 16, l.panelY + 18, 2, TFT_WHITE, TFT_SURFACE);
  // Its label never changes (a flip is obvious on its own), so it has no data-only redraw.
  tft.fillRoundRect(l.flipX, l.flipY, l.flipW, l.flipH, 6, TFT_SURFACE_2);
  drawTextCenter("Flip screen", l.flipX + l.flipW / 2, l.flipY + 11, 1, TFT_WHITE, TFT_SURFACE_2);

  drawBrightnessStepButton(l.minusX, l.stepY, l.stepW, l.stepH, "-");
  drawBrightnessStepButton(l.plusX, l.stepY, l.stepW, l.stepH, "+");
  drawBrightnessLevelRow(brightness, screenOn);

  drawBrightnessScreenButtonRow(screenOn);
  drawBrightnessSoundButtonRow(soundEnabled);
  tft.fillRoundRect(l.closeX, l.buttonY, l.buttonW, l.buttonH, 6, TFT_SURFACE_2);
  drawTextCenter("Close", l.closeX + l.buttonW / 2, l.buttonY + 13, 1, TFT_WHITE, TFT_SURFACE_2);
}
