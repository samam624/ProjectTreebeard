// Turning a raw touch into a place on the screen, and the three-target calibration that makes it possible.
#pragma once

// Three raw XPT2046 points define an affine transform into the current 480x320
// display coordinate space. This handles swapped and inverted panel axes without
// baking a particular module's resistor tolerances into firmware.
struct TouchCalibration
{
  bool valid = false;
  int16_t topLeftX = 300;
  int16_t topLeftY = 300;
  int16_t topRightX = 3800;
  int16_t topRightY = 300;
  int16_t bottomLeftX = 300;
  int16_t bottomLeftY = 3800;
};

TouchCalibration touchCalibration;
bool touchReady = false;

bool loadTouchCalibration()
{
  if (!LittleFS.exists(TOUCH_CALIBRATION_PATH))
  {
    touchCalibration.valid = false;
    return false;
  }

  File file = LittleFS.open(TOUCH_CALIBRATION_PATH, "r");
  if (!file)
  {
    return false;
  }
  StaticJsonDocument<384> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error || (doc["schema"] | 0) != 1)
  {
    touchCalibration.valid = false;
    return false;
  }

  touchCalibration.topLeftX = doc["topLeft"]["x"] | 300;
  touchCalibration.topLeftY = doc["topLeft"]["y"] | 300;
  touchCalibration.topRightX = doc["topRight"]["x"] | 3800;
  touchCalibration.topRightY = doc["topRight"]["y"] | 300;
  touchCalibration.bottomLeftX = doc["bottomLeft"]["x"] | 300;
  touchCalibration.bottomLeftY = doc["bottomLeft"]["y"] | 3800;
  int32_t determinant =
    (int32_t)(touchCalibration.topRightX - touchCalibration.topLeftX) *
      (touchCalibration.bottomLeftY - touchCalibration.topLeftY) -
    (int32_t)(touchCalibration.topRightY - touchCalibration.topLeftY) *
      (touchCalibration.bottomLeftX - touchCalibration.topLeftX);
  touchCalibration.valid = abs(determinant) > 100000;
  return touchCalibration.valid;
}

bool persistTouchCalibration()
{
  StaticJsonDocument<384> doc;
  doc["schema"] = 1;
  JsonObject topLeft = doc.createNestedObject("topLeft");
  topLeft["x"] = touchCalibration.topLeftX;
  topLeft["y"] = touchCalibration.topLeftY;
  JsonObject topRight = doc.createNestedObject("topRight");
  topRight["x"] = touchCalibration.topRightX;
  topRight["y"] = touchCalibration.topRightY;
  JsonObject bottomLeft = doc.createNestedObject("bottomLeft");
  bottomLeft["x"] = touchCalibration.bottomLeftX;
  bottomLeft["y"] = touchCalibration.bottomLeftY;

  return writeJsonFileAtomically(TOUCH_CALIBRATION_PATH, doc);
}

bool mapRawTouchToScreen(int16_t rawX, int16_t rawY, int16_t& screenX, int16_t& screenY)
{
  int64_t basisXX = touchCalibration.topRightX - touchCalibration.topLeftX;
  int64_t basisXY = touchCalibration.topRightY - touchCalibration.topLeftY;
  int64_t basisYX = touchCalibration.bottomLeftX - touchCalibration.topLeftX;
  int64_t basisYY = touchCalibration.bottomLeftY - touchCalibration.topLeftY;
  int64_t determinant = basisXX * basisYY - basisXY * basisYX;
  if (llabs(determinant) < 100000)
  {
    return false;
  }

  int64_t offsetX = rawX - touchCalibration.topLeftX;
  int64_t offsetY = rawY - touchCalibration.topLeftY;
  int64_t normalizedX = offsetX * basisYY - offsetY * basisYX;
  int64_t normalizedY = basisXX * offsetY - basisXY * offsetX;
  const int baseWidth = 480;
  const int baseHeight = 320;
  const int spanX = baseWidth - TOUCH_TARGET_MARGIN * 2;
  const int spanY = baseHeight - TOUCH_TARGET_MARGIN * 2;
  int baseX = TOUCH_TARGET_MARGIN + (int)(normalizedX * spanX / determinant);
  int baseY = TOUCH_TARGET_MARGIN + (int)(normalizedY * spanY / determinant);
  baseX = clampInt(baseX, 0, baseWidth - 1);
  baseY = clampInt(baseY, 0, baseHeight - 1);

  // Calibration is collected in display rotation 1. Convert those calibrated
  // landscape coordinates if a later ui.json selects another rotation.
  switch (currentRotation)
  {
    case 0:
      screenX = baseY;
      screenY = baseWidth - 1 - baseX;
      break;
    case 2:
      screenX = baseHeight - 1 - baseY;
      screenY = baseX;
      break;
    case 3:
      screenX = baseWidth - 1 - baseX;
      screenY = baseHeight - 1 - baseY;
      break;
    case 1:
    default:
      screenX = baseX;
      screenY = baseY;
      break;
  }
  screenX = clampInt(screenX, 0, tft.width() - 1);
  screenY = clampInt(screenY, 0, tft.height() - 1);
  return true;
}

