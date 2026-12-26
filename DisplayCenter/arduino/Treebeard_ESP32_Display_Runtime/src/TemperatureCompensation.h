// The MSV3 probes' learned temperature correction, one model per probe. Also reads each card's settings (automatic,
// reminder line, days timer, compensation mode) out of ui.json.
#pragma once

// MSV3 receiver-side temperature compensation. The probe continues to transmit only raw
// observables; this model lives here so raw history is never replaced and the correction can
// be revised/audited without reflashing every probe. It estimates log(Cconnected/Cbare), removes
// the part that covaries with a 2-hour effective board temperature, and retains a 48-hour
// moisture baseline.
//
// Model v3 (2026-09-14) fixes a defect that made v2 actively harmful on some probes. v2 seeded
// every probe with a POSITIVE gain and then rejected any fit that came back negative. Probe 8's
// real coefficient is negative, so all four of its 24-hour fits were rejected, its gain stayed
// pinned at the seed forever, and it applied a wrong-signed correction that made its daily swing
// 2.5x WORSE than no compensation at all. Measured against 10 days of real history:
//
//   probe 8 daily peak-to-peak   uncorrected 0.907%   v2 2.289%   v3 0.701%
//   probe 4 daily peak-to-peak   uncorrected 10.385%  v2 9.334%   v3 9.422%
//
// The three changes are: seed the gain at zero so an unlearned probe corrects nothing rather
// than guessing; accept negative gains, because the sign is a physical property that differs
// between probes; and adopt the first accepted fit outright instead of blending it 3:1 against
// a seed that carries no information. See
// MSV3/docs/MSV3_AM_VS_FM_SENSING_THERMAL_SELECTIVITY_2026-09-13.md for why the sign varies:
// the thermal term is a difference of competing effects whose balance depends on soil wetness.
const uint8_t TEMPERATURE_COMPENSATION_MODEL_VERSION = 3;
const float TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C = 22.0f;
const float TEMPERATURE_COMPENSATION_PROBE_4_REFERENCE_C = 22.34f;
const float TEMPERATURE_COMPENSATION_TEMP_TAU_SECONDS = 2.0f * 60.0f * 60.0f;
const float TEMPERATURE_COMPENSATION_MOISTURE_TAU_SECONDS = 48.0f * 60.0f * 60.0f;
// Zero, deliberately. A probe that has not yet earned a fit must not apply a correction whose
// sign it cannot know. The gain is a per-probe physical property, not a fleet constant.
const float TEMPERATURE_COMPENSATION_DEFAULT_SEED_GAIN_PER_C = 0.0f;
const float TEMPERATURE_COMPENSATION_PROBE_4_SEED_GAIN_PER_C = 0.0f;
// Symmetric bound. v2 used 0.0f as the lower limit, which silently discarded every correctly
// fitted negative gain instead of applying it.
const float TEMPERATURE_COMPENSATION_MIN_GAIN_PER_C = -0.04f;
const float TEMPERATURE_COMPENSATION_SEED_PHASE_OFFSET = 0.0000496f;
const uint32_t TEMPERATURE_COMPENSATION_FIT_BLOCK_MS = 24UL * 60UL * 60UL * 1000UL;
const uint32_t TEMPERATURE_COMPENSATION_PERSIST_INTERVAL_MS = 15UL * 60UL * 1000UL;
const uint16_t TEMPERATURE_COMPENSATION_MIN_FIT_SAMPLES = 120;
const float TEMPERATURE_COMPENSATION_MIN_TEMP_SPAN_C = 2.0f;
const float TEMPERATURE_COMPENSATION_MIN_FIT_R2 = 0.40f;
const uint8_t TEMPERATURE_COMPENSATION_REQUIRED_FITS = 2;
// Consecutive-sample jumps above these bounds are handling/configuration changes, not an
// ordinary watering. Probe 4's measured watering step was below 1%; its cup-immersion and
// insertion/removal steps were many percent. Resetting at the latter prevents an EMA or fit
// from blending two physically incompatible epochs.
const float TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION = 0.03f;
const float TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION = 0.0035f;

enum TemperatureCompensationMode : uint8_t
{
  TEMPERATURE_COMPENSATION_OFF = 0,
  TEMPERATURE_COMPENSATION_LEARNING = 1,
  TEMPERATURE_COMPENSATION_ACTIVE = 2,
};

