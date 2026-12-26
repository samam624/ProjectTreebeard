// What the phone page and the tools read from this receiver: /data (every probe), /device (health), /config-meta, /claim.
#pragma once

#ifndef TREEBEARD_HOSTED_APP_URL
#define TREEBEARD_HOSTED_APP_URL "https://msv2-plants.netlify.app/"
#endif

String sensorDataJson()
{
  StaticJsonDocument<8192> doc;
  JsonArray readings = doc.createNestedArray("sensors");
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    // Copy the whole record inside a short critical section instead of reading its
    // fields one at a time. onResult() (BLE-scan task, core 0) publishes this same record
    // under sensorsMux; using that lock here prevents a torn mix of an old and a new
    // packet (e.g. new moisture paired with a stale wake/raw field).
    portENTER_CRITICAL(&sensorsMux);
    SensorReading r = sensors[sensorId];
    portEXIT_CRITICAL(&sensorsMux);

    if (!r.seen)
    {
      continue;
    }

    JsonObject item = readings.createNestedObject();
    item["sensor"] = sensorId;
    item["wake"] = r.wake;
    // `moisture` is the value every UI shows (unsmoothed since 2026-12-11). Keep the
    // receiver-derived reading beside it for diagnostics and cloud history.
    item["moisture"] = r.moisture;
    item["measuredMoisture"] = r.measuredMoisture;
    item["moistureScale"] = moistureScaleVersion(r.wideRaw, r.caplessTank, r.msv4);
    if (r.batteryPercent != BATTERY_UNKNOWN)
    {
      item["batteryPercent"] = r.batteryPercent;
    }
    item["rssi"] = r.rssi;
    item["ageMs"] = millis() - r.lastSeenMs;
    // The age of the last MEASUREMENT: ageMs also moves on a failed one (see moistureStale()).
    if (r.moistureSeen)
    {
      item["moistureAgeMs"] = millis() - r.lastMoistureMs;
      if (r.msv4)
      {
        item["measurementAgeMs"] = millis() - r.msv4MeasuredMs;
        if (r.msv4MeasuredAtLeast) item["measurementAgeAtLeast"] = true;
      }
    }
    item["sensorFault"] = r.sensorFault;
    item["moistureStale"] = moistureStale(&r);
    item["missed"] = r.missed;
    item["received"] = r.received;
    item["missedTotal"] = r.missedTotal;

    // Raw, uncalibrated values as transmitted by 2026-07-28-rework probes - see the
    // SensorReading.hasRaw comment. Only present for probes that actually sent them;
    // omitted (not just zeroed) for probes still on pre-rework legacy firmware so this
    // field's presence itself signals which protocol a given sensor is on.
    if (r.hasRaw)
    {
      JsonObject rawItem = item.createNestedObject("raw");
      // wideRaw (MSV3/FDC2214) sensors report fdcCounts instead of moistureKHz -
      // omitted rather than zeroed, same "presence signals the protocol" reasoning
      // as the hasRaw/legacy split above, so a client can tell the two apart.
      if (r.wideRaw)
      {
        rawItem["fdcCounts"] = r.rawFdcCounts;
        // Two independent raw observables, not a computed/compensated value - see
        // SensorReading's own comment. Each is omitted (not zeroed) when invalid/absent, same
        // convention as fdcCounts/moistureKHz above; tankPhase is included whenever this probe
        // sends diagnostics at all, valid or not, since the phase itself isn't a measurement.
        if (r.hasMsv3Diagnostics)
        {
          if (r.boardTempValid) rawItem["boardTempQuarterC"] = r.rawBoardTempQuarterC;
          if (r.bareTankValid) rawItem["bareTankFdcCounts"] = r.rawBareTankFdcCounts;
          if (r.caplessTank) rawItem["caplessTank"] = true;
          rawItem["tankPhase"] = r.tankPhase;
          if (r.msv4)
          {
            JsonObject msv4Item = rawItem.createNestedObject("msv4");
            msv4Item["cmDeciPf"] = msv4CmDeciPf(r.rawBareTankFdcCounts);
            msv4Item["fitRmsE4"] = r.msv4FitRmsE4;
            if (msv4CdCentiPf(r.rawBareTankFdcCounts) != 0)
            {
              msv4Item["cdCentiPf"] = msv4CdCentiPf(r.rawBareTankFdcCounts);
            }
            if (r.msv4CpDeciPf != 0) msv4Item["cpDeciPf"] = r.msv4CpDeciPf;
            if (r.msv4DieTempValid) msv4Item["dieTempQuarterC"] = r.msv4DieTempQuarterC;
          }
        }
      }
      else
      {
        rawItem["moistureKHz"] = r.rawMoistureKHz;
      }
      rawItem["batteryMv"] = r.rawBatteryMv;
      rawItem["charging"] = r.rawCharging;
    }

    if (r.wideRaw)
    {
      JsonObject compensated = item.createNestedObject("temperatureCompensation");
      compensated["valid"] = r.temperatureCompensationValid;
      compensated["mode"] = temperatureCompensationModeName(
          r.temperatureCompensationConfiguredMode);
      compensated["effectiveMode"] = temperatureCompensationModeName(
          r.temperatureCompensationEffectiveMode);
      compensated["confidencePercent"] = r.temperatureCompensationConfidencePercent;
      compensated["modelVersion"] = r.temperatureCompensationModelVersion;
      compensated["gainPerC"] = r.temperatureCompensationGainPerC;
      compensated["referenceC"] = r.temperatureCompensationReferenceC;
      compensated["epoch"] = r.temperatureCompensationEpoch;
      if (r.temperatureCompensationValid)
      {
        compensated["logRatioPpm"] = r.temperatureCompensatedLogRatioPpm;
        compensated["equivalentMoisture"] = r.temperatureCompensatedEquivalentMoisture;
      }
    }

    // Cached result of the periodic cloud auto-calibration pull (see
    // runCloudAutoCalPull) - lets the browser use the same learned range/schedule the
    // physical display uses, without minting its own share token or hitting the cloud
    // directly (this data changes slowly, so a receiver-cached copy is plenty fresh).
    JsonObject autoCalItem = writeAutoCal(item, sensorId, r.msv4);
#if TREEBEARD_ENABLE_WIFI
    // The receiver's own slope rule for an MSV4 sensor, and whether the card is showing it.
    const bool fromReceiver = autoCalFromReceiver(sensorId);
    autoCalItem["fromReceiver"] = fromReceiver;
    slopeLocalDescribe(sensorId, fromReceiver, autoCalItem);
#endif
  }

  if (doc.overflowed())
  {
    Serial.println("[Treebeard] /data JSON capacity exceeded");
  }
  String output;
  serializeJson(doc, output);
  return output;
}