void drawCalibrationTarget(int x, int y, uint16_t color)
{
  // A one-pixel green target was too easy to miss against the bezel at the corner.
  // Use a large bullseye and thick crosshair that remains obvious on the 4-inch panel.
  tft.fillCircle(x, y, 19, TFT_WHITE);
  tft.fillCircle(x, y, 13, color);
  tft.fillCircle(x, y, 5, TFT_BLACK);
  for (int offset = -1; offset <= 1; offset++)
  {
    tft.drawFastHLine(x - 25, y + offset, 51, TFT_WHITE);
    tft.drawFastVLine(x + offset, y - 25, 51, TFT_WHITE);
  }
}

bool captureCalibrationPoint(int targetX, int targetY, int16_t& rawX, int16_t& rawY, uint32_t timeoutMs)
{
  uint32_t releaseStart = millis();
  bool stillPressed = touchScreen.touched();
  while (stillPressed && millis() - releaseStart < 3000UL)
  {
    stillPressed = touchScreen.touched();
    delay(10);
  }
  if (stillPressed)
  {
    Serial.print("[Treebeard touch] input stuck pressed before target irq=");
    Serial.println(digitalRead(TOUCH_IRQ));
    tft.fillScreen(TFT_BLACK);
    drawTextCenter("Release the screen", tft.width() / 2, tft.height() / 2, 2, TFT_WARNING, TFT_BLACK);
    return false;
  }

  tft.fillScreen(TFT_BLACK);
  drawTextCenter("Tap the red target, then release", tft.width() / 2, 10, 2, TFT_WHITE, TFT_BLACK);
  // Complete more than one display transaction, then allow the panel to settle before the
  // input timeout starts. On the ST7796S module the first target was only becoming visible
  // when the later timeout message caused another display transaction.
  drawCalibrationTarget(targetX, targetY, TFT_DANGER);
  delay(40);
  drawCalibrationTarget(targetX, targetY, TFT_DANGER);
  tft.drawPixel(tft.width() - 1, tft.height() - 1, TFT_BLACK);
  delay(350);
  Serial.print("[Treebeard touch] waiting target x=");
  Serial.print(targetX);
  Serial.print(" y=");
  Serial.print(targetY);
  Serial.print(" irq=");
  Serial.println(digitalRead(TOUCH_IRQ));
  uint32_t waitStart = millis();
  while (!touchScreen.touched())
  {
    if (millis() - waitStart >= timeoutMs)
    {
      TS_Point timeoutPoint = touchScreen.getPoint();
      Serial.print("[Treebeard touch] target timeout irq=");
      Serial.print(digitalRead(TOUCH_IRQ));
      Serial.print(" rawX=");
      Serial.print(timeoutPoint.x);
      Serial.print(" rawY=");
      Serial.print(timeoutPoint.y);
      Serial.print(" pressure=");
      Serial.println(timeoutPoint.z);
      tft.fillScreen(TFT_BLACK);
      drawTextCenter("No touch detected", tft.width() / 2, tft.height() / 2 - 12, 2, TFT_WARNING, TFT_BLACK);
      drawTextCenter("Restart to try again", tft.width() / 2, tft.height() / 2 + 18, 1, TFT_WHITE, TFT_BLACK);
      return false;
    }
    delay(5);
  }

  delay(25);
  int32_t sumX = 0;
  int32_t sumY = 0;
  uint8_t samples = 0;
  while (touchScreen.touched() && samples < 16)
  {
    TS_Point point = touchScreen.getPoint();
    if (point.z > 0)
    {
      sumX += point.x;
      sumY += point.y;
      samples++;
    }
    delay(8);
  }
  if (samples < 4)
  {
    Serial.print("[Treebeard touch] insufficient pressure samples=");
    Serial.print(samples);
    Serial.print(" irq=");
    Serial.println(digitalRead(TOUCH_IRQ));
    tft.fillScreen(TFT_BLACK);
    drawTextCenter("Touch was too brief", tft.width() / 2, tft.height() / 2, 2, TFT_WARNING, TFT_BLACK);
    return false;
  }

  rawX = (int16_t)(sumX / samples);
  rawY = (int16_t)(sumY / samples);
  Serial.print("[Treebeard touch] captured rawX=");
  Serial.print(rawX);
  Serial.print(" rawY=");
  Serial.print(rawY);
  Serial.print(" samples=");
  Serial.println(samples);
  tft.fillScreen(TFT_BLACK);
  drawTextCenter("Lift your finger", tft.width() / 2, tft.height() / 2 - 12, 2, TFT_WHITE, TFT_BLACK);
  drawTextCenter("Next target appears after release", tft.width() / 2, tft.height() / 2 + 18, 1, TFT_MUTED, TFT_BLACK);
  releaseStart = millis();
  while (touchScreen.touched() && millis() - releaseStart < 15000UL)
  {
    delay(5);
  }
  if (touchScreen.touched())
  {
    Serial.print("[Treebeard touch] input stuck pressed after target irq=");
    Serial.println(digitalRead(TOUCH_IRQ));
    return false;
  }
  delay(80);
  return true;
}