// Per-sensor online learner. The 4-term daily regression is:
//   logRatio = intercept + dryDownSlope*timeDays + gain*(Eslow*(Teffective-Tref))
//              + phaseOffset*tankPhase
// A slow moisture baseline keeps the thermal term proportional to the amount of capacitance
// actually present in the pot, while the time term prevents ordinary dry-down from being
// mistaken for temperature response. Two independent 24-hour fits are required before Active
// mode can influence the user-facing value.
struct TemperatureCompensationState
{
  bool emaReady = false;
  float effectiveTempC = TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C;
  float slowLogRatio = 0.0f;
  float gainPerC = TEMPERATURE_COMPENSATION_DEFAULT_SEED_GAIN_PER_C;
  float referenceTempC = TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C;
  float phaseOffset = TEMPERATURE_COMPENSATION_SEED_PHASE_OFFSET;
  uint32_t lastUpdateMs = 0;
  uint32_t blockStartMs = 0;
  uint32_t restoredBlockElapsedMs = 0;
  uint32_t lastConnectedCounts = 0;
  uint32_t lastBareCounts = 0;
  uint32_t epoch = 0;
  uint32_t sampleCount = 0;
  float minTempC = 1000.0f;
  float maxTempC = -1000.0f;
  double normal[4][4] = {};
  double rhs[4] = {};
  double sumY = 0.0;
  double sumYSquared = 0.0;
  uint8_t acceptedFits = 0;
};

struct TemperatureCompensationResult
{
  bool valid = false;
  int32_t logRatioPpm = 0;
  uint16_t equivalentMoisture = 0;
  uint8_t configuredMode = TEMPERATURE_COMPENSATION_LEARNING;
  uint8_t effectiveMode = TEMPERATURE_COMPENSATION_LEARNING;
  uint8_t confidencePercent = 0;
  float gainPerC = TEMPERATURE_COMPENSATION_DEFAULT_SEED_GAIN_PER_C;
  float referenceTempC = TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C;
  uint32_t epoch = 0;
};

void cacheTemperatureCompensationModes(JsonVariantConst config);
bool loadTemperatureCompensationModes();
bool loadTemperatureCompensationModels();
bool saveTemperatureCompensationModels();
void serviceTemperatureCompensationPersistence();
void resetTemperatureCompensationFit(TemperatureCompensationState& state, uint32_t nowMs);
void resetTemperatureCompensationEpoch(
    TemperatureCompensationState& state, uint8_t sensorId, uint32_t nowMs,
    float boardTempC, float logRatio, uint32_t connectedCounts, uint32_t bareCounts,
    const char* reason);
TemperatureCompensationResult updateTemperatureCompensation(
    uint8_t sensorId, uint32_t connectedCounts, uint32_t bareCounts,
    int16_t boardTempQuarterC, uint8_t tankPhase, uint32_t nowMs,
    bool probeRestarted);

TemperatureCompensationState temperatureCompensation[MAX_SENSOR_ID + 1];
uint8_t temperatureCompensationMode[MAX_SENSOR_ID + 1];
volatile bool temperatureCompensationPersistPending = false;
volatile bool temperatureCompensationPersistUrgent = false;
uint32_t lastTemperatureCompensationPersistMs = 0;

// Model persistence/config changes run on the main/cloud tasks while BLE updates the learner.
// Copy state under this short lock, do floating-point work outside it, then publish atomically.
portMUX_TYPE temperatureCompensationMux = portMUX_INITIALIZER_UNLOCKED;

const char* temperatureCompensationModeName(uint8_t mode)
{
  if (mode == TEMPERATURE_COMPENSATION_ACTIVE) return "active";
  if (mode == TEMPERATURE_COMPENSATION_LEARNING) return "learning";
  return "off";
}

uint8_t parseTemperatureCompensationMode(const char* value)
{
  if (value != nullptr && strcmp(value, "active") == 0) return TEMPERATURE_COMPENSATION_ACTIVE;
  if (value != nullptr && strcmp(value, "off") == 0) return TEMPERATURE_COMPENSATION_OFF;
  return TEMPERATURE_COMPENSATION_LEARNING;
}

