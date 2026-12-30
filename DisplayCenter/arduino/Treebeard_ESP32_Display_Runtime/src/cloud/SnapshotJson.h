// What an upload says: a full snapshot (settings, latest readings, queued history), or the smaller history batch that is
// written out piece by piece while it is sent.
#pragma once

// The 24 packed sweep bytes as 48 lower-case hex digits, NUL-terminated.
static void msv4SweepHex(const uint8_t* sweep, char* out)
{
  static const char digits[] = "0123456789abcdef";
  for (size_t i = 0; i < MSV4_SWEEP_POINT_BYTES; i++)
  {
    out[2 * i] = digits[sweep[i] >> 4];
    out[2 * i + 1] = digits[sweep[i] & 0x0F];
  }
  out[2 * MSV4_SWEEP_POINT_BYTES] = '\0';
}

// The sweep goes out only while it is younger than MSV4_SWEEP_MAX_AGE_MS.
static inline bool msv4SweepSendable(bool valid, uint32_t atMs, uint32_t nowMs)
{
  return valid && (uint32_t)(nowMs - atMs) <= MSV4_SWEEP_MAX_AGE_MS;
}

// sweep is non-null only for the latest-value cache (latestPlants), never for history rows.
static void appendMsv4RawJson(String& output, uint32_t packed, uint8_t fitRmsE4, uint8_t cpDeciPf,
                              bool dieTempValid, int16_t dieTempQuarterC,
                              const uint8_t* sweep = nullptr, uint32_t sweepWake = 0, uint32_t sweepAgeMs = 0)
{
  output += F(",\"msv4\":{\"cmDeciPf\":");
  output += msv4CmDeciPf(packed);
  output += F(",\"fitRmsE4\":");
  output += fitRmsE4;
  if (msv4CdCentiPf(packed) != 0)
  {
    output += F(",\"cdCentiPf\":");
    output += msv4CdCentiPf(packed);
  }
  if (cpDeciPf != 0)
  {
    output += F(",\"cpDeciPf\":");
    output += cpDeciPf;
  }
  if (dieTempValid)
  {
    output += F(",\"dieTempQuarterC\":");
    output += dieTempQuarterC;
  }
  if (sweep != nullptr)
  {
    char hex[2 * MSV4_SWEEP_POINT_BYTES + 1];
    msv4SweepHex(sweep, hex);
    output += F(",\"sweep\":{\"wake\":");
    output += (unsigned long)sweepWake;
    output += F(",\"ageMs\":");
    output += (unsigned long)sweepAgeMs;
    output += F(",\"hex\":\"");
    output += hex;
    output += F("\"}");
  }
  output += '}';
}

// The history-record form: the die temperature comes out of the rawMoistureKHz slot and the
// residual out of the top byte of rawFdcCounts. Cp is not kept in history.
static void appendMsv4HistoryRawJson(String& output, uint32_t packed, uint16_t encodedDieTemp,
                                     uint32_t rawFdcCounts)
{
  int16_t dieTempQuarterC = 0;
  const bool dieTempValid = msv4DecodeDieTemp(encodedDieTemp, dieTempQuarterC);
  appendMsv4RawJson(output, packed, (uint8_t)(rawFdcCounts >> 24), 0, dieTempValid, dieTempQuarterC);
}

