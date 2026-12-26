// Brightness and screen on/off: the backlight, the saved setting, and keeping it the same as the cloud's.
#pragma once

#if TREEBEARD_ENABLE_DISPLAY
// 1000 Hz since August. 2026-12-11: briefly 600 Hz after an on-screen sweep looked clean at 300 and
// 600 Hz, but later sweeps showed the stripes at every frequency, every level below 100 %, with
// Bluetooth scanning paused and with Wi-Fi modem sleep off. Frequency is not the lever; see
// DISPLAY_TOUCH_BRIGHTNESS_IMPLEMENTATION.md.
const uint32_t BACKLIGHT_PWM_FREQUENCY_HZ = 1000;
const uint8_t BACKLIGHT_PWM_RESOLUTION_BITS = 10;
const uint16_t BACKLIGHT_PWM_MAX = (1U << BACKLIGHT_PWM_RESOLUTION_BITS) - 1;
const uint8_t DEFAULT_BRIGHTNESS_PERCENT = 75;
#endif

struct DisplaySettings
{
  uint8_t brightnessPercent = DEFAULT_BRIGHTNESS_PERCENT;
  bool screenOn = true;
  uint32_t version = 0; // Assigned by the server; local/offline changes keep this base version.
  bool pendingCloudUpdate = false;
  uint32_t localGeneration = 0;
  char updatedBy[24] = "factory-default";
};

DisplaySettings displaySettings;
portMUX_TYPE displaySettingsMux = portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t displaySettingsFileMutex = nullptr;

uint16_t brightnessPercentToDuty(uint8_t percent)
{
  if (percent == 0)
  {
    return 0;
  }

  // A squared curve is a small, deterministic gamma correction: the existing
  // bench sweep confirmed PWM is electrically linear, while perceived LED
  // brightness is not. Preserve a small non-zero floor for very low settings.
  uint32_t scaled = (uint32_t)percent * (uint32_t)percent * BACKLIGHT_PWM_MAX;
  uint16_t duty = (uint16_t)((scaled + 5000UL) / 10000UL);
  return duty < 2 ? 2 : duty;
}

uint8_t effectiveBrightnessPercent()
{
  portENTER_CRITICAL(&displaySettingsMux);
  uint8_t value = displaySettings.screenOn ? displaySettings.brightnessPercent : 0;
  portEXIT_CRITICAL(&displaySettingsMux);
  return value;
}

void applyBacklightFromSettings()
{
  ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty(effectiveBrightnessPercent()));
}

bool persistDisplaySettings()
{
  // 2026-12-11 review: the snapshot used to be taken BEFORE waiting for the file mutex, so two
  // savers could each snapshot, and the one holding the OLDER snapshot could write last and put
  // the earlier setting back. Taking the snapshot inside the mutex makes the last write the newest.
  if (displaySettingsFileMutex != nullptr && xSemaphoreTake(displaySettingsFileMutex, pdMS_TO_TICKS(1000)) != pdTRUE)
  {
    return false;
  }
  DisplaySettings snapshot;
  portENTER_CRITICAL(&displaySettingsMux);
  snapshot = displaySettings;
  portEXIT_CRITICAL(&displaySettingsMux);

  StaticJsonDocument<384> doc;
  doc["schema"] = 1;
  doc["brightnessPercent"] = snapshot.brightnessPercent;
  doc["screenOn"] = snapshot.screenOn;
  doc["version"] = snapshot.version;
  doc["pendingCloudUpdate"] = snapshot.pendingCloudUpdate;
  doc["localGeneration"] = snapshot.localGeneration;
  doc["updatedBy"] = snapshot.updatedBy;

  const bool written = writeJsonFileAtomically(DISPLAY_SETTINGS_PATH, DISPLAY_SETTINGS_TEMP_PATH, doc);
  if (displaySettingsFileMutex != nullptr) xSemaphoreGive(displaySettingsFileMutex);
  return written;
}

