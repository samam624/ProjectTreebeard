// /ui.json: the title, the theme, the grid and one card per plant. Changed from the phone page or by the cloud.
#pragma once

// The title a receiver shows until someone names it (maintainer, 2026-12-08).
const char DEFAULT_UI_TITLE[] = "Plant Monitoring Center";
const char LOCAL_CONFIG_SOURCE[] = "receiver-local";

uint32_t uiConfigVersion = 0;
uint32_t uiUpdatedMs = 0;
char uiUpdatedBy[24] = "unknown";

void cacheUiMetadata(JsonVariantConst meta)
{
  uiConfigVersion = meta["version"] | 0;
  uiUpdatedMs = meta["updatedMs"] | 0;
  const char* updatedBy = meta["updatedBy"] | "unknown";
  strlcpy(uiUpdatedBy, updatedBy, sizeof(uiUpdatedBy));
}

// What the watering rules and the beacon need to know about each card. SlopeLocal.h works an MSV4 plant's answer out again
// within a few seconds of a change here.
void cacheCardSettings(JsonVariantConst config)
{
  cacheTemperatureCompensationModes(config);
  BeaconCardMode nextCards[MAX_SENSOR_ID + 1] = {};
  uint8_t nextLines[MAX_SENSOR_ID + 1] = {};
  uint8_t nextDays[MAX_SENSOR_ID + 1] = {};
  for (JsonObjectConst card : config["cards"].as<JsonArrayConst>())
  {
    const int sensorId = card["sensor"] | 0;
    if (sensorId < 1 || sensorId > MAX_SENSOR_ID) continue;
    JsonObjectConst moisture = card["moisture"].as<JsonObjectConst>();
    // If several cards show this sensor, any auto card can display WATER NOW.
    if (moisture["auto"] | false) nextCards[sensorId] = BeaconCardMode::Auto;
    else if (nextCards[sensorId] == BeaconCardMode::Absent) nextCards[sensorId] = BeaconCardMode::Manual;
    // Several cards on one probe: the first card that sets a line wins.
    const float line = moisture["waterLine"] | 0.0f;
    if (nextLines[sensorId] == 0 && isfinite(line) && line > 0)
    {
      nextLines[sensorId] = (uint8_t)lroundf(constrain(line, (float)WATER_LINE_MIN_PERCENT, (float)WATER_LINE_MAX_PERCENT));
    }
    // The watering timer, the same way: the first card that sets one wins. Rounded like slope.ts waterDaysOf.
    const float days = moisture["waterDays"] | 0.0f;
    if (nextDays[sensorId] == 0 && isfinite(days) && days > 0)
    {
      nextDays[sensorId] = (uint8_t)constrain((long)floorf(days + 0.5f), (long)WATER_DAYS_MIN, (long)WATER_DAYS_MAX);
    }
  }
  portENTER_CRITICAL(&cardSettingsMux);
  memcpy(beaconCardModes, nextCards, sizeof(nextCards));
  memcpy(cardWaterLinePercent, nextLines, sizeof(nextLines));
  memcpy(cardWaterDays, nextDays, sizeof(nextDays));
  portEXIT_CRITICAL(&cardSettingsMux);
}

// Once, from setup(). Without a readable file every card has the default settings.
void loadCardSettings()
{
  DynamicJsonDocument doc(12288);
  File file = LittleFS.open(UI_PATH, FILE_READ);
  if (file)
  {
    if (deserializeJson(doc, file)) doc.clear();
    file.close();
  }
  cacheCardSettings(doc.as<JsonVariantConst>());
}

void ensureDefaultUi()
{
  if (LittleFS.exists(UI_PATH))
  {
    return;
  }

  writeTextFileAtomically(UI_PATH, UI_BOOT_TEMP_PATH,
    "{"
    "\"_meta\":{\"schema\":1,\"version\":1,\"updatedMs\":0,\"updatedBy\":\"factory-default\"},"
    "\"title\":\"Plant Monitoring Center\","
    "\"staleSeconds\":3900,"
    "\"rotation\":1,"
    "\"theme\":{\"background\":\"#0E141B\",\"surface\":\"#17212B\",\"text\":\"#F5F7FA\",\"muted\":\"#8FA3AD\",\"accent\":\"#20C997\",\"warning\":\"#FFB020\",\"danger\":\"#FF5A5F\"},"
    "\"layout\":{\"type\":\"grid\",\"orientation\":\"landscape\",\"columns\":4,\"rows\":2,\"gap\":6,\"padding\":6},"
    "\"cards\":["
    "{\"sensor\":1,\"plant\":\"Basil\",\"art\":\"sprout_pot\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":2,\"plant\":\"Mint\",\"art\":\"cup_plant\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":3,\"plant\":\"Thyme\",\"art\":\"wide_planter\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":4,\"plant\":\"Sage\",\"art\":\"sprout_pot\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":5,\"plant\":\"Rosemary\",\"art\":\"wide_planter\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":6,\"plant\":\"Oregano\",\"art\":\"cup_plant\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":7,\"plant\":\"Parsley\",\"art\":\"sprout_pot\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}},"
    "{\"sensor\":8,\"plant\":\"Cilantro\",\"art\":\"cactus_cluster\",\"moisture\":{\"dry\":120,\"wet\":175,\"temperatureCompensation\":\"learning\"}}"
    "]"
    "}"
  );
}