String historyOutboxPrefixJson(uint32_t serializedAtMs)
{
  size_t seenSensors = 0;
  size_t sweeps = 0;
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    SensorReading reading;
    if (copySensorReading(sensorId, reading) && reading.seen)
    {
      seenSensors++;
      if (reading.msv4 && msv4SweepSendable(reading.msv4SweepValid, reading.msv4SweepAtMs, serializedAtMs))
      {
        sweeps++;
      }
    }
  }

  // Only the receiver metadata and latest-value cache are retained as one String. History
  // rows are emitted by HistoryOutboxStream below, one bounded row at a time. A raw sweep
  // adds at most 96 characters.
  String output;
  if (!output.reserve(512 + seenSensors * 560 + sweeps * 96))
  {
    Serial.println("[Treebeard cloud] could not reserve compact history prefix");
    return "";
  }
  output += F("{\"receiverId\":\"");
  output += receiverId;
  output += F("\",\"claimCode\":\"");
  output += receiverClaimCode;
  output += F("\",\"build\":\"");
  output += TREEBEARD_BUILD_TAG;
  output += F("\",\"sentAtMs\":");
  output += (unsigned long)serializedAtMs;
  output += F(",\"historyOnly\":true,\"latestPlants\":[");

  bool firstPlant = true;
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    SensorReading reading;
    if (!copySensorReading(sensorId, reading) || !reading.seen)
    {
      continue;
    }
    if (!firstPlant) output += ',';
    firstPlant = false;
    output += F("{\"sensor\":");
    output += sensorId;
    output += F(",\"wake\":");
    output += (unsigned long)reading.wake;
    output += F(",\"moisture\":");
    output += reading.moisture;
    output += F(",\"measuredMoisture\":");
    output += reading.measuredMoisture;
    output += F(",\"moistureScale\":");
    output += moistureScaleVersion(reading.wideRaw, reading.caplessTank, reading.msv4);
    if (reading.batteryPercent != BATTERY_UNKNOWN)
    {
      output += F(",\"batteryPercent\":");
      output += reading.batteryPercent;
    }
    output += F(",\"rssi\":");
    output += reading.rssi;
    output += F(",\"ageMs\":");
    output += (unsigned long)(serializedAtMs - reading.lastSeenMs);
    // 2026-12-11 review: the full snapshot sends these three and the compact one did not, so a
    // probe sending only failed measurements kept looking fresh in the cloud after a compact upload
    // (ageMs moves on a failed packet; the merge keeps the stored fields the compact row omits).
    if (reading.moistureSeen)
    {
      output += F(",\"moistureAgeMs\":");
      // A reading copied after serializedAtMs was taken is newer than it: age 0, not ~49 days.
      const int32_t moistureAgeMs = (int32_t)(serializedAtMs - reading.lastMoistureMs);
      output += (unsigned long)(moistureAgeMs > 0 ? moistureAgeMs : 0);
    }
    output += F(",\"sensorFault\":");
    output += reading.sensorFault ? F("true") : F("false");
    output += F(",\"moistureStale\":");
    output += moistureStale(&reading) ? F("true") : F("false");
    if (reading.wideRaw)
    {
      output += F(",\"temperatureCompensation\":{\"valid\":");
      output += reading.temperatureCompensationValid ? F("true") : F("false");
      output += F(",\"mode\":\"");
      output += temperatureCompensationModeName(reading.temperatureCompensationConfiguredMode);
      output += F("\",\"effectiveMode\":\"");
      output += temperatureCompensationModeName(reading.temperatureCompensationEffectiveMode);
      output += F("\",\"confidencePercent\":");
      output += reading.temperatureCompensationConfidencePercent;
      output += F(",\"modelVersion\":");
      output += reading.temperatureCompensationModelVersion;
      output += F(",\"gainPerC\":");
      output += String(reading.temperatureCompensationGainPerC, 6);
      output += F(",\"referenceC\":");
      output += String(reading.temperatureCompensationReferenceC, 2);
      output += F(",\"epoch\":");
      output += reading.temperatureCompensationEpoch;
      if (reading.temperatureCompensationValid)
      {
        output += F(",\"logRatioPpm\":");
        output += reading.temperatureCompensatedLogRatioPpm;
        output += F(",\"equivalentMoisture\":");
        output += reading.temperatureCompensatedEquivalentMoisture;
      }
      output += '}';
    }
    if (reading.hasRaw)
    {
      if (reading.wideRaw)
      {
        output += F(",\"raw\":{\"fdcCounts\":");
        output += (unsigned long)reading.rawFdcCounts;
        if (reading.hasMsv3Diagnostics)
        {
          if (reading.boardTempValid)
          {
            output += F(",\"boardTempQuarterC\":");
            output += reading.rawBoardTempQuarterC;
          }
          if (reading.bareTankValid)
          {
            output += F(",\"bareTankFdcCounts\":");
            output += (unsigned long)reading.rawBareTankFdcCounts;
          }
          if (reading.caplessTank) output += F(",\"caplessTank\":true");
          output += F(",\"tankPhase\":");
          output += reading.tankPhase;
          if (reading.msv4)
          {
            const bool sendSweep =
                msv4SweepSendable(reading.msv4SweepValid, reading.msv4SweepAtMs, serializedAtMs);
            appendMsv4RawJson(output, reading.rawBareTankFdcCounts, reading.msv4FitRmsE4,
                              reading.msv4CpDeciPf, reading.msv4DieTempValid,
                              reading.msv4DieTempQuarterC, sendSweep ? reading.msv4Sweep : nullptr,
                              reading.msv4SweepWake, serializedAtMs - reading.msv4SweepAtMs);
          }
        }
      }
      else
      {
        output += F(",\"raw\":{\"moistureKHz\":");
        output += reading.rawMoistureKHz;
      }
      output += F(",\"batteryMv\":");
      output += reading.rawBatteryMv;
      output += F(",\"charging\":");
      output += reading.rawCharging ? F("true") : F("false");
      output += '}';
    }
    output += '}';
  }

  output += F("],\"historyBatch\":[");
  return output;
}