bool loadDisplaySettings()
{
  DisplaySettings loaded;
  if (LittleFS.exists(DISPLAY_SETTINGS_PATH))
  {
    if (displaySettingsFileMutex != nullptr && xSemaphoreTake(displaySettingsFileMutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      return false;
    }
    File file = LittleFS.open(DISPLAY_SETTINGS_PATH, "r");
    if (file)
    {
      StaticJsonDocument<384> doc;
      DeserializationError error = deserializeJson(doc, file);
      file.close();
      if (!error)
      {
        loaded.brightnessPercent = (uint8_t)constrain((int)(doc["brightnessPercent"] | DEFAULT_BRIGHTNESS_PERCENT), 1, 100);
        loaded.screenOn = doc["screenOn"] | true;
        loaded.version = doc["version"] | 0;
        loaded.pendingCloudUpdate = doc["pendingCloudUpdate"] | false;
        loaded.localGeneration = doc["localGeneration"] | 0;
        strlcpy(loaded.updatedBy, doc["updatedBy"] | "stored", sizeof(loaded.updatedBy));
      }
    }
    if (displaySettingsFileMutex != nullptr) xSemaphoreGive(displaySettingsFileMutex);
  }

  portENTER_CRITICAL(&displaySettingsMux);
  displaySettings = loaded;
  portEXIT_CRITICAL(&displaySettingsMux);
  return true;
}

void updateDisplaySettingsInMemory(uint8_t brightnessPercent, bool screenOn, const char* source)
{
  portENTER_CRITICAL(&displaySettingsMux);
  displaySettings.brightnessPercent = (uint8_t)clampInt(brightnessPercent, 1, 100);
  displaySettings.screenOn = screenOn;
  displaySettings.pendingCloudUpdate = true;
  displaySettings.localGeneration++;
  strlcpy(displaySettings.updatedBy, source == nullptr ? "receiver" : source, sizeof(displaySettings.updatedBy));
  portEXIT_CRITICAL(&displaySettingsMux);

  applyBacklightFromSettings();
}

void setDisplaySettingsLocal(uint8_t brightnessPercent, bool screenOn, const char* source)
{
  updateDisplaySettingsInMemory(brightnessPercent, screenOn, source);
  persistDisplaySettings();
  scheduleCloudSnapshotAfterStateChange();
  nextCloudDisplaySyncMs = millis();
}

// 2026-12-12: a - / + step on the receiver saves later, not inline. persistDisplaySettings() is a
// LittleFS temp-write + rename, and flash pauses here measure 29-240 ms (see
// HISTORY_JOURNAL_FLUSH_RECORDS), all of which sat between the tap and the new percentage. The
// step takes effect in RAM and on the backlight at once (pendingCloudUpdate is set, so a cloud
// pull cannot overwrite it); the save runs once the steps stop, outside any gesture and after
// display quiet, so mashing + costs one flash write instead of one per step. A reboot inside
// the delay loses only that last step.
const uint32_t DISPLAY_SETTINGS_TOUCH_PERSIST_DELAY_MS = 1500;
bool displaySettingsPersistPending = false;
uint32_t displaySettingsPersistAfterMs = 0;

void applyDisplaySettingsFromTouch(uint8_t brightnessPercent, bool screenOn)
{
  updateDisplaySettingsInMemory(brightnessPercent, screenOn, "receiver-touch");
  displaySettingsPersistPending = true;
  displaySettingsPersistAfterMs = millis() + DISPLAY_SETTINGS_TOUCH_PERSIST_DELAY_MS;
}

void flushDeferredDisplaySettings()
{
  if (!displaySettingsPersistPending)
  {
    return;
  }
  displaySettingsPersistPending = false;
  persistDisplaySettings();
  scheduleCloudSnapshotAfterStateChange();
  nextCloudDisplaySyncMs = millis();
}

void serviceDeferredDisplaySettingsPersist(uint32_t now)
{
  if (!displaySettingsPersistPending || (int32_t)(now - displaySettingsPersistAfterMs) < 0)
  {
    return;
  }
#if TREEBEARD_ENABLE_DISPLAY
  // Same quiet rule as the history journal's flash commits, with the same bound: card animation
  // can keep the display busy, and must not hold the save off for good.
  const bool quietWaitExpired =
      (uint32_t)(now - displaySettingsPersistAfterMs) >= HISTORY_FLASH_QUIET_WAIT_MAX_MS;
  if (touchWasDown || touchPendingConfirm || touchAcquisitionPending ||
      (!quietWaitExpired && (uint32_t)(now - lastDisplaySpiActivityMs) < HISTORY_FLASH_DISPLAY_QUIET_MS))
  {
    return;
  }
#endif
  flushDeferredDisplaySettings();
}

bool applyRemoteDisplaySettings(uint8_t brightnessPercent, bool screenOn, uint32_t version, const char* source)
{
  bool applied = false;
  portENTER_CRITICAL(&displaySettingsMux);
  if (!displaySettings.pendingCloudUpdate && version > displaySettings.version)
  {
    displaySettings.brightnessPercent = (uint8_t)clampInt(brightnessPercent, 1, 100);
    displaySettings.screenOn = screenOn;
    displaySettings.version = version;
    displaySettings.localGeneration++;
    strlcpy(displaySettings.updatedBy, source == nullptr ? "cloud" : source, sizeof(displaySettings.updatedBy));
    applied = true;
  }
  portEXIT_CRITICAL(&displaySettingsMux);

  if (applied)
  {
    applyBacklightFromSettings();
    persistDisplaySettings();
    scheduleCloudSnapshotAfterStateChange();
  }
  return applied;
}

String displaySettingsJson()
{
  DisplaySettings snapshot;
  portENTER_CRITICAL(&displaySettingsMux);
  snapshot = displaySettings;
  portEXIT_CRITICAL(&displaySettingsMux);

  StaticJsonDocument<512> doc;
  doc["ok"] = true;
  doc["brightnessPercent"] = snapshot.brightnessPercent;
  doc["effectiveBrightnessPercent"] = snapshot.screenOn ? snapshot.brightnessPercent : 0;
  doc["screenOn"] = snapshot.screenOn;
  doc["settingsVersion"] = snapshot.version;
  doc["pendingCloudUpdate"] = snapshot.pendingCloudUpdate;
  doc["updatedBy"] = snapshot.updatedBy;
  doc["touchReady"] = touchReady;
  doc["touchCalibrated"] = touchCalibration.valid;

  String output;
  serializeJson(doc, output);
  return output;
}

bool writeDisplaySettingsJson(const String& body)
{
  StaticJsonDocument<384> doc;
  DeserializationError error = deserializeJson(doc, body);
  if (error)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
    return false;
  }

  int brightness = doc["brightnessPercent"] | -1;
  if (brightness < 1 || brightness > 100 || !doc["screenOn"].is<bool>())
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"brightnessPercent 1-100 and screenOn are required\"}");
    return false;
  }
  setDisplaySettingsLocal((uint8_t)brightness, doc["screenOn"].as<bool>(), "receiver-local");
  server.send(200, "application/json", displaySettingsJson());
  return true;
}
