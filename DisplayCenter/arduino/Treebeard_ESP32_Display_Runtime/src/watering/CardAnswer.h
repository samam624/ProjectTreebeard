// What each card says: the receiver's own answer for an MSV4 probe (SlopeLocal.h), else the cloud's last one, which is
// kept on flash across a restart. Also writes it for the phone page and the cloud.
#pragma once

bool copyAutoCalState(uint8_t sensorId, AutoCalState& destination)
{
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
  {
    return false;
  }
  portENTER_CRITICAL(&autoCalMux);
  destination = autoCal[sensorId];
  portEXIT_CRITICAL(&autoCalMux);
#if TREEBEARD_ENABLE_WIFI
  // MSV4 decisions are local. A cloud pull can update calibration,
  // but never supersede a local verdict with a replay of older readings.
  AutoCalState local;
  if (slopeLocalAnswer(sensorId, local)) destination = local;
#endif
  return true;
}

#if TREEBEARD_ENABLE_WIFI
// Whether copyAutoCalState() is showing the receiver's own answer for this sensor (for /data).
bool autoCalFromReceiver(uint8_t sensorId)
{
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID) return false;
  AutoCalState local;
  return slopeLocalAnswer(sensorId, local);
}
#endif

bool loadAutoCalCache()
{
  File file = LittleFS.open(AUTOCAL_CACHE_PATH, FILE_READ);
  if (!file)
  {
    return false;
  }
  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error || (doc["schema"] | 0) != 1)
  {
    return false;
  }

  AutoCalState restored[MAX_SENSOR_ID + 1];
  JsonArray ranges = doc["ranges"].as<JsonArray>();
  for (JsonObject row : ranges)
  {
    uint16_t sensorId = row["sensor"] | 0;
    if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
    {
      continue;
    }
    const int dry = row["dry"] | 0;
    const int wet = row["wet"] | 0;
    const bool ready = row["ready"] | false;
    restored[sensorId].ready = ready && dry >= 0 && wet > dry && wet <= 65535;
    restored[sensorId].dryBound = dry;
    restored[sensorId].wetBound = wet;
    restored[sensorId].dryBoundTrendingLower = row["trend"] | false;
    restored[sensorId].region = row["region"] | false;
    restored[sensorId].uncertain = row["unc"] | false;
    restored[sensorId].outOfSoil = row["out"] | false;
    restored[sensorId].verdict = (WaterVerdict)clampInt(row["verdict"] | 0, 0, (int)WaterVerdict::Overdue);
    restored[sensorId].waterLeft = (int16_t)clampInt(row["left"] | -1, -1, 100);
  }

  portENTER_CRITICAL(&autoCalMux);
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    autoCal[sensorId] = restored[sensorId];
  }
  portEXIT_CRITICAL(&autoCalMux);
  Serial.println("[Treebeard cloud] restored cached auto-calibration ranges");
  return true;
}

bool saveAutoCalCache()
{
  DynamicJsonDocument doc(2048);
  doc["schema"] = 1;
  JsonArray ranges = doc.createNestedArray("ranges");
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    AutoCalState learned;
    copyAutoCalState(sensorId, learned);
    JsonObject row = ranges.createNestedObject();
    row["sensor"] = sensorId;
    row["ready"] = learned.ready;
    row["dry"] = learned.dryBound;
    row["wet"] = learned.wetBound;
    row["trend"] = learned.dryBoundTrendingLower;
    row["region"] = learned.region;
    row["unc"] = learned.uncertain;
    row["out"] = learned.outOfSoil;
    if (learned.verdict != WaterVerdict::None)
    {
      row["verdict"] = (int)learned.verdict;
      row["left"] = learned.waterLeft;
    }
  }

  String nextJson;
  serializeJson(doc, nextJson);
  if (LittleFS.exists(AUTOCAL_CACHE_PATH))
  {
    File current = LittleFS.open(AUTOCAL_CACHE_PATH, FILE_READ);
    if (current)
    {
      String currentJson = current.readString();
      current.close();
      if (currentJson == nextJson)
      {
        return true;
      }
    }
  }

  File temp = LittleFS.open(AUTOCAL_CACHE_TEMP_PATH, FILE_WRITE);
  if (!temp)
  {
    return false;
  }
  const bool complete = temp.print(nextJson) == nextJson.length();
  temp.flush();
  temp.close();
  if (!complete)
  {
    LittleFS.remove(AUTOCAL_CACHE_TEMP_PATH);
    return false;
  }
  LittleFS.remove(AUTOCAL_CACHE_PATH);
  if (!LittleFS.rename(AUTOCAL_CACHE_TEMP_PATH, AUTOCAL_CACHE_PATH))
  {
    LittleFS.remove(AUTOCAL_CACHE_TEMP_PATH);
    return false;
  }
  return true;
}

// 2026-12-07: the cloud's soft failsafe for this sensor (AutoCalState::soonerThanUsual): its
// overdue colour is shown steady, without the blink (slotNeedsBlink() also skips the buzzer).
bool sensorSoonerThanUsual(uint16_t sensorId)
{
  AutoCalState learned;
  return sensorId > 0 && sensorId <= MAX_SENSOR_ID && copyAutoCalState(sensorId, learned) && learned.ready &&
         learned.soonerThanUsual;
}

// What a card says, for the phone page (/data) and the cloud's copy of it.
JsonObject writeAutoCal(JsonObject item, uint8_t sensorId, bool msv4)
{
  AutoCalState learned;
  copyAutoCalState(sensorId, learned);
  JsonObject out = item.createNestedObject("autoCal");
  out["ready"] = learned.ready;
  if (learned.verdict != WaterVerdict::None)
  {
    out["verdict"] = learned.verdict == WaterVerdict::Ok ? "ok" : learned.verdict == WaterVerdict::WaterNow ? "water now" : "overdue";
    if (learned.waterLeft >= 0) out["waterLeft"] = learned.waterLeft;
  }
  out["dryBound"] = learned.dryBound;
  out["wetBound"] = learned.wetBound;
  out["daysSinceLastWatering"] = learned.daysSinceLastWatering;
  out["lastWateredAtMs"] = learned.lastWateredAtMs;
  out["dryBoundTrendingLower"] = learned.dryBoundTrendingLower;
  out["region"] = learned.region;
  out["uncertain"] = learned.uncertain;
  out["outOfSoil"] = learned.outOfSoil;
  out["soonerThanUsual"] = learned.soonerThanUsual;
#if TREEBEARD_ENABLE_WIFI
  if (msv4)
  {
    portENTER_CRITICAL(&temperatureCompensationMux);
    const uint8_t line = cardWaterLinePercent[sensorId];
    const bool timer = cardWaterDays[sensorId] != 0;
    portEXIT_CRITICAL(&temperatureCompensationMux);
    if (!timer) out["waterLeftLine"] = water_left::threshold(line);
  }
#endif
  return out;
}