void appendHistoryOutboxRowJson(String& output, const PendingHistoryReading& pending,
                                uint32_t serializedAtMs, bool prependComma)
{
  if (prependComma) output += ',';
  char observationId[24];
  snprintf(observationId, sizeof(observationId), "%08lX-%08lX",
           (unsigned long)pending.bootId, (unsigned long)pending.sequence);
  output += F("{\"observationId\":\"");
  output += observationId;
  output += F("\",\"queuedAgeMs\":");
  output += pending.bootId == historyQueueBootId
      ? (unsigned long)(serializedAtMs - pending.capturedMs)
      : 0UL;
  if (pending.observedAtMs != 0)
  {
    char observedAtText[24];
    snprintf(observedAtText, sizeof(observedAtText), "%llu",
             (unsigned long long)pending.observedAtMs);
    output += F(",\"observedAtMs\":");
    output += observedAtText;
  }
  output += F(",\"sensor\":");
  output += pending.sensorId;
  output += F(",\"wake\":");
  output += (unsigned long)pending.wake;
  output += F(",\"moisture\":");
  output += pending.moisture;
  output += F(",\"measuredMoisture\":");
  output += pending.measuredMoisture;
  output += F(",\"moistureScale\":");
  output += pending.moistureScale;
  if (pending.batteryPercent != BATTERY_UNKNOWN)
  {
    output += F(",\"batteryPercent\":");
    output += pending.batteryPercent;
  }
  output += F(",\"rssi\":");
  output += pending.rssi;
  output += F(",\"ageMs\":0");
  int32_t compensatedLogRatioPpm = 0;
  // An MSV4 row keeps its die temperature in this slot (msv4EncodeDieTemp()), not a log ratio.
  if (pending.wideRaw && pending.moistureScale != MSV4_MOISTURE_SCALE_VERSION &&
      decodeTemperatureCompensatedLogRatioPpm(pending.rawMoistureKHz, compensatedLogRatioPpm))
  {
    output += F(",\"temperatureCompensatedLogRatioPpm\":");
    output += compensatedLogRatioPpm;
    output += F(",\"temperatureCompensationModelVersion\":");
    output += TEMPERATURE_COMPENSATION_MODEL_VERSION;
  }
  if (pending.hasRaw)
  {
    if (pending.wideRaw)
    {
      output += F(",\"raw\":{\"fdcCounts\":");
      output += (unsigned long)historyFdcCountsField(pending.rawFdcCounts, pending.moistureScale);
      if (pending.hasMsv3Diagnostics)
      {
        if (pending.boardTempValid)
        {
          output += F(",\"boardTempQuarterC\":");
          output += pending.rawBoardTempQuarterC;
        }
        if (pending.bareTankValid)
        {
          output += F(",\"bareTankFdcCounts\":");
          output += (unsigned long)pending.rawBareTankFdcCounts;
        }
        if (pending.moistureScale == MSV3_CAPLESS_MOISTURE_SCALE_VERSION)
          output += F(",\"caplessTank\":true");
        output += F(",\"tankPhase\":");
        output += pending.tankPhase;
        if (pending.moistureScale == MSV4_MOISTURE_SCALE_VERSION)
          appendMsv4HistoryRawJson(output, pending.rawBareTankFdcCounts, pending.rawMoistureKHz,
                                     pending.rawFdcCounts);
      }
    }
    else
    {
      output += F(",\"raw\":{\"moistureKHz\":");
      output += pending.rawMoistureKHz;
    }
    output += F(",\"batteryMv\":");
    output += pending.rawBatteryMv;
    output += F(",\"charging\":");
    output += pending.rawCharging ? F("true") : F("false");
    output += '}';
  }
  output += '}';
}