bool runTouchCalibration(uint32_t firstPointTimeoutMs)
{
  touchScreen.setRotation(0);
  applyDisplayRotation(1, true);
  tft.fillScreen(TFT_BLACK);
  drawTextCenter("Touch calibration", tft.width() / 2, tft.height() / 2 - 18, 2, TFT_WHITE, TFT_BLACK);
  drawTextCenter("Press each crosshair, then release", tft.width() / 2, tft.height() / 2 + 12, 1, TFT_MUTED, TFT_BLACK);

  // The stored calibration is always in the physical rotation-1 frame (mapRawTouchToScreen()
  // converts from there). When the screen is flipped the panel is in physical rotation 3, so
  // the rotation-1 corner a slot needs sits at the diagonally opposite screen position. Place
  // each target there, so the raw reading lands in the slot it belongs to and an existing
  // calibration stays valid across a flip in either direction.
  const int lastX = tft.width() - 1;
  const int lastY = tft.height() - 1;
  const bool rotated = currentRotation == 3;
  const int m = TOUCH_TARGET_MARGIN;
  const int tlSX = rotated ? lastX - m : m;
  const int tlSY = rotated ? lastY - m : m;
  const int trSX = rotated ? m : lastX - m;
  const int trSY = rotated ? lastY - m : m;
  const int blSX = rotated ? lastX - m : m;
  const int blSY = rotated ? m : lastY - m;
  const int brSX = rotated ? m : lastX - m;
  const int brSY = rotated ? m : lastY - m;

  int16_t tlX, tlY, trX, trY, blX, blY, brX, brY;
  if (!captureCalibrationPoint(tlSX, tlSY, tlX, tlY, firstPointTimeoutMs) ||
      !captureCalibrationPoint(trSX, trSY, trX, trY, 20000UL) ||
      !captureCalibrationPoint(blSX, blSY, blX, blY, 20000UL) ||
      !captureCalibrationPoint(brSX, brSY, brX, brY, 20000UL))
  {
    delay(1200);
    return false;
  }

  TouchCalibration candidate;
  candidate.topLeftX = tlX;
  candidate.topLeftY = tlY;
  candidate.topRightX = trX;
  candidate.topRightY = trY;
  candidate.bottomLeftX = blX;
  candidate.bottomLeftY = blY;
  candidate.valid = true;
  TouchCalibration previous = touchCalibration;
  touchCalibration = candidate;

  int16_t checkX = 0;
  int16_t checkY = 0;
  bool mapped = mapRawTouchToScreen(brX, brY, checkX, checkY);
  // mapRawTouchToScreen() returns current-rotation screen coordinates, so compare against
  // where the fourth target was actually drawn.
  bool accurate = mapped &&
    abs(checkX - brSX) <= 55 &&
    abs(checkY - brSY) <= 55;
  if (!accurate || !persistTouchCalibration())
  {
    touchCalibration = previous;
    drawTextCenter("Calibration failed - retry at boot", tft.width() / 2, tft.height() / 2, 1, TFT_DANGER, TFT_BLACK);
    delay(1200);
    return false;
  }

  drawTextCenter("Calibration saved", tft.width() / 2, tft.height() / 2, 2, TFT_ACCENT, TFT_BLACK);
  delay(700);
  return true;
}
