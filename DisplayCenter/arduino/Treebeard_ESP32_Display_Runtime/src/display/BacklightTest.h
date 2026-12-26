// A bench tool for the faint stripes below full brightness, run from /backlight-test and /backlight-probe.
#pragma once

void drawBrightnessOverlay();  // the brightness window, redrawn after a sweep

// 2026-12-11 TEMPORARY: measures the waveform actually on the backlight pin (GPIO11) by reading
// its own pad (input enable on; the LEDC output routing is untouched) in a tight loop against the
// CPU cycle counter, for 20 ms with this core's interrupts off. pct >= 0 drives that brightness
// for the measurement only (a ~30 ms flash), then restores the saved setting.
String probeBacklightPin(int pct)
{
  if (pct >= 0)
  {
    ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty((uint8_t)pct));
    delay(5);
  }
  REG_SET_BIT(IO_MUX_GPIO11_REG, FUN_IE);
  const uint32_t mask = 1UL << TFT_BACKLIGHT;
  const uint32_t mhz = getCpuFrequencyMhz();
  const uint32_t windowCycles = mhz * 20000UL;
  static uint32_t edgeAt[600];
  static uint8_t edgeLevel[600];
  size_t edges = 0;
  uint32_t samples = 0;
  uint32_t maxGap = 0;
  portMUX_TYPE probeMux = portMUX_INITIALIZER_UNLOCKED;
  portENTER_CRITICAL(&probeMux);
  const uint32_t start = esp_cpu_get_cycle_count();
  uint32_t prev = start;
  bool level = (REG_READ(GPIO_IN_REG) & mask) != 0;
  const bool startLevel = level;
  for (;;)
  {
    const uint32_t t = esp_cpu_get_cycle_count();
    const bool now = (REG_READ(GPIO_IN_REG) & mask) != 0;
    samples++;
    if (t - prev > maxGap) maxGap = t - prev;
    prev = t;
    if (now != level)
    {
      if (edges < 600)
      {
        edgeAt[edges] = t - start;
        edgeLevel[edges] = now ? 1 : 0;
        edges++;
      }
      level = now;
    }
    if (t - start >= windowCycles) break;
  }
  portEXIT_CRITICAL(&probeMux);
  if (pct >= 0)
  {
    applyBacklightFromSettings();
  }

  const uint8_t usedPct = pct >= 0 ? (uint8_t)pct : effectiveBrightnessPercent();
  String out;
  out.reserve(2400);
  out += "pct=" + String(usedPct) + " duty=" + String(brightnessPercentToDuty(usedPct)) + "/" + String(BACKLIGHT_PWM_MAX);
  out += " ledcFreq=" + String(ledcReadFreq(TFT_BACKLIGHT)) + "Hz cpu=" + String(mhz) + "MHz\n";
  out += "samples=" + String(samples) + " meanStep=" + String((float)windowCycles / samples / mhz * 1000.0f, 0) +
         "ns maxGap=" + String((float)maxGap / mhz, 2) + "us startLevel=" + String(startLevel) + " edges=" + String(edges) + "\n";
  uint32_t periodMin = UINT32_MAX, periodMax = 0, highMin = UINT32_MAX, highMax = 0, rises = 0;
  uint64_t periodSum = 0, highSum = 0;
  uint32_t lastRise = 0;
  bool haveRise = false;
  String highs = "high us:";
  String periods = "period us:";
  for (size_t i = 0; i < edges; i++)
  {
    if (edgeLevel[i] == 1)
    {
      if (haveRise)
      {
        const uint32_t period = edgeAt[i] - lastRise;
        periodMin = min(periodMin, period); periodMax = max(periodMax, period); periodSum += period;
        if (rises < 24) periods += " " + String((float)period / mhz, 1);
      }
      lastRise = edgeAt[i];
      haveRise = true;
      rises++;
    }
    else if (haveRise)
    {
      const uint32_t high = edgeAt[i] - lastRise;
      highMin = min(highMin, high); highMax = max(highMax, high); highSum += high;
      if (rises <= 24) highs += " " + String((float)high / mhz, 2);
    }
  }
  out += "rises=" + String(rises);
  if (rises > 1)
  {
    out += " period min/mean/max us=" + String((float)periodMin / mhz, 2) + "/" +
           String((float)periodSum / (rises - 1) / mhz, 2) + "/" + String((float)periodMax / mhz, 2);
  }
  if (highMax > 0)
  {
    out += " high min/max us=" + String((float)highMin / mhz, 2) + "/" + String((float)highMax / mhz, 2);
  }
  out += "\n" + highs + "\n" + periods + "\n";
  return out;
}