// Pull-based JSON body used by HTTPClient::sendRequest(Stream*, size). The prefix is small
// (receiver metadata plus at most 16 latest values); every history row reuses rowChunk_'s
// single bounded allocation. This keeps the maximum contiguous payload allocation roughly
// constant as the batch grows, while still providing Content-Length to the Edge Function.
class HistoryOutboxStream : public Stream
{
public:
  HistoryOutboxStream(const String& prefix, const PendingHistoryReading* historyBatch,
                      size_t historyCount, uint32_t serializedAtMs)
      : prefix_(prefix), historyBatch_(historyBatch), historyCount_(historyCount),
        serializedAtMs_(serializedAtMs)
  {
    valid_ = prefix_.length() > 0 && historyBatch_ != nullptr && historyCount_ > 0 &&
             rowChunk_.reserve(HISTORY_JSON_BYTES_PER_ROW + 32);
    totalBytes_ = prefix_.length() + 2; // closing "]}"
    for (size_t i = 0; valid_ && i < historyCount_; i++)
    {
      rowChunk_ = "";
      appendHistoryOutboxRowJson(rowChunk_, historyBatch_[i], serializedAtMs_, i > 0);
      valid_ = rowChunk_.endsWith("}");
      totalBytes_ += rowChunk_.length();
    }
    resetReader();
  }

  bool valid() const { return valid_; }
  size_t contentLength() const { return valid_ ? totalBytes_ : 0; }

  int available() override
  {
    if (!valid_ || emittedBytes_ >= totalBytes_) return 0;
    size_t remaining = totalBytes_ - emittedBytes_;
    return remaining > (size_t)INT_MAX ? INT_MAX : (int)remaining;
  }

  int read() override
  {
    uint8_t byte = 0;
    return readBytes(&byte, 1) == 1 ? byte : -1;
  }

  int peek() override
  {
    if (!ensureReadableSegment()) return -1;
    if (section_ == PREFIX) return (uint8_t)prefix_[prefixOffset_];
    if (section_ == ROWS) return (uint8_t)rowChunk_[rowOffset_];
    return (uint8_t)closing_[closingOffset_];
  }

  size_t readBytes(uint8_t* buffer, size_t length) override
  {
    if (buffer == nullptr || length == 0 || !valid_) return 0;
    size_t copied = 0;
    while (copied < length && ensureReadableSegment())
    {
      const char* source = nullptr;
      size_t availableBytes = 0;
      if (section_ == PREFIX)
      {
        source = prefix_.c_str() + prefixOffset_;
        availableBytes = prefix_.length() - prefixOffset_;
      }
      else if (section_ == ROWS)
      {
        source = rowChunk_.c_str() + rowOffset_;
        availableBytes = rowChunk_.length() - rowOffset_;
      }
      else
      {
        source = closing_ + closingOffset_;
        availableBytes = 2 - closingOffset_;
      }
      const size_t take = min(length - copied, availableBytes);
      memcpy(buffer + copied, source, take);
      copied += take;
      emittedBytes_ += take;
      if (section_ == PREFIX) prefixOffset_ += take;
      else if (section_ == ROWS) rowOffset_ += take;
      else closingOffset_ += take;
    }
    return copied;
  }

  size_t write(uint8_t) override { return 0; }

private:
  enum Section : uint8_t { PREFIX, ROWS, CLOSING, DONE };
  const String& prefix_;
  const PendingHistoryReading* historyBatch_ = nullptr;
  size_t historyCount_ = 0;
  uint32_t serializedAtMs_ = 0;
  String rowChunk_;
  size_t totalBytes_ = 0;
  size_t emittedBytes_ = 0;
  size_t prefixOffset_ = 0;
  size_t historyIndex_ = 0;
  size_t rowOffset_ = 0;
  size_t closingOffset_ = 0;
  Section section_ = PREFIX;
  bool valid_ = false;
  static constexpr char closing_[3] = "]}";

  void resetReader()
  {
    emittedBytes_ = 0;
    prefixOffset_ = 0;
    historyIndex_ = 0;
    rowOffset_ = 0;
    closingOffset_ = 0;
    rowChunk_ = "";
    section_ = PREFIX;
  }