float temperatureCompensationSeedGain(uint8_t sensorId)
{
  // Both seeds are zero since v3, so this is currently a no-op kept for shape: a probe with a
  // genuinely measured per-probe gain could be seeded here. It must never be used to hand a
  // probe a fleet-average gain, because the sign is not a fleet property. Probe 4 fits about
  // +0.013 and probe 8 about -0.004 in the same week, and v2 shipping probe 8 a positive seed
  // it could never fit its way out of is the exact defect v3 exists to fix.
  return sensorId == 4
      ? TEMPERATURE_COMPENSATION_PROBE_4_SEED_GAIN_PER_C
      : TEMPERATURE_COMPENSATION_DEFAULT_SEED_GAIN_PER_C;
}

float temperatureCompensationSeedReferenceC(uint8_t sensorId)
{
  return sensorId == 4
      ? TEMPERATURE_COMPENSATION_PROBE_4_REFERENCE_C
      : TEMPERATURE_COMPENSATION_DEFAULT_REFERENCE_C;
}

void cacheTemperatureCompensationModes(JsonVariantConst config)
{
  uint8_t nextModes[MAX_SENSOR_ID + 1];
  BeaconCardMode nextCards[MAX_SENSOR_ID + 1] = {};
  uint8_t nextLines[MAX_SENSOR_ID + 1] = {};
  uint8_t nextDays[MAX_SENSOR_ID + 1] = {};
  for (uint8_t sensorId = 0; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    // Shadow learning is safe for existing configurations because it never changes the
    // presentation value. Users must explicitly choose Active before it can do so.
    nextModes[sensorId] = TEMPERATURE_COMPENSATION_LEARNING;
  }

  JsonArrayConst cards = config["cards"].as<JsonArrayConst>();
  for (JsonObjectConst card : cards)
  {
    const int sensorId = card["sensor"] | 0;
    if (sensorId < 1 || sensorId > MAX_SENSOR_ID) continue;
    JsonObjectConst moisture = card["moisture"].as<JsonObjectConst>();
    // If several cards show this sensor, any auto card can display WATER NOW.
    if (moisture["auto"] | false) nextCards[sensorId] = BeaconCardMode::Auto;
    else if (nextCards[sensorId] == BeaconCardMode::Absent) nextCards[sensorId] = BeaconCardMode::Manual;
    nextModes[sensorId] = parseTemperatureCompensationMode(
        moisture["temperatureCompensation"] | "learning");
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

  portENTER_CRITICAL(&temperatureCompensationMux);
  memcpy(temperatureCompensationMode, nextModes, sizeof(nextModes));
  memcpy(beaconCardModes, nextCards, sizeof(nextCards));
  memcpy(cardWaterLinePercent, nextLines, sizeof(nextLines));
  memcpy(cardWaterDays, nextDays, sizeof(nextDays));
  portEXIT_CRITICAL(&temperatureCompensationMux);
}

bool loadTemperatureCompensationModes()
{
  portENTER_CRITICAL(&temperatureCompensationMux);
  for (uint8_t sensorId = 0; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    temperatureCompensationMode[sensorId] = TEMPERATURE_COMPENSATION_LEARNING;
  }
  portEXIT_CRITICAL(&temperatureCompensationMux);
  File file = LittleFS.open(UI_PATH, FILE_READ);
  if (!file)
  {
    return false;
  }
  DynamicJsonDocument doc(12288);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error) return false;
  cacheTemperatureCompensationModes(doc.as<JsonVariantConst>());
  return true;
}

