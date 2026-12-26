// The receiver's flash: every settings file it keeps, mounting without erasing, and writing a file so that a power cut
// leaves either the old one or the new one. The history queue has its own files (HistoryStore.h).
#pragma once

const char UI_PATH[] = "/ui.json";
// Temp files for writeJsonFileAtomically(): one per writer (boot migration, local /ui, cloud pull).
const char UI_BOOT_TEMP_PATH[] = "/ui.boot.tmp";
const char UI_LOCAL_TEMP_PATH[] = "/ui.local.tmp";
const char UI_CLOUD_TEMP_PATH[] = "/ui.cloud.tmp";
const char WIFI_CONFIG_PATH[] = "/wifi.json";
const char FORCE_WIFI_SETUP_UNLOCK_PATH[] = "/wifi-setup-unlock-v2.flag";
const char WIFI_RETRY_STATE_PATH[] = "/wifi-retry.json";
const char DEVICE_CONFIG_PATH[] = "/device.json";
const char CLOUD_CONFIG_PATH[] = "/cloud.json";
const char DISPLAY_SETTINGS_PATH[] = "/display.json";
const char DISPLAY_SETTINGS_TEMP_PATH[] = "/display.tmp";
const char TOUCH_CALIBRATION_PATH[] = "/touch-calibration.json";
const char SOUND_SETTINGS_PATH[] = "/sound.json";
const char ORIENTATION_SETTINGS_PATH[] = "/orientation.json";
const char AUTOCAL_CACHE_PATH[] = "/autocal-cache-v1.json";
const char AUTOCAL_CACHE_TEMP_PATH[] = "/autocal-cache-v1.tmp";
const char TEMPERATURE_COMPENSATION_CACHE_PATH[] = "/temp-comp-v3.json";
const char TEMPERATURE_COMPENSATION_CACHE_TEMP_PATH[] = "/temp-comp-v3.tmp";

// 2026-12-11 review: LittleFS.begin(true) formats the partition whenever a mount fails, so one
// transient or recoverable mount error erased the queued history, Wi-Fi, cloud identity and every
// setting. Now a mount is retried without formatting; the only automatic format is of a partition
// that has never held a filesystem (every byte of it erased; until 2026-12-12 only the first two
// 4 KB blocks, the superblock pair, were checked). Anything else is left exactly as found and reported (littleFsMountFailed on
// /device); POST /format-storage (admin window, confirm=erase-all) erases it deliberately.
bool littleFsMountFailed = false;

bool littleFsPartitionIsBlank()
{
  const esp_partition_t* partition =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
  if (partition == nullptr)
  {
    return false;
  }
  // 2026-12-12 review: the WHOLE partition, not just the superblock pair. Erased superblocks with
  // journal records or settings still in later blocks are recoverable data, not a blank part.
  // Runs only after three failed mounts; a full read is well under a second.
  uint32_t buffer[256];
  const size_t partitionBytes = (size_t)partition->size;
  for (size_t offset = 0; offset < partitionBytes; offset += sizeof(buffer))
  {
    const size_t chunk = min(sizeof(buffer), partitionBytes - offset);
    if (esp_partition_read(partition, offset, buffer, chunk) != ESP_OK)
    {
      return false;  // cannot tell: treat as holding data
    }
    for (size_t i = 0; i < chunk / sizeof(buffer[0]); i++)
    {
      if (buffer[i] != 0xFFFFFFFFUL)
      {
        return false;
      }
    }
    if ((offset & 0xFFFF) == 0)
    {
      delay(0);
    }
  }
  return true;
}

bool mountLittleFsKeepingData()
{
  for (uint8_t attempt = 0; attempt < 3; attempt++)
  {
    if (LittleFS.begin(false))
    {
      return true;
    }
    delay(50);
  }
  if (littleFsPartitionIsBlank())
  {
    Serial.println("[Treebeard storage] blank partition; formatting a new filesystem");
    return LittleFS.begin(true);
  }
  Serial.println("[Treebeard storage] mount failed on a partition that holds data; NOT formatting");
  return false;
}

// 2026-12-11 review: every settings file was rewritten in place (open "w" truncates first), so a
// power cut or a full filesystem mid-write left a truncated ui.json or display.json, and the next
// boot fell back to defaults. These write a temp file, check its size against what was meant to be
// written, then rename it over the real file; LittleFS rename replaces the destination atomically
// (the history journal has relied on that since 2026-08). Each writer passes its own temp path so
// the cloud task and the web server can never write into the same temp file.
bool finishAtomicFileWrite(const char* path, const char* tempPath, size_t expectedBytes, size_t writtenBytes)
{
  bool ok = writtenBytes == expectedBytes;
  if (ok)
  {
    File check = LittleFS.open(tempPath, FILE_READ);
    ok = check && (size_t)check.size() == expectedBytes;
    if (check) check.close();
  }
  if (!ok || !LittleFS.rename(tempPath, path))
  {
    LittleFS.remove(tempPath);
    return false;
  }
  return true;
}

bool writeJsonFileAtomically(const char* path, const char* tempPath, const JsonDocument& doc)
{
  const size_t expected = measureJson(doc);
  File file = LittleFS.open(tempPath, FILE_WRITE);
  if (!file)
  {
    return false;
  }
  const size_t written = serializeJson(doc, file);
  file.flush();
  file.close();
  return finishAtomicFileWrite(path, tempPath, expected, written);
}

// For a file only one task ever writes: the temp file is "<path>.tmp".
bool writeJsonFileAtomically(const char* path, const JsonDocument& doc)
{
  char tempPath[40];
  snprintf(tempPath, sizeof(tempPath), "%s.tmp", path);
  return writeJsonFileAtomically(path, tempPath, doc);
}

bool writeTextFileAtomically(const char* path, const char* tempPath, const char* text)
{
  const size_t expected = strlen(text);
  File file = LittleFS.open(tempPath, FILE_WRITE);
  if (!file)
  {
    return false;
  }
  const size_t written = file.write(reinterpret_cast<const uint8_t*>(text), expected);
  file.flush();
  file.close();
  return finishAtomicFileWrite(path, tempPath, expected, written);
}