  bool ensureReadableSegment()
  {
    while (valid_ && section_ != DONE)
    {
      if (section_ == PREFIX)
      {
        if (prefixOffset_ < prefix_.length()) return true;
        section_ = ROWS;
      }
      else if (section_ == ROWS)
      {
        if (rowOffset_ < rowChunk_.length()) return true;
        if (historyIndex_ >= historyCount_)
        {
          section_ = CLOSING;
          continue;
        }
        rowChunk_ = "";
        appendHistoryOutboxRowJson(rowChunk_, historyBatch_[historyIndex_],
                                   serializedAtMs_, historyIndex_ > 0);
        historyIndex_++;
        rowOffset_ = 0;
        if (!rowChunk_.endsWith("}"))
        {
          valid_ = false;
          return false;
        }
      }
      else if (section_ == CLOSING)
      {
        if (closingOffset_ < 2) return true;
        section_ = DONE;
      }
    }
    return false;
  }
};

constexpr char HistoryOutboxStream::closing_[3];

String historyOutboxJson(const PendingHistoryReading* historyBatch, size_t historyCount)
{
  const uint32_t serializedAtMs = millis();
  String output = historyOutboxPrefixJson(serializedAtMs);
  if (output.length() == 0 ||
      !output.reserve(output.length() + historyCount * HISTORY_JSON_BYTES_PER_ROW + 2))
  {
    return "";
  }
  for (size_t i = 0; historyBatch != nullptr && i < historyCount; i++)
  {
    appendHistoryOutboxRowJson(output, historyBatch[i], serializedAtMs, i > 0);
  }
  output += F("]}");
  return output;
}

String snapshotJsonWithHistory(const PendingHistoryReading* historyBatch, size_t historyCount)
{
  // Keep the ArduinoJson document limited to the already-proven latest-state snapshot.
  // Queue rows are numeric plus a generated hex ID, so they are appended below after
  // serialization. Building 32 nested JsonObjects here required a ~30KB temporary heap
  // allocation immediately before TLS connect and caused repeat connections to fail on
  // the non-PSRAM build even though total free heap remained adequate.
  DynamicJsonDocument doc(18432);
  const uint32_t serializedAtMs = millis();
  doc["receiverId"] = receiverId;
  doc["claimCode"] = receiverClaimCode;
  doc["build"] = TREEBEARD_BUILD_TAG;
  doc["sentAtMs"] = serializedAtMs;

  JsonObject config = doc.createNestedObject("config");
  config["schema"] = 1;
  config["version"] = uiConfigVersion;
  config["updatedMs"] = uiUpdatedMs;
  config["updatedBy"] = uiUpdatedBy;
#if TREEBEARD_ENABLE_WIFI
  File uiFile = LittleFS.open(UI_PATH, "r");
  if (uiFile)
  {
    DynamicJsonDocument uiDoc(4096);
    DeserializationError uiError = deserializeJson(uiDoc, uiFile);
    uiFile.close();
    if (!uiError)
    {
      config["title"] = uiDoc["title"] | DEFAULT_UI_TITLE;
      JsonArray sourceCards = uiDoc["cards"].as<JsonArray>();
      if (!sourceCards.isNull())
      {
        JsonArray configCards = config.createNestedArray("cards");
        for (JsonVariant cardValue : sourceCards)
        {
          JsonObject card = cardValue.as<JsonObject>();
          if (card.isNull())
          {
            continue;
          }

          JsonObject item = configCards.createNestedObject();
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
            plant = "Plant";
          }
          item["sensor"] = card["sensor"] | 0;
          item["plant"] = plant;
          item["art"] = card["art"] | "sprout_pot";
          // As typed in Setup. The hosted page looks it up in its own copy of the list, like the receiver's page.
          const char* plantType = firstString(card, "plantType");
          if (plantType != nullptr) item["plantType"] = plantType;
          JsonObject sourceMoisture = card["moisture"].as<JsonObject>();
          int dry = card["dry"] | 120;
          int wet = card["wet"] | 175;
          bool autoCalEnabled = false;
          float waterLine = 0;
          float waterDays = 0;
          const char* temperatureCompensationSetting = "learning";
          if (!sourceMoisture.isNull())
          {
            dry = sourceMoisture["dry"] | dry;
            wet = sourceMoisture["wet"] | wet;
            autoCalEnabled = sourceMoisture["auto"] | false;
            waterLine = sourceMoisture["waterLine"] | 0.0f;
            waterDays = sourceMoisture["waterDays"] | 0.0f;
            temperatureCompensationSetting =
                sourceMoisture["temperatureCompensation"] | "learning";
          }
          JsonObject moisture = item.createNestedObject("moisture");
          moisture["dry"] = dry;
          moisture["wet"] = wet;
          moisture["auto"] = autoCalEnabled;
          moisture["temperatureCompensation"] = temperatureCompensationSetting;
          if (isfinite(waterLine) && waterLine > 0) moisture["waterLine"] = waterLine;
          if (isfinite(waterDays) && waterDays > 0) moisture["waterDays"] = waterDays;
        }
      }
    }
  }