bool loadTemperatureCompensationModels()
{
  File file = LittleFS.open(TEMPERATURE_COMPENSATION_CACHE_PATH, FILE_READ);
  if (!file) return false;
  DynamicJsonDocument doc(24576);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error || (doc["schema"] | 0) != TEMPERATURE_COMPENSATION_MODEL_VERSION) return false;

  size_t restored = 0;
  JsonArray models = doc["models"].as<JsonArray>();
  for (JsonObject row : models)
  {
    uint8_t sensorId = row["sensor"] | 0;
    float gain = row["gainPerC"] | temperatureCompensationSeedGain(sensorId);
    float referenceTempC = row["referenceTempC"] |
        temperatureCompensationSeedReferenceC(sensorId);
    float phaseOffset = row["phaseOffset"] | TEMPERATURE_COMPENSATION_SEED_PHASE_OFFSET;
    float effectiveTempC = row["effectiveTempC"] |
        temperatureCompensationSeedReferenceC(sensorId);
    float slowLogRatio = row["slowLogRatio"] | 0.0f;
    uint8_t acceptedFits = row["acceptedFits"] | 0;
    bool emaReady = row["emaReady"] | false;
    uint32_t epoch = row["epoch"] | 0;
    uint32_t blockElapsedMs = row["blockElapsedMs"] | 0;
    uint32_t sampleCount = row["sampleCount"] | 0;
    uint32_t lastConnectedCounts = row["lastConnectedCounts"] | 0;
    uint32_t lastBareCounts = row["lastBareCounts"] | 0;
    float minTempC = row["minTempC"] | 1000.0f;
    float maxTempC = row["maxTempC"] | -1000.0f;
    double sumY = row["sumY"] | 0.0;
    double sumYSquared = row["sumYSquared"] | 0.0;
    if (sensorId == 0 || sensorId > MAX_SENSOR_ID || !isfinite(gain) ||
        gain < TEMPERATURE_COMPENSATION_MIN_GAIN_PER_C || gain > 0.04f ||
        !isfinite(referenceTempC) || referenceTempC < -40.0f || referenceTempC > 85.0f ||
        !isfinite(phaseOffset) || fabsf(phaseOffset) > 0.01f ||
        !isfinite(effectiveTempC) || effectiveTempC < -40.0f || effectiveTempC > 85.0f ||
        !isfinite(slowLogRatio) || slowLogRatio < -0.2f || slowLogRatio > 1.0f ||
        blockElapsedMs > TEMPERATURE_COMPENSATION_FIT_BLOCK_MS ||
        sampleCount > 100000UL || (sampleCount > 0 && !emaReady) ||
        (sampleCount > 0 && (lastConnectedCounts == 0 || lastConnectedCounts > 0x0FFFFFFFUL ||
                             lastBareCounts == 0 || lastBareCounts > 0x0FFFFFFFUL ||
                             !isfinite(minTempC) || !isfinite(maxTempC) ||
                             minTempC < -40.0f || maxTempC > 85.0f || minTempC > maxTempC)) ||
        !isfinite(sumY) || !isfinite(sumYSquared))
    {
      continue;
    }
    double normal[4][4] = {};
    double rhs[4] = {};
    bool partialValid = true;
    if (sampleCount > 0)
    {
      JsonArray normalValues = row["normal"].as<JsonArray>();
      JsonArray rhsValues = row["rhs"].as<JsonArray>();
      partialValid = normalValues.size() == 16 && rhsValues.size() == 4;
      for (uint8_t i = 0; partialValid && i < 16; i++)
      {
        const double value = normalValues[i].as<double>();
        if (!isfinite(value)) partialValid = false;
        else normal[i / 4][i % 4] = value;
      }
      for (uint8_t i = 0; partialValid && i < 4; i++)
      {
        const double value = rhsValues[i].as<double>();
        if (!isfinite(value)) partialValid = false;
        else rhs[i] = value;
      }
    }
    if (!partialValid) continue;

    portENTER_CRITICAL(&temperatureCompensationMux);
    TemperatureCompensationState& state = temperatureCompensation[sensorId];
    state.gainPerC = gain;
    state.referenceTempC = referenceTempC;
    state.phaseOffset = phaseOffset;
    state.effectiveTempC = effectiveTempC;
    state.slowLogRatio = slowLogRatio;
    state.acceptedFits = acceptedFits;
    state.emaReady = emaReady;
    state.epoch = max(1UL, epoch);
    state.restoredBlockElapsedMs = sampleCount > 0 ? blockElapsedMs : 0;
    state.sampleCount = sampleCount;
    state.lastConnectedCounts = lastConnectedCounts;
    state.lastBareCounts = lastBareCounts;
    state.minTempC = sampleCount > 0 ? minTempC : 1000.0f;
    state.maxTempC = sampleCount > 0 ? maxTempC : -1000.0f;
    memcpy(state.normal, normal, sizeof(normal));
    memcpy(state.rhs, rhs, sizeof(rhs));
    state.sumY = sumY;
    state.sumYSquared = sumYSquared;
    // millis() starts a new epoch after reset. Re-anchor the saved elapsed duration on the
    // first new sample; do not count the unobserved outage as training time or EMA input.
    state.lastUpdateMs = 0;
    state.blockStartMs = 0;
    portEXIT_CRITICAL(&temperatureCompensationMux);
    restored++;
  }
  if (restored > 0)
  {
    Serial.print("[Treebeard temp-comp] restored models=");
    Serial.println(restored);
  }
  return restored > 0;
}