// 2026-12-11 TEMPORARY, with GET /backlight-test?cycle=1: steps the backlight PWM through these
// frequencies, BACKLIGHT_CYCLE_DWELL_MS each, with a letter and the frequency drawn top-left, then
// returns to BACKLIGHT_PWM_FREQUENCY_HZ and repaints. Nothing is saved. A is the shipped 1 kHz.
const uint16_t BACKLIGHT_CYCLE_HZ[] = {1000, 300, 600, 1500, 2000, 3000, 5000, 10000};
const uint8_t BACKLIGHT_CYCLE_COUNT = sizeof(BACKLIGHT_CYCLE_HZ) / sizeof(BACKLIGHT_CYCLE_HZ[0]);
const uint32_t BACKLIGHT_CYCLE_DWELL_MS = 8000;
volatile int8_t backlightCycleIndex = -1;
volatile bool backlightCyclePendingShow = false;
volatile int8_t backlightCyclePct = -1;  // >= 0: drive this brightness during the cycle only
// ?levels=1: hold the frequency (?hz=, default the shipped one) and step the brightness instead.
const uint8_t BACKLIGHT_LEVEL_SWEEP[] = {90, 80, 70, 60, 50, 40, 30, 20, 10, 5};
const uint8_t BACKLIGHT_LEVEL_SWEEP_COUNT = sizeof(BACKLIGHT_LEVEL_SWEEP);
volatile bool backlightCycleLevels = false;
// ?suspects=1: hold the brightness (?pct=, default 30) and switch radio activity, to find what
// puts the stripes on a dimmed screen. Restored at the end.
struct BacklightSuspectStep { const char* label; bool bleOff; bool wifiAwake; };
const BacklightSuspectStep BACKLIGHT_SUSPECTS[] = {
  {"1 normal", false, false},
  {"2 BLE off", true, false},
  {"3 normal", false, false},
  {"4 WiFi awake", false, true},
  {"5 BLE off+awake", true, true},
  {"6 normal", false, false},
};
const uint8_t BACKLIGHT_SUSPECT_COUNT = sizeof(BACKLIGHT_SUSPECTS) / sizeof(BACKLIGHT_SUSPECTS[0]);
volatile bool backlightCycleSuspects = false;
volatile bool backlightTestBlePaused = false;  // read by bleScanTask
volatile uint16_t backlightCycleLevelHz = 0;
uint32_t backlightCycleStepMs = 0;

void showBacklightCycleStep()
{
  if (backlightCycleSuspects)
  {
    const BacklightSuspectStep& step = BACKLIGHT_SUSPECTS[backlightCycleIndex];
    ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty((uint8_t)backlightCyclePct));
    backlightTestBlePaused = step.bleOff;
#if TREEBEARD_ENABLE_BLE
    if (step.bleOff && bleScan != nullptr) bleScan->stop();
#endif
    WiFi.setSleep(!step.wifiAwake);
#if TREEBEARD_ENABLE_DISPLAY
    char label[24];
    snprintf(label, sizeof(label), "%s %d%%", step.label, (int)backlightCyclePct);
    tft.fillRect(0, 0, 330, 34, TFT_BLACK);
    drawTextLeft(label, 6, 6, 3, TFT_WHITE, TFT_BLACK);
    lastDisplaySpiActivityMs = millis();
#endif
    Serial.printf("[Treebeard backlight] suspect step %s\n", step.label);
    return;
  }
  const uint16_t hz = backlightCycleLevels ? backlightCycleLevelHz : BACKLIGHT_CYCLE_HZ[backlightCycleIndex];
  ledcChangeFrequency(TFT_BACKLIGHT, hz, BACKLIGHT_PWM_RESOLUTION_BITS);
  if (backlightCycleLevels)
  {
    ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty(BACKLIGHT_LEVEL_SWEEP[backlightCycleIndex]));
  }
  else if (backlightCyclePct >= 0)
  {
    ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty((uint8_t)backlightCyclePct));
  }
  else
  {
    applyBacklightFromSettings();
  }