#endif

  DisplaySettings reportedDisplay;
  portENTER_CRITICAL(&displaySettingsMux);
  reportedDisplay = displaySettings;
  portEXIT_CRITICAL(&displaySettingsMux);
  JsonObject display = doc.createNestedObject("display");
  display["brightnessPercent"] = reportedDisplay.brightnessPercent;
  display["effectiveBrightnessPercent"] = reportedDisplay.screenOn ? reportedDisplay.brightnessPercent : 0;
  display["screenOn"] = reportedDisplay.screenOn;
  display["settingsVersion"] = reportedDisplay.version;
  display["pendingCloudUpdate"] = reportedDisplay.pendingCloudUpdate;
  display["updatedBy"] = reportedDisplay.updatedBy;
  display["touchReady"] = touchReady;
  display["touchCalibrated"] = touchCalibration.valid;

  JsonObject network = doc.createNestedObject("network");
#if TREEBEARD_ENABLE_WIFI
  network["mode"] = currentNetworkMode();
  network["ip"] = currentIpAddress().toString();
  network["rssi"] = wifiStationConnected ? WiFi.RSSI() : 0;
  network["localOnly"] = wifiLocalOnly;
#else
  network["mode"] = "offline";
  network["ip"] = "0.0.0.0";
  network["rssi"] = 0;