bool saveTemperatureCompensationModels()
{
  const uint32_t nowMs = millis();
  DynamicJsonDocument doc(24576);
  doc["schema"] = TEMPERATURE_COMPENSATION_MODEL_VERSION;
  JsonArray models = doc.createNestedArray("models");
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    TemperatureCompensationState state;
    portENTER_CRITICAL(&temperatureCompensationMux);
    state = temperatureCompensation[sensorId];
    portEXIT_CRITICAL(&temperatureCompensationMux);
    if (!state.emaReady && state.acceptedFits == 0) continue;
    JsonObject row = models.createNestedObject();
    row["sensor"] = sensorId;
    row["gainPerC"] = state.gainPerC;
    row["referenceTempC"] = state.referenceTempC;
    row["phaseOffset"] = state.phaseOffset;
    row["effectiveTempC"] = state.effectiveTempC;
    row["slowLogRatio"] = state.slowLogRatio;
    row["acceptedFits"] = state.acceptedFits;
    row["emaReady"] = state.emaReady;
    row["epoch"] = state.epoch;
    row["blockElapsedMs"] = state.blockStartMs != 0
        ? (uint32_t)(nowMs - state.blockStartMs)
        : state.restoredBlockElapsedMs;
    row["sampleCount"] = state.sampleCount;
    row["lastConnectedCounts"] = state.lastConnectedCounts;
    row["lastBareCounts"] = state.lastBareCounts;
    row["minTempC"] = state.minTempC;
    row["maxTempC"] = state.maxTempC;
    row["sumY"] = state.sumY;
    row["sumYSquared"] = state.sumYSquared;
    JsonArray normalValues = row.createNestedArray("normal");
    JsonArray rhsValues = row.createNestedArray("rhs");
    for (uint8_t r = 0; r < 4; r++)
    {
      for (uint8_t c = 0; c < 4; c++) normalValues.add(state.normal[r][c]);
      rhsValues.add(state.rhs[r]);
    }
  }
  if (doc.overflowed()) return false;

  File temp = LittleFS.open(TEMPERATURE_COMPENSATION_CACHE_TEMP_PATH, FILE_WRITE);
  if (!temp) return false;
  const size_t written = serializeJson(doc, temp);
  temp.flush();
  temp.close();
  if (written == 0)
  {
    LittleFS.remove(TEMPERATURE_COMPENSATION_CACHE_TEMP_PATH);
    return false;
  }
  LittleFS.remove(TEMPERATURE_COMPENSATION_CACHE_PATH);
  if (!LittleFS.rename(TEMPERATURE_COMPENSATION_CACHE_TEMP_PATH,
                       TEMPERATURE_COMPENSATION_CACHE_PATH))
  {
    LittleFS.remove(TEMPERATURE_COMPENSATION_CACHE_TEMP_PATH);
    return false;
  }
  return true;
}

void serviceTemperatureCompensationPersistence()
{
  const uint32_t nowMs = millis();
  bool shouldSave = false;
  portENTER_CRITICAL(&temperatureCompensationMux);
  if (temperatureCompensationPersistPending &&
      (temperatureCompensationPersistUrgent || lastTemperatureCompensationPersistMs == 0 ||
       (uint32_t)(nowMs - lastTemperatureCompensationPersistMs) >=
           TEMPERATURE_COMPENSATION_PERSIST_INTERVAL_MS))
  {
    shouldSave = true;
    temperatureCompensationPersistPending = false;
    temperatureCompensationPersistUrgent = false;
  }
  portEXIT_CRITICAL(&temperatureCompensationMux);
  if (!shouldSave) return;

  if (saveTemperatureCompensationModels())
  {
    lastTemperatureCompensationPersistMs = nowMs;
  }
  else
  {
    portENTER_CRITICAL(&temperatureCompensationMux);
    temperatureCompensationPersistPending = true;
    temperatureCompensationPersistUrgent = true;
    portEXIT_CRITICAL(&temperatureCompensationMux);
  }
}

