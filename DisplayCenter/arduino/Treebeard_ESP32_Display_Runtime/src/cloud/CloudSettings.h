// /cloud.json: the address and key this receiver uploads with, and the /cloud page of its web server.
#pragma once

uint32_t cloudStallRestartAfterMs();  // CloudClient.h

// Used only for an explicit local/remote configuration change that should be acknowledged
// promptly. Sensor advertisements must not call this: routine snapshot cadence is governed
// exclusively by cloudSyncIntervalSeconds so frequent BLE traffic cannot create frequent
// blocking HTTPS/TLS work on the BLE core.
void scheduleCloudSnapshotAfterStateChange()
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0')
  {
    return;
  }

  const uint32_t now = millis();
  const uint32_t targetMs = now + CLOUD_SYNC_SOON_MS;
  if (nextCloudSyncMs == 0 || (int32_t)(nextCloudSyncMs - targetMs) > 0)
  {
    nextCloudSyncMs = targetMs;
  }
  if (nextCloudFullSnapshotMs == 0 || (int32_t)(nextCloudFullSnapshotMs - targetMs) > 0)
  {
    nextCloudFullSnapshotMs = targetMs;
  }
}

bool persistCloudConfig()
{
  StaticJsonDocument<768> stored;
  stored["enabled"] = cloudEnabled;
  stored["uploadUrl"] = cloudUploadUrl;
  stored["apiToken"] = cloudApiToken;
  stored["syncIntervalSeconds"] = cloudSyncIntervalSeconds;
  stored["syncIntervalMigratedV2"] = true;

  return writeJsonFileAtomically(CLOUD_CONFIG_PATH, stored);
}

bool loadCloudConfig()
{
  cloudEnabled = false;
  cloudUploadUrl[0] = '\0';
  cloudApiToken[0] = '\0';
  cloudSyncIntervalSeconds = CLOUD_SYNC_DEFAULT_SECONDS;
  nextCloudSyncMs = 0;
  nextCloudFullSnapshotMs = 0;
  cloudLastAttemptMs = 0;
  cloudLastSuccessMs = 0;
  cloudLastHttpStatus = 0;
  cloudLastError[0] = '\0';
  nextCloudConfigPullMs = 0;
  cloudConfigLastAttemptMs = 0;
  cloudConfigLastSuccessMs = 0;
  cloudConfigLastHttpStatus = 0;
  cloudConfigLastError[0] = '\0';
  nextCloudDisplaySyncMs = 0;
  cloudDisplayLastAttemptMs = 0;
  cloudDisplayLastSuccessMs = 0;
  cloudDisplayLastHttpStatus = 0;
  cloudDisplayLastError[0] = '\0';
  cloudDisplayApiReady = false;
  nextCloudAutoCalPullMs = 0;
  nextCloudBootstrapMs = 0;
  cloudBootstrapLastAttemptMs = 0;
  cloudBootstrapLastSuccessMs = 0;
  cloudBootstrapLastHttpStatus = 0;
  cloudBootstrapLastError[0] = '\0';

  if (!LittleFS.exists(CLOUD_CONFIG_PATH))
  {
    return false;
  }

  File file = LittleFS.open(CLOUD_CONFIG_PATH, "r");
  if (!file)
  {
    return false;
  }

  StaticJsonDocument<768> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error)
  {
    return false;
  }

  cloudEnabled = doc["enabled"] | false;
  strlcpy(cloudUploadUrl, doc["uploadUrl"] | "", sizeof(cloudUploadUrl));
  strlcpy(cloudApiToken, doc["apiToken"] | "", sizeof(cloudApiToken));
  cloudSyncIntervalSeconds = constrain((uint32_t)(doc["syncIntervalSeconds"] | CLOUD_SYNC_DEFAULT_SECONDS), 60UL, 86400UL);
  nextCloudSyncMs = cloudEnabled ? millis() + 5000UL : 0;
  nextCloudFullSnapshotMs = cloudEnabled ? millis() + CLOUD_FULL_SNAPSHOT_INTERVAL_MS : 0;
  nextCloudConfigPullMs = cloudEnabled ? millis() + 10000UL : 0;
  nextCloudDisplaySyncMs = cloudEnabled ? millis() + 7000UL : 0;

  // One-time migration: a receiver that saved /cloud.json before this firmware only ever
  // knew the old 300s production default. Only touch the value if it still exactly matches
  // that old default - a user who deliberately configured some other interval (including
  // 300, on purpose) must not be silently overridden. Any file saved by this-or-newer
  // firmware carries syncIntervalMigratedV2 and is never touched again.
  if (!(doc["syncIntervalMigratedV2"] | false))
  {
    if (cloudSyncIntervalSeconds == CLOUD_SYNC_LEGACY_DEFAULT_SECONDS)
    {
      cloudSyncIntervalSeconds = CLOUD_SYNC_DEFAULT_SECONDS;
    }
    persistCloudConfig();
  }
  return true;
}