#if TREEBEARD_ENABLE_DISPLAY
  char label[16];
  if (backlightCycleLevels)
  {
    snprintf(label, sizeof(label), "%u%% %uHz", (unsigned)BACKLIGHT_LEVEL_SWEEP[backlightCycleIndex], (unsigned)hz);
  }
  else
  {
    snprintf(label, sizeof(label), "%c %u Hz", 'A' + backlightCycleIndex, (unsigned)hz);
  }
  tft.fillRect(0, 0, 220, 34, TFT_BLACK);
  drawTextLeft(label, 6, 6, 3, TFT_WHITE, TFT_BLACK);
  lastDisplaySpiActivityMs = millis();
#endif
  Serial.printf("[Treebeard backlight] cycle %c: %u Hz\n", 'A' + backlightCycleIndex, (unsigned)hz);
}

// Called from the web handler; the drawing happens in loop() (serviceBacklightFrequencyCycle).
void startBacklightFrequencyCycle(uint32_t now, int pct, bool levels, uint16_t levelHz, bool suspects)
{
  // 2026-12-12 review: a suspects sweep may have paused BLE scanning and turned modem sleep off.
  // Replacing it overwrote backlightCycleSuspects, so the end-of-sweep cleanup that undoes both
  // was skipped and collection stayed paused. Undo them here whenever a running sweep is
  // replaced; a new suspects sweep sets its own state again at its first step. Runs on loopTask
  // (server.handleClient()), the same task as serviceBacklightFrequencyCycle().
  if (backlightCycleIndex >= 0 && backlightCycleSuspects)
  {
    backlightTestBlePaused = false;
    WiFi.setSleep(true);  // the shipped default, as in serviceBacklightFrequencyCycle()
  }
  backlightCycleSuspects = suspects;
  backlightCyclePct = (int8_t)pct;
  backlightCycleLevels = levels;
  backlightCycleLevelHz = levelHz;
  backlightCycleStepMs = now;
  backlightCycleIndex = 0;
  backlightCyclePendingShow = true;
}

void serviceBacklightFrequencyCycle(uint32_t now)
{
  if (backlightCycleIndex < 0)
  {
    return;
  }
  if (backlightCyclePendingShow)
  {
    backlightCyclePendingShow = false;
    backlightCycleStepMs = now;
    showBacklightCycleStep();
    return;
  }
  if (now - backlightCycleStepMs < BACKLIGHT_CYCLE_DWELL_MS)
  {
    return;
  }
  backlightCycleStepMs = now;
  backlightCycleIndex = backlightCycleIndex + 1;
  if (backlightCycleIndex < (int8_t)(backlightCycleSuspects ? BACKLIGHT_SUSPECT_COUNT
                                     : backlightCycleLevels ? BACKLIGHT_LEVEL_SWEEP_COUNT : BACKLIGHT_CYCLE_COUNT))
  {
    showBacklightCycleStep();
    return;
  }
  backlightCycleIndex = -1;
  backlightCyclePct = -1;
  backlightCycleLevels = false;
  if (backlightCycleSuspects)
  {
    backlightCycleSuspects = false;
    backlightTestBlePaused = false;
    WiFi.setSleep(true);  // the shipped default: modem sleep on (see maintainWifiConnection())
  }
  ledcChangeFrequency(TFT_BACKLIGHT, BACKLIGHT_PWM_FREQUENCY_HZ, BACKLIGHT_PWM_RESOLUTION_BITS);
  applyBacklightFromSettings();
  Serial.println("[Treebeard backlight] cycle done; back to the shipped frequency");
#if TREEBEARD_ENABLE_DISPLAY
  if (brightnessOverlayOpen)
  {
    drawBrightnessOverlay();
    lastDisplaySpiActivityMs = millis();
  }
  else
  {
    displayDirty = true;
  }
#endif
}