bool solveTemperatureCompensationNormal(const double normal[4][4], const double rhs[4],
                                        double solution[4])
{
  double augmented[4][5];
  for (uint8_t row = 0; row < 4; row++)
  {
    for (uint8_t column = 0; column < 4; column++) augmented[row][column] = normal[row][column];
    augmented[row][4] = rhs[row];
  }
  for (uint8_t pivot = 0; pivot < 4; pivot++)
  {
    uint8_t best = pivot;
    for (uint8_t row = pivot + 1; row < 4; row++)
    {
      if (fabs(augmented[row][pivot]) > fabs(augmented[best][pivot])) best = row;
    }
    if (fabs(augmented[best][pivot]) < 1e-10) return false;
    if (best != pivot)
    {
      for (uint8_t column = pivot; column < 5; column++)
      {
        double swap = augmented[pivot][column];
        augmented[pivot][column] = augmented[best][column];
        augmented[best][column] = swap;
      }
    }
    double divisor = augmented[pivot][pivot];
    for (uint8_t column = pivot; column < 5; column++) augmented[pivot][column] /= divisor;
    for (uint8_t row = 0; row < 4; row++)
    {
      if (row == pivot) continue;
      double factor = augmented[row][pivot];
      for (uint8_t column = pivot; column < 5; column++)
      {
        augmented[row][column] -= factor * augmented[pivot][column];
      }
    }
  }
  for (uint8_t row = 0; row < 4; row++) solution[row] = augmented[row][4];
  return true;
}

void resetTemperatureCompensationFit(TemperatureCompensationState& state, uint32_t nowMs)
{
  state.blockStartMs = nowMs;
  state.restoredBlockElapsedMs = 0;
  state.sampleCount = 0;
  state.minTempC = 1000.0f;
  state.maxTempC = -1000.0f;
  memset(state.normal, 0, sizeof(state.normal));
  memset(state.rhs, 0, sizeof(state.rhs));
  state.sumY = 0.0;
  state.sumYSquared = 0.0;
}

void resetTemperatureCompensationEpoch(
    TemperatureCompensationState& state, uint8_t sensorId, uint32_t nowMs,
    float boardTempC, float logRatio, uint32_t connectedCounts, uint32_t bareCounts,
    const char* reason)
{
  const uint32_t nextEpoch = state.epoch == UINT32_MAX ? 1 : state.epoch + 1;
  state = TemperatureCompensationState();
  state.gainPerC = temperatureCompensationSeedGain(sensorId);
  state.referenceTempC = temperatureCompensationSeedReferenceC(sensorId);
  state.phaseOffset = TEMPERATURE_COMPENSATION_SEED_PHASE_OFFSET;
  state.effectiveTempC = boardTempC;
  state.slowLogRatio = logRatio;
  state.emaReady = true;
  state.epoch = max(1UL, nextEpoch);
  state.lastUpdateMs = nowMs;
  state.lastConnectedCounts = connectedCounts;
  state.lastBareCounts = bareCounts;
  resetTemperatureCompensationFit(state, nowMs);
  if (reason != nullptr)
  {
    Serial.print("[Treebeard temp-comp] sensor=");
    Serial.print(sensorId);
    Serial.print(" new epoch=");
    Serial.print(state.epoch);
    Serial.print(" reason=");
    Serial.println(reason);
  }
}