String cloudConfigJson()
{
  StaticJsonDocument<2048> doc;
  doc["enabled"] = cloudEnabled;
  doc["uploadUrl"] = cloudUploadUrl;
  doc["syncIntervalSeconds"] = cloudSyncIntervalSeconds;
  doc["hasApiToken"] = cloudApiToken[0] != '\0';
  doc["status"] = cloudEnabled ? "enabled" : "disabled";
  doc["note"] = cloudEnabled ? "Snapshot uploader is enabled on the receiver." : "Stored locally; snapshot upload is disabled.";
  JsonObject upload = doc.createNestedObject("upload");
  upload["lastAttemptMs"] = cloudLastAttemptMs;
  upload["lastSuccessMs"] = cloudLastSuccessMs;
  upload["lastHttpStatus"] = cloudLastHttpStatus;
  upload["lastError"] = cloudLastError;
  upload["nextAttemptMs"] = cloudEnabled ? nextCloudSyncMs : 0;
  upload["packetTriggered"] = false;
  upload["stateChangeDelayMs"] = CLOUD_SYNC_SOON_MS;
  JsonObject historyQueue = upload.createNestedObject("historyQueue");
  historyQueue["queued"] = queuedHistoryCount();
  historyQueue["capacity"] = HISTORY_QUEUE_CAPACITY;
  historyQueue["batchSize"] = HISTORY_UPLOAD_BATCH_SIZE;
  historyQueue["dropped"] = droppedHistoryCount();
  // 2026-10-14: see cloudLastTlsErrorCode and CLOUD_STALL_RESTART_AFTER_MS.
  JsonObject tlsFailure = upload.createNestedObject("lastTlsFailure");
  tlsFailure["code"] = cloudLastTlsErrorCode;
  tlsFailure["atMs"] = cloudLastTlsFailAtMs;
  tlsFailure["largestFreeBlockInternalBytes"] = cloudLastTlsFailLargestBlockBytes;
  tlsFailure["freeHeapBytes"] = cloudLastTlsFailFreeHeapBytes;
  tlsFailure["countThisBoot"] = cloudTlsConnectFailuresThisBoot;
  JsonObject stallRestart = upload.createNestedObject("stallRestart");
  stallRestart["afterMs"] = cloudStallRestartAfterMs();
  stallRestart["spacingMs"] = CLOUD_STALL_RESTART_SPACING_MS;
  stallRestart["bootWasStallRestart"] = bootWasCloudStallRestart;
  stallRestart["lastErrorBefore"] = (const char*)bootCloudStallError;
  JsonObject tasking = doc.createNestedObject("tasking");
  tasking["core"] = 0;
  tasking["cloudPriority"] = CLOUD_SYNC_TASK_PRIORITY;
  tasking["bleScanPriority"] = BLE_SCAN_TASK_PRIORITY;
  JsonObject configPull = doc.createNestedObject("configPull");
  configPull["lastAttemptMs"] = cloudConfigLastAttemptMs;
  configPull["lastSuccessMs"] = cloudConfigLastSuccessMs;
  configPull["lastHttpStatus"] = cloudConfigLastHttpStatus;
  configPull["lastError"] = cloudConfigLastError;
  configPull["nextAttemptMs"] = cloudEnabled ? nextCloudConfigPullMs : 0;
  JsonObject displaySync = doc.createNestedObject("displaySync");
  displaySync["lastAttemptMs"] = cloudDisplayLastAttemptMs;
  displaySync["lastSuccessMs"] = cloudDisplayLastSuccessMs;
  displaySync["lastHttpStatus"] = cloudDisplayLastHttpStatus;
  displaySync["lastError"] = cloudDisplayLastError;
  displaySync["nextAttemptMs"] = cloudEnabled ? nextCloudDisplaySyncMs : 0;
  displaySync["apiReady"] = cloudDisplayApiReady;
  displaySync["consecutiveFailures"] = cloudDisplayConsecutiveFailures;
  JsonObject bootstrap = doc.createNestedObject("bootstrap");
  bootstrap["configured"] = strlen(TREEBEARD_CLOUD_BOOTSTRAP_URL) > 0;
  bootstrap["url"] = TREEBEARD_CLOUD_BOOTSTRAP_URL;
  bootstrap["lastAttemptMs"] = cloudBootstrapLastAttemptMs;
  bootstrap["lastSuccessMs"] = cloudBootstrapLastSuccessMs;
  bootstrap["lastHttpStatus"] = cloudBootstrapLastHttpStatus;
  bootstrap["lastError"] = cloudBootstrapLastError;
  bootstrap["nextAttemptMs"] = nextCloudBootstrapMs;

  String output;
  serializeJson(doc, output);
  return output;
}