#endif

  JsonArray plants = doc.createNestedArray("plants");
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    SensorReading r;
    copySensorReading(sensorId, r);
    if (!r.seen)
    {
      continue;
    }

    JsonObject item = plants.createNestedObject();
    item["sensor"] = sensorId;
    item["wake"] = r.wake;
    // The cloud latest snapshot should render the same clean value as the receiver,
    // while receiver-snapshot stores measuredMoisture in the original history series.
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
    }
    item["sensorFault"] = r.sensorFault;
    item["moistureStale"] = moistureStale(&r);
    item["received"] = r.received;
    item["missedTotal"] = r.missedTotal;

    // Preserve the original probe wire value in the cloud snapshot/history as well as
    // locally under /data. The display transform can then be revised or audited without
    // throwing away any FDC/oscillator resolution.
    if (r.hasRaw)
    {
      JsonObject rawItem = item.createNestedObject("raw");
      if (r.wideRaw)
      {
        rawItem["fdcCounts"] = r.rawFdcCounts;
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
            if (msv4SweepSendable(r.msv4SweepValid, r.msv4SweepAtMs, serializedAtMs))
            {
              char hex[2 * MSV4_SWEEP_POINT_BYTES + 1];
              msv4SweepHex(r.msv4Sweep, hex);
              JsonObject sweepItem = msv4Item.createNestedObject("sweep");
              sweepItem["wake"] = r.msv4SweepWake;
              sweepItem["ageMs"] = (uint32_t)(serializedAtMs - r.msv4SweepAtMs);
              sweepItem["hex"] = String(hex);   // a String is always copied; hex is a local buffer
            }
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

    // Same cached auto-calibration snapshot sensorDataJson() sends to the local /data
    // endpoint - without this, the cloud (and therefore the Netlify dashboard) has no way
    // to know a sensor is auto-calibrated, and falls back to the static manual/preset
    // dry/wet bounds even when the display itself is using learned ones.
    writeAutoCal(item, sensorId, r.msv4);
  }

  if (doc.overflowed())
  {
    Serial.println("[Treebeard cloud] snapshot JSON capacity exceeded; retaining history queue");
    return "";
  }

  String output;
  serializeJson(doc, output);
  // Presence of historyBatch (even when empty) tells the cloud this receiver supports
  // lossless event ingestion. All appended string content is fixed JSON syntax, integers,
  // or our own hexadecimal observation ID, so no untrusted string escaping is bypassed.
  if (output.length() == 0 || output[output.length() - 1] != '}' ||
      !output.reserve(output.length() + historyCount * HISTORY_JSON_BYTES_PER_ROW + 24))
  {
    Serial.println("[Treebeard cloud] could not reserve history batch payload");
    return "";
  }
  output.remove(output.length() - 1);
  output += F(",\"historyBatch\":[");
  for (size_t i = 0; historyBatch != nullptr && i < historyCount; i++)
  {
    const PendingHistoryReading& pending = historyBatch[i];
    if (i > 0) output += ',';
    char observationId[24];
    snprintf(observationId, sizeof(observationId), "%08lX-%08lX",
             (unsigned long)pending.bootId, (unsigned long)pending.sequence);
    output += F("{\"observationId\":\"");
    output += observationId;
    output += F("\",\"queuedAgeMs\":");
    output += pending.bootId == historyQueueBootId
        ? (unsigned long)(serializedAtMs - pending.capturedMs)
        : 0UL;
    if (pending.observedAtMs != 0)
    {
      char observedAtText[24];
      snprintf(observedAtText, sizeof(observedAtText), "%llu",
               (unsigned long long)pending.observedAtMs);
      output += F(",\"observedAtMs\":");
      output += observedAtText;
    }
    output += F(",\"sensor\":");
    output += pending.sensorId;
    output += F(",\"wake\":");
    output += (unsigned long)pending.wake;
    output += F(",\"moisture\":");
    output += pending.moisture;
    output += F(",\"measuredMoisture\":");
    output += pending.measuredMoisture;
    output += F(",\"moistureScale\":");
    output += pending.moistureScale;
    if (pending.batteryPercent != BATTERY_UNKNOWN)
    {
      output += F(",\"batteryPercent\":");
      output += pending.batteryPercent;
    }
    output += F(",\"rssi\":");
    output += pending.rssi;
    output += F(",\"ageMs\":0");
    int32_t compensatedLogRatioPpm = 0;
    // An MSV4 row keeps its die temperature in this slot (msv4EncodeDieTemp()), not a log ratio.
    if (pending.wideRaw && pending.moistureScale != MSV4_MOISTURE_SCALE_VERSION &&
        decodeTemperatureCompensatedLogRatioPpm(pending.rawMoistureKHz,
                                                 compensatedLogRatioPpm))
    {
      output += F(",\"temperatureCompensatedLogRatioPpm\":");
      output += compensatedLogRatioPpm;
      output += F(",\"temperatureCompensationModelVersion\":");
      output += TEMPERATURE_COMPENSATION_MODEL_VERSION;
    }
    if (pending.hasRaw)
    {
      if (pending.wideRaw)
      {
        output += F(",\"raw\":{\"fdcCounts\":");
        output += (unsigned long)historyFdcCountsField(pending.rawFdcCounts, pending.moistureScale);
        if (pending.hasMsv3Diagnostics)
        {
          if (pending.boardTempValid)
          {
            output += F(",\"boardTempQuarterC\":");
            output += pending.rawBoardTempQuarterC;
          }
        if (pending.bareTankValid)
        {
          output += F(",\"bareTankFdcCounts\":");
          output += (unsigned long)pending.rawBareTankFdcCounts;
        }
        if (pending.moistureScale == MSV3_CAPLESS_MOISTURE_SCALE_VERSION)
          output += F(",\"caplessTank\":true");
          output += F(",\"tankPhase\":");
          output += pending.tankPhase;
          if (pending.moistureScale == MSV4_MOISTURE_SCALE_VERSION)
            appendMsv4HistoryRawJson(output, pending.rawBareTankFdcCounts, pending.rawMoistureKHz,
                                     pending.rawFdcCounts);
        }
      }
      else
      {
        output += F(",\"raw\":{\"moistureKHz\":");
        output += pending.rawMoistureKHz;
      }
      output += F(",\"batteryMv\":");
      output += pending.rawBatteryMv;
      output += F(",\"charging\":");
      output += pending.rawCharging ? F("true") : F("false");
      output += '}';
    }
    output += '}';
  }
  output += F("]}");
  return output;
}

String snapshotJson()
{
  return snapshotJsonWithHistory(nullptr, 0);
}