TemperatureCompensationResult updateTemperatureCompensation(
    uint8_t sensorId, uint32_t connectedCounts, uint32_t bareCounts,
    int16_t boardTempQuarterC, uint8_t tankPhase, uint32_t nowMs,
    bool probeRestarted)
{
  TemperatureCompensationResult result;
  if (sensorId == 0 || sensorId > MAX_SENSOR_ID) return result;

  TemperatureCompensationState state;
  uint8_t configuredMode;
  portENTER_CRITICAL(&temperatureCompensationMux);
  state = temperatureCompensation[sensorId];
  configuredMode = temperatureCompensationMode[sensorId];
  portEXIT_CRITICAL(&temperatureCompensationMux);
  result.configuredMode = configuredMode;
  result.effectiveMode = configuredMode;
  result.gainPerC = state.gainPerC;
  result.referenceTempC = state.referenceTempC;
  result.epoch = state.epoch;
  if (configuredMode == TEMPERATURE_COMPENSATION_OFF) return result;

  const uint32_t maxFdcCount = 0x0FFFFFFFUL;
  if (connectedCounts == 0 || connectedCounts > maxFdcCount ||
      bareCounts == 0 || bareCounts > maxFdcCount || tankPhase > 1)
  {
    return result;
  }
  const float boardTempC = boardTempQuarterC / 4.0f;
  const float logRatio = 2.0f * (logf((float)bareCounts) - logf((float)connectedCounts));
  if (!isfinite(logRatio) || logRatio < -0.2f || logRatio > 1.0f) return result;

  const float connectedStep = state.lastConnectedCounts > 0
      ? fabsf((float)connectedCounts / state.lastConnectedCounts - 1.0f) : 0.0f;
  const float bareStep = state.lastBareCounts > 0
      ? fabsf((float)bareCounts / state.lastBareCounts - 1.0f) : 0.0f;
  const char* resetReason = nullptr;
  if (probeRestarted) resetReason = "probe-restart";
  else if (state.emaReady && connectedStep > TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION)
    resetReason = "connected-count-step";
  else if (state.emaReady && bareStep > TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION)
    resetReason = "bare-count-step";

  bool epochResetThisUpdate = false;
  if (!state.emaReady || resetReason != nullptr)
  {
    resetTemperatureCompensationEpoch(
        state, sensorId, nowMs, boardTempC, logRatio, connectedCounts, bareCounts,
        resetReason);
    epochResetThisUpdate = resetReason != nullptr;
  }

  float deltaSeconds = 0.0f;
  if (state.lastUpdateMs != 0)
  {
    deltaSeconds = (uint32_t)(nowMs - state.lastUpdateMs) / 1000.0f;
    // A receiver that was suspended for days should rewarm gradually instead of treating the
    // entire outage as one perfectly observed interval.
    deltaSeconds = min(deltaSeconds, 6.0f * 60.0f * 60.0f);
  }
  state.lastUpdateMs = nowMs;
  if (deltaSeconds > 0.0f)
  {
    const float tempAlpha = 1.0f - expf(-deltaSeconds / TEMPERATURE_COMPENSATION_TEMP_TAU_SECONDS);
    const float moistureAlpha = 1.0f - expf(-deltaSeconds / TEMPERATURE_COMPENSATION_MOISTURE_TAU_SECONDS);
    state.effectiveTempC += tempAlpha * (boardTempC - state.effectiveTempC);
    state.slowLogRatio += moistureAlpha * (logRatio - state.slowLogRatio);
  }

  state.lastConnectedCounts = connectedCounts;
  state.lastBareCounts = bareCounts;
  if (state.blockStartMs == 0)
  {
    if (state.sampleCount > 0 && state.restoredBlockElapsedMs > 0)
    {
      // Unsigned subtraction deliberately re-anchors across millis()'s new boot epoch; the
      // subsequent unsigned difference recovers exactly the persisted observed duration.
      state.blockStartMs = nowMs - state.restoredBlockElapsedMs;
      state.restoredBlockElapsedMs = 0;
    }
    else
    {
      resetTemperatureCompensationFit(state, nowMs);
    }
  }
  const uint32_t blockElapsedMs = (uint32_t)(nowMs - state.blockStartMs);
  const double timeDays = blockElapsedMs / (double)TEMPERATURE_COMPENSATION_FIT_BLOCK_MS;
  const float slowExcess = expf(state.slowLogRatio) - 1.0f;
  const double feature[4] = {
    1.0,
    timeDays,
    slowExcess * (state.effectiveTempC - state.referenceTempC),
    (double)tankPhase,
  };
  for (uint8_t row = 0; row < 4; row++)
  {
    state.rhs[row] += feature[row] * logRatio;
    for (uint8_t column = 0; column < 4; column++)
    {
      state.normal[row][column] += feature[row] * feature[column];
    }
  }
  state.sumY += logRatio;
  state.sumYSquared += (double)logRatio * logRatio;
  state.sampleCount++;
  state.minTempC = min(state.minTempC, state.effectiveTempC);
  state.maxTempC = max(state.maxTempC, state.effectiveTempC);

  bool fitAcceptedThisUpdate = false;
  if (blockElapsedMs >= TEMPERATURE_COMPENSATION_FIT_BLOCK_MS)
  {
    double coefficients[4];
    bool accepted = false;
    if (state.sampleCount >= TEMPERATURE_COMPENSATION_MIN_FIT_SAMPLES &&
        state.maxTempC - state.minTempC >= TEMPERATURE_COMPENSATION_MIN_TEMP_SPAN_C &&
        solveTemperatureCompensationNormal(state.normal, state.rhs, coefficients))
    {
      double sse = state.sumYSquared;
      for (uint8_t i = 0; i < 4; i++) sse -= coefficients[i] * state.rhs[i];
      const double sst = state.sumYSquared - state.sumY * state.sumY / state.sampleCount;
      const double r2 = sst > 1e-10 ? 1.0 - max(0.0, sse) / sst : -1.0;
      const float candidateGain = (float)coefficients[2];
      const float candidatePhase = (float)coefficients[3];
      if (isfinite(candidateGain) && candidateGain >= TEMPERATURE_COMPENSATION_MIN_GAIN_PER_C &&
          candidateGain <= 0.04f &&
          isfinite(candidatePhase) && fabsf(candidatePhase) <= 0.01f &&
          r2 >= TEMPERATURE_COMPENSATION_MIN_FIT_R2)
      {
        // The first accepted fit is taken outright. Blending it 3:1 against the seed only makes
        // sense if the seed carries information, and since v3 the seed is deliberately zero.
        // Blending against zero would leave a probe applying a quarter of its own measured gain
        // for several days, which is a worse error than applying none.
        if (state.acceptedFits == 0)
        {
          state.gainPerC = candidateGain;
          state.phaseOffset = candidatePhase;
        }
        else
        {
          state.gainPerC = 0.75f * state.gainPerC + 0.25f * candidateGain;
          state.phaseOffset = 0.75f * state.phaseOffset + 0.25f * candidatePhase;
        }
        if (state.acceptedFits < 0xFF) state.acceptedFits++;
        accepted = true;
      }
      Serial.print("[Treebeard temp-comp] sensor=");
      Serial.print(sensorId);
      Serial.print(" fit r2=");
      Serial.print(r2, 3);
      Serial.print(" candidateGain=");
      Serial.print(candidateGain, 6);
      Serial.print(" accepted=");
      Serial.println(accepted ? "yes" : "no");
    }
    resetTemperatureCompensationFit(state, nowMs);
    fitAcceptedThisUpdate = accepted;
  }

  const float correctedLogRatio = logRatio -
      state.gainPerC * slowExcess * (state.effectiveTempC - state.referenceTempC) -
      state.phaseOffset * tankPhase;
  const float equivalentCounts = bareCounts / expf(correctedLogRatio * 0.5f);
  if (isfinite(correctedLogRatio) && correctedLogRatio >= 0.0f && correctedLogRatio <= 0.65534f &&
      isfinite(equivalentCounts) && equivalentCounts >= 1.0f && equivalentCounts <= maxFdcCount)
  {
    result.valid = true;
    result.logRatioPpm = (int32_t)lroundf(correctedLogRatio * 1000000.0f);
    result.equivalentMoisture = calibrateMsv3Moisture((uint32_t)lroundf(equivalentCounts));
  }
  const uint32_t progress = min(49UL,
      (uint32_t)(((uint64_t)(nowMs - state.blockStartMs) * 50ULL) /
                 TEMPERATURE_COMPENSATION_FIT_BLOCK_MS));
  result.confidencePercent = (uint8_t)min(100UL,
      (uint32_t)state.acceptedFits * 50UL + progress);
  if (configuredMode == TEMPERATURE_COMPENSATION_ACTIVE &&
      state.acceptedFits < TEMPERATURE_COMPENSATION_REQUIRED_FITS)
  {
    result.effectiveMode = TEMPERATURE_COMPENSATION_LEARNING;
  }
  result.gainPerC = state.gainPerC;
  result.referenceTempC = state.referenceTempC;
  result.epoch = state.epoch;

  portENTER_CRITICAL(&temperatureCompensationMux);
  temperatureCompensation[sensorId] = state;
  temperatureCompensationPersistPending = true;
  if (fitAcceptedThisUpdate || epochResetThisUpdate) temperatureCompensationPersistUrgent = true;
  portEXIT_CRITICAL(&temperatureCompensationMux);
  return result;
}