bool writeCloudConfigJson(const String& body)
{
  StaticJsonDocument<768> doc;
  DeserializationError error = deserializeJson(doc, body);
  if (error)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
    return false;
  }

  bool enabled = doc["enabled"] | false;
  const char* uploadUrl = doc["uploadUrl"] | "";
  const char* apiToken = doc["apiToken"] | "";
  bool clearToken = doc["clearToken"] | false;
  uint32_t syncIntervalSeconds = constrain((uint32_t)(doc["syncIntervalSeconds"] | cloudSyncIntervalSeconds), 60UL, 86400UL);

  if (enabled && (uploadUrl == nullptr || uploadUrl[0] == '\0'))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"uploadUrl required when enabled\"}");
    return false;
  }
  if (uploadUrl != nullptr && strlen(uploadUrl) >= sizeof(cloudUploadUrl))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"uploadUrl too long\"}");
    return false;
  }
  if (apiToken != nullptr && strlen(apiToken) >= sizeof(cloudApiToken))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"apiToken too long\"}");
    return false;
  }

  cloudEnabled = enabled;
  strlcpy(cloudUploadUrl, uploadUrl == nullptr ? "" : uploadUrl, sizeof(cloudUploadUrl));
  if (clearToken)
  {
    cloudApiToken[0] = '\0';
  }
  else if (apiToken != nullptr && apiToken[0] != '\0')
  {
    strlcpy(cloudApiToken, apiToken, sizeof(cloudApiToken));
  }
  cloudSyncIntervalSeconds = syncIntervalSeconds;
  nextCloudSyncMs = cloudEnabled ? millis() + 5000UL : 0;
  nextCloudFullSnapshotMs = cloudEnabled ? millis() + CLOUD_FULL_SNAPSHOT_INTERVAL_MS : 0;
  nextCloudConfigPullMs = cloudEnabled ? millis() + 10000UL : 0;
  nextCloudDisplaySyncMs = cloudEnabled ? millis() + 7000UL : 0;
  cloudLastError[0] = '\0';

  if (!persistCloudConfig())
  {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"could not write cloud config\"}");
    return false;
  }

  server.send(200, "application/json", "{\"ok\":true}");
  return true;
}

bool resetCloudConfig()
{
  if (LittleFS.exists(CLOUD_CONFIG_PATH))
  {
    LittleFS.remove(CLOUD_CONFIG_PATH);
  }
  cloudEnabled = false;
  cloudUploadUrl[0] = '\0';
  cloudApiToken[0] = '\0';
  cloudSyncIntervalSeconds = CLOUD_SYNC_DEFAULT_SECONDS;
  nextCloudSyncMs = 0;
  nextCloudFullSnapshotMs = 0;
  cloudLastAttemptMs = 0;
  cloudLastSuccessMs = 0;
  cloudLastHttpStatus = 0;
  cloudLastError[0] = '\0';
  nextCloudConfigPullMs = 0;
  cloudConfigLastAttemptMs = 0;
  cloudConfigLastSuccessMs = 0;
  cloudConfigLastHttpStatus = 0;
  cloudConfigLastError[0] = '\0';
  nextCloudDisplaySyncMs = 0;
  cloudDisplayLastAttemptMs = 0;
  cloudDisplayLastSuccessMs = 0;
  cloudDisplayLastHttpStatus = 0;
  cloudDisplayLastError[0] = '\0';
  cloudDisplayApiReady = false;
  nextCloudAutoCalPullMs = 0;
  nextCloudBootstrapMs = millis() + CLOUD_BOOTSTRAP_FIRST_TRY_MS;
  server.send(200, "application/json", "{\"ok\":true}");
  return true;
}