void ensureUiMetadata()
{
  File file = LittleFS.open(UI_PATH, "r");
  if (!file)
  {
    return;
  }

  DynamicJsonDocument doc(12288);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error)
  {
    return;
  }

  // A title still at an earlier factory default ("MSV2 Garden" before 2026-11-20, "Display Center"
  // until 2026-12-08) was never chosen by anyone: move it to the current default. A title someone
  // typed is never touched.
  char savedTitle[32];
  strlcpy(savedTitle, doc["title"] | "", sizeof(savedTitle));
  if (strcmp(savedTitle, "MSV2 Garden") == 0 || strcmp(savedTitle, "Display Center") == 0)
  {
    doc["title"] = DEFAULT_UI_TITLE;
    // Bump the version so the change counts as newer than the copy it replaces.
    const uint32_t oldVersion = doc["_meta"]["version"] | 0;
    JsonObject meta = doc["_meta"].is<JsonObject>() ? doc["_meta"].as<JsonObject>() : doc["_meta"].to<JsonObject>();
    meta["schema"] = 1;
    meta["version"] = oldVersion + 1;
    meta["updatedMs"] = millis();
    meta["updatedBy"] = "default-title-migration";
    if (!writeJsonFileAtomically(UI_PATH, UI_BOOT_TEMP_PATH, doc))
    {
      return;
    }
    Serial.printf("[Treebeard ui] title \"%s\" was a factory default; now \"%s\"\n", savedTitle, DEFAULT_UI_TITLE);
    cacheUiMetadata(doc["_meta"]);
    return;
  }

  JsonVariant metaVariant = doc["_meta"];
  if (!metaVariant.isNull() && (metaVariant["version"] | 0) > 0)
  {
    cacheUiMetadata(metaVariant);
    return;
  }

  JsonObject meta = doc["_meta"].to<JsonObject>();
  meta["schema"] = 1;
  meta["version"] = 1;
  meta["updatedMs"] = millis();
  meta["updatedBy"] = "metadata-migration";

  if (!writeJsonFileAtomically(UI_PATH, UI_BOOT_TEMP_PATH, doc))
  {
    return;
  }
  cacheUiMetadata(doc["_meta"]);
}

String readUiJson()
{
  setCheckpoint("readUiJson: open");
  File file = LittleFS.open(UI_PATH, "r");
  if (!file)
  {
    setCheckpoint("readUiJson: open failed");
    return "{}";
  }

  setCheckpoint("readUiJson: read string");
  String json = file.readString();
  setCheckpoint("readUiJson: close");
  file.close();
  DynamicJsonDocument metaDoc(12288);
  if (!deserializeJson(metaDoc, json))
  {
    cacheUiMetadata(metaDoc["_meta"]);
  }
  setCheckpoint("readUiJson: done");
  return json;
}

bool writeUiJson(const String& body)
{
  DynamicJsonDocument validation(12288);
  DeserializationError error = deserializeJson(validation, body);
  if (error)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
    return false;
  }

  JsonObject meta = validation["_meta"].to<JsonObject>();
  uint32_t incomingVersion = meta["version"] | uiConfigVersion;
  uint32_t nextVersion = incomingVersion >= uiConfigVersion ? incomingVersion + 1 : uiConfigVersion + 1;
  meta["schema"] = 1;
  meta["version"] = nextVersion;
  meta["updatedMs"] = millis();
  meta["updatedBy"] = LOCAL_CONFIG_SOURCE;

  if (!writeJsonFileAtomically(UI_PATH, UI_LOCAL_TEMP_PATH, validation))
  {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"could not write ui.json\"}");
    return false;
  }
  staleSeconds = validation["staleSeconds"] | DEFAULT_STALE_SECONDS;
  cacheCardSettings(validation.as<JsonVariantConst>());
  cacheUiMetadata(validation["_meta"]);
  displayDirty = true;
  scheduleCloudSnapshotAfterStateChange();
  return true;
}