String configMetaJson()
{
  StaticJsonDocument<256> doc;
  doc["schema"] = 1;
  doc["version"] = uiConfigVersion;
  doc["updatedMs"] = uiUpdatedMs;
  doc["updatedBy"] = uiUpdatedBy;
  doc["path"] = UI_PATH;

  String output;
  serializeJson(doc, output);
  return output;
}

String deviceInfoJson()
{
  StaticJsonDocument<2304> doc;
  doc["name"] = "Project Treebeard Display";
  doc["build"] = TREEBEARD_BUILD_TAG;
  doc["receiverId"] = receiverId;
  doc["claimCode"] = receiverClaimCode;
  doc["maxSensorId"] = MAX_SENSOR_ID;
  JsonObject config = doc.createNestedObject("config");
  config["schema"] = 1;
  config["version"] = uiConfigVersion;
  config["updatedMs"] = uiUpdatedMs;
  config["updatedBy"] = uiUpdatedBy;
  JsonObject cloud = doc.createNestedObject("cloud");
  cloud["enabled"] = cloudEnabled;
  cloud["configured"] = cloudUploadUrl[0] != '\0';
  cloud["syncIntervalSeconds"] = cloudSyncIntervalSeconds;
  cloud["queuedHistory"] = queuedHistoryCount();
  cloud["historyQueueCapacity"] = HISTORY_QUEUE_CAPACITY;
  cloud["historyQueueDropped"] = droppedHistoryCount();
  cloud["historyQueueHighWaterMark"] = historyQueueHighWaterMark();
  portENTER_CRITICAL(&historyQueueMux);
  cloud["historyStagingCount"] = pendingHistoryCount;
  cloud["historyDurableCount"] = durableHistoryCount;
  cloud["historyJournalHeadBytes"] = historyJournalHeadOffset;
  cloud["historyJournalBytes"] = historyJournalValidBytes;
  portEXIT_CRITICAL(&historyQueueMux);
  cloud["historyJournalReady"] = historyJournalReady;
  cloud["littleFsMountFailed"] = littleFsMountFailed;
  cloud["historyJournalStorageErrors"] = historyJournalStorageErrors;
  cloud["networkMinGapMs"] = CLOUD_NETWORK_MIN_GAP_MS;

  // 2026-08-23 telemetry (diagnostic only): reset-reason/checkpoint/heap/stack visibility
  // that previously existed only as a Serial print at boot, per the reboot investigation.
  JsonObject health = doc.createNestedObject("health");
  health["resetReason"] = resetReasonName(esp_reset_reason());
  health["lastCheckpointMain"] = lastCheckpoint;
  health["lastCheckpointBle"] = lastCheckpointBle;
  health["lastCheckpointCloud"] = lastCheckpointCloud;
  health["freeHeapNowBytes"] = ESP.getFreeHeap();
  health["minFreeHeapEverBytes"] = minFreeHeapEverBytes;
  // loopTask (WebServer + display render + touch + WiFi maintenance) was the ONLY task with
  // no stack telemetry, and it is the one running sensorDataJson()'s StaticJsonDocument<8192>
  // - 4KB of stack inside a web handler. Sampled from loop() itself and from the /data
  // handler after that document exists; see minLoopTaskStackFreeEverBytes.
  health["loopTaskStackHighWaterBytes"] = (uint32_t)uxTaskGetStackHighWaterMark(nullptr);
  health["loopTaskStackFreeMinEverBytes"] =
      minLoopTaskStackFreeEverBytes == UINT32_MAX ? 0 : minLoopTaskStackFreeEverBytes;
  health["loopTaskStackSizeBytes"] = TREEBEARD_LOOP_TASK_STACK_BYTES;
  health["largestFreeBlockBytes"] = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  // 2026-08-30: added while calibrating the snapshot uploader's contiguous-heap guard above -
  // largestFreeBlockBytes alone (MALLOC_CAP_8BIT, unrestricted) can't tell whether this board
  // has PSRAM inflating that number, or whether internal-only room is the real ceiling. Cheap,
  // diagnostic-only reads; not used in any guard/branch themselves.
  health["largestFreeBlockInternalBytes"] =
      heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  health["psramSizeBytes"] = ESP.getPsramSize();
  health["psramFreeBytes"] = ESP.getFreePsram();
  health["tlsAllocator"] = tlsAllocatorInPsram ? "psram" : "internal";
  // 2026-08-30 isolation test - see TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL's comment. Must read 0 for
  // the whole test run; a nonzero value here means the isolation isn't clean.
  health["touchSpiDiagnosticDisableAll"] = TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL;
  health["touchSpiTransactionCount"] = touchSpiTransactionCount;
  health["cloudUploadFreeHeapBeforeBytes"] = lastCloudUploadFreeHeapBeforeBytes;
  health["cloudUploadFreeHeapAfterBytes"] = lastCloudUploadFreeHeapAfterBytes;
  health["cloudConsecutiveUploadFailures"] = cloudConsecutiveUploadFailures;
#if TREEBEARD_ENABLE_BLE
  health["bleScanRecycles"] = bleScanRecycles;
#endif
#if TREEBEARD_ENABLE_BLE
  // 2026-08-31 diagnostic - see lastRadioSlotWasScanning's own comment (declared alongside
  // cloudRadioExclusive above).
  JsonObject radioSlot = health.createNestedObject("cloudRadioSlotDiag");
  radioSlot["atMs"] = lastRadioSlotAtMs;
  radioSlot["wasScanning"] = lastRadioSlotWasScanning;
  radioSlot["stillScanningAfterSettle"] = lastRadioSlotStillScanningAfterSettle;
  radioSlot["stopCallMs"] = lastRadioSlotStopCallMs;
#endif
  // 2026-08-31 diagnostic - see lastJournalWriteAtMs's own comment (declared alongside
  // historyJournalStorageErrors above). Times the LittleFS append that runs immediately
  // before each upload attempt's own connect, to test the flash-contention hypothesis in
  // DisplayCenter/docs/RECEIVER_CLOUD_UPLOAD_CONNECTION_REFUSED_2026-08-31.md.
  JsonObject journalWriteDiag = health.createNestedObject("cloudJournalWriteDiag");
  journalWriteDiag["atMs"] = lastJournalWriteAtMs;
  journalWriteDiag["durationMs"] = lastJournalWriteDurationMs;
  journalWriteDiag["records"] = lastJournalWriteRecords;
  journalWriteDiag["compacted"] = lastJournalCompactedThisWrite;
  journalWriteDiag["compactDurationMs"] = lastJournalCompactedThisWrite ? lastJournalCompactDurationMs : 0;
#if TREEBEARD_ENABLE_WIFI
  // 2026-09-02: dropped a `* sizeof(StackType_t)` that used to be here. It was a no-op, NOT
  // a bug: ESP-IDF's uxTaskGetStackHighWaterMark() already returns BYTES (its task.h says
  // "in bytes (as opposed to words in the standard FreeRTOS documentation)"), and this port
  // defines portSTACK_TYPE as uint8_t (xtensa/portmacro.h), so sizeof(StackType_t) == 1.
  // Removed only because it reads like a words->bytes conversion and invites exactly the
  // misdiagnosis it caused on 2026-09-02, when it was briefly believed to be inflating every
  // figure 4x. Reported values are unchanged. Measured margins from that session, and why
  // stack exhaustion was ruled out as the panic cause, are in
  // docs/RECEIVER_PANIC_STACK_RULED_OUT_2026-09-02.md - kept there rather than inlined here
  // because those numbers are specific to one build and workload and will drift.
  health["cloudTaskStackHighWaterBytes"] = cloudSyncTaskHandle != nullptr
      ? (uint32_t)uxTaskGetStackHighWaterMark(cloudSyncTaskHandle)
      : 0;
  health["cloudTaskStackSizeBytes"] = CLOUD_SYNC_TASK_STACK_BYTES;
#endif
#if TREEBEARD_ENABLE_BLE
  health["bleTaskStackHighWaterBytes"] = bleScanTaskHandle != nullptr
      ? (uint32_t)uxTaskGetStackHighWaterMark(bleScanTaskHandle)
      : 0;
  health["bleTaskStackSizeBytes"] = BLE_SCAN_TASK_STACK_BYTES;
#endif
  // Previous boot's RTC state, persisted once at the top of setup() before this boot
  // overwrote it - survives a full power loss, unlike the live lastCheckpoint* fields above.
  if (LittleFS.exists("/boot-record.json"))
  {
    File bootRecordFile = LittleFS.open("/boot-record.json", "r");
    if (bootRecordFile)
    {
      StaticJsonDocument<384> prevBoot;
      if (!deserializeJson(prevBoot, bootRecordFile))
      {
        JsonObject previousBoot = health.createNestedObject("previousBoot");
        previousBoot["resetReason"] = prevBoot["resetReason"].as<const char*>();
        previousBoot["wasIntentionalRestart"] = prevBoot["wasIntentionalRestart"].as<bool>();
        previousBoot["checkpointMain"] = prevBoot["prevCheckpointMain"].as<const char*>();
        previousBoot["checkpointBle"] = prevBoot["prevCheckpointBle"].as<const char*>();
        previousBoot["checkpointCloud"] = prevBoot["prevCheckpointCloud"].as<const char*>();
      }
      bootRecordFile.close();
    }
  }

#if TREEBEARD_ENABLE_WIFI
  IPAddress ip = wifiStationConnected ? WiFi.localIP() : WiFi.softAPIP();
  doc["networkMode"] = currentNetworkMode();
  doc["ip"] = ip.toString();
  doc["setupSsid"] = AP_SSID;
  doc["setupUrl"] = "http://192.168.4.1/app";
  doc["configuredSsid"] = configuredWifiSsid;
  doc["hasStoredWifiCredentials"] = storedWifiLoaded;
  doc["localOnly"] = wifiLocalOnly;
#else
  doc["networkMode"] = "offline";
  doc["ip"] = "0.0.0.0";
#endif

  JsonObject endpoints = doc.createNestedObject("endpoints");
  endpoints["app"] = "/app";
  endpoints["ui"] = "/ui";
  endpoints["data"] = "/data";
  endpoints["snapshot"] = "/snapshot";
  endpoints["device"] = "/device";
  endpoints["claim"] = "/claim";
  endpoints["configMeta"] = "/config-meta";
  endpoints["cloud"] = "/cloud";
  endpoints["wifi"] = "/wifi";
  endpoints["manifest"] = "/manifest.webmanifest";

  String output;
  serializeJson(doc, output);
  return output;
}

String claimInfoJson()
{
  StaticJsonDocument<768> doc;
  doc["receiverId"] = receiverId;
  doc["claimCode"] = receiverClaimCode;
  doc["name"] = "Project Treebeard Display";
  doc["build"] = TREEBEARD_BUILD_TAG;
#if TREEBEARD_ENABLE_WIFI
  doc["networkMode"] = currentNetworkMode();
  doc["ip"] = currentIpAddress().toString();
  doc["localOnly"] = wifiLocalOnly;
#else
  doc["networkMode"] = "offline";
  doc["ip"] = "0.0.0.0";
#endif
  doc["claimPath"] = "/claim";
  doc["appUrl"] = TREEBEARD_HOSTED_APP_URL;
  String claimUrl = TREEBEARD_HOSTED_APP_URL;
  claimUrl += "?rid=";
  claimUrl += receiverId;
  claimUrl += "&code=";
  claimUrl += receiverClaimCode;
  claimUrl += "&connect=1";
  doc["claimUrl"] = claimUrl;

  String output;
  serializeJson(doc, output);
  return output;
}
