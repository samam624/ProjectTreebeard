// Listens to the probes: decodes each packet, drops repeats, and hands every new reading to the latest-reading store,
// the history queue and the watering record.
#pragma once

// Keep a passive scan session alive long enough that advertisements from several probes do
// not repeatedly collide with stop/clear/restart gaps. Results are still cleared between
// sessions, bounding NimBLE's discovered-device storage, but the allocator churn now happens
// twice per minute instead of roughly eighteen times per minute.
const uint32_t BLE_SCAN_SECONDS = 30;
const uint32_t BLE_SCAN_IDLE_MS = 50;
// 2026-12-24: the scan keeps every device it hears, and appends to it on every repeat, until the
// session ends: measured 67 KB of free internal heap down to 38 KB in 28 s. Below 40,960
// (CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES) every cloud call skips and retries 15 s later, half a session,
// so the retries kept landing in the same low part of each scan: uploads 20-60 min apart for hours
// with no failure counted, and three stall restarts (12-16 twice, 12-19). A session is now ended
// early once free heap reaches this floor; the scan task hands over what it holds, frees it and
// starts the next one. The minimum length keeps reception if something else holds the heap low.
const uint32_t BLE_SCAN_RECYCLE_FREE_HEAP_BYTES = 49152;
const uint32_t BLE_SCAN_MIN_SESSION_MS = 5000;

// Defined further down the sketch.
extern volatile bool backlightTestBlePaused;  // the /backlight-test page pauses scanning
extern uint32_t minFreeHeapEverBytes;

#if TREEBEARD_ENABLE_BLE
#include "BleScanFlush.h"

BLEScan* bleScan = nullptr;
// The scan's callbacks, kept so the scan task can hand them the reports a session still holds;
// see BleScanFlush.h.
BLEAdvertisedDeviceCallbacks* bleScanCallbacks = nullptr;
TaskHandle_t bleScanTaskHandle = nullptr;
volatile uint32_t bleScanSessionStartMs = 0;
uint32_t bleScanRecycles = 0;  // sessions ended early for heap; see BLE_SCAN_RECYCLE_FREE_HEAP_BYTES

class Msv2AdvertisedDeviceCallbacks : public BLEAdvertisedDeviceCallbacks
{
  // Active scanning (2026-10-15): NimBLE reports a scannable advertiser once its scan response
  // has arrived, with both PDUs parsed into one device, so the advertisement is handled first and
  // a sweep in the same report then finds that wake already in sensors[].
  void onResult(BLEAdvertisedDevice advertisedDevice)
  {
    handleProductionAdvertisement(advertisedDevice);
    handleMsv4SweepScanResponse(advertisedDevice);
  }

  void handleMsv4SweepScanResponse(BLEAdvertisedDevice& advertisedDevice)
  {
    if (!advertisedDevice.haveServiceData())
    {
      return;
    }
    // NimBLE appends every service-data record it has parsed for this address during the scan
    // session; the last matching one is the newest.
    String data;
    const BLEUUID sweepUuid((uint16_t)MSV4_SWEEP_UUID16);
    for (int i = advertisedDevice.getServiceDataCount() - 1; i >= 0; i--)
    {
      if (advertisedDevice.getServiceDataUUID(i).equals(sweepUuid))
      {
        data = advertisedDevice.getServiceData(i);
        break;
      }
    }
    const uint8_t* buffer = reinterpret_cast<const uint8_t*>(data.c_str());
    if (data.length() != MSV4_SWEEP_DATA_LEN || buffer[0] != MSV4_SWEEP_LAYOUT)
    {
      return;
    }
    const uint8_t sensorId = buffer[1];
    if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
    {
      return;
    }
    // Kept only against the wake it was measured on: the latest MSV4 advertisement of this
    // sensor must carry the same counter low byte. Anything else is dropped, never guessed.
    const uint32_t nowMs = millis();
    portENTER_CRITICAL(&sensorsMux);
    SensorReading& reading = sensors[sensorId];
    if (reading.seen && reading.msv4 && (reading.wake & 0xFF) == buffer[2] &&
        !(reading.msv4SweepValid && reading.msv4SweepWake == reading.wake))
    {
      memcpy(reading.msv4Sweep, &buffer[3], MSV4_SWEEP_POINT_BYTES);
      reading.msv4SweepWake = reading.wake;
      reading.msv4SweepAtMs = nowMs;
      reading.msv4SweepValid = true;
    }
    portEXIT_CRITICAL(&sensorsMux);
  }

  void handleProductionAdvertisement(BLEAdvertisedDevice& advertisedDevice)
  {
    if (!advertisedDevice.haveManufacturerData())
    {
      return;
    }

    auto data = advertisedDevice.getManufacturerData();
    const uint8_t* buffer = reinterpret_cast<const uint8_t*>(data.c_str());
    size_t len = data.length();

    if (len < 12)
    {
      return;
    }

    uint16_t companyId = buffer[0] | (buffer[1] << 8);
    if (companyId != MSV2_COMPANY_ID)
    {
      return;
    }

    // Bring-up firmware first, and it returns unconditionally. The production path below is
    // reached only by a genuine "MSV2" packet, exactly as before this branch existed - a bench
    // probe still cannot reach sensors[], history or the cloud by any route.
    if (memcmp(&buffer[2], MSV3_BENCH_MAGIC, sizeof(MSV3_BENCH_MAGIC)) == 0)
    {
      parseBenchAdvertisement(buffer, len, advertisedDevice.getRSSI());
      return;
    }

    if (memcmp(&buffer[2], MSV2_MAGIC, sizeof(MSV2_MAGIC)) != 0)
    {
      return;
    }

    uint8_t sensorId = buffer[6];
    if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
    {
      return;
    }

    uint32_t wake = ((uint32_t)buffer[7]) |
                    ((uint32_t)buffer[8] << 8) |
                    ((uint32_t)buffer[9] << 16);

    // len threshold doubles as the format-version check: MSV3_RAW_PACKET_WIDE_LEN
    // MUST be checked before MSV2_RAW_PACKET_MIN_LEN, since a wide packet also
    // satisfies the narrower >= check - checking narrow first would misparse a wide
    // packet's shifted battery-mV/charging bytes as part of a 2-byte raw field. See
    // the MSV2_RAW_PACKET_WIDE_LEN comment above for the full field-layout story.
    uint16_t moisture;
    uint8_t batteryPercent = BATTERY_UNKNOWN;
    bool wideRaw = len >= MSV2_RAW_PACKET_WIDE_LEN;
    bool hasRaw = wideRaw || len >= MSV2_RAW_PACKET_MIN_LEN;
    uint16_t rawMoistureKHz = 0;
    uint16_t rawBatteryMv = 0;
    bool rawCharging = false;
    uint32_t rawFdcCounts = 0;
    bool hasMsv3Diagnostics = false;
    // Defaults to true so every pre-MSV3 packet and every older MSV3 firmware behaves exactly as
    // before: only a probe that explicitly reports a fault, or reports an implausible count, is
    // treated as faulted.
    bool readingValid = true;
    bool boardTempValid = false;
    int16_t rawBoardTempQuarterC = 0;
    bool bareTankValid = false;
    uint32_t rawBareTankFdcCounts = 0;
    bool caplessTank = false;
    bool msv4 = false;
    bool msv4DieTempValid = false;
    int16_t msv4DieTempQuarterC = 0;
    uint8_t msv4FitRmsE4 = 0;
    uint8_t msv4CpDeciPf = 0;
    uint8_t tankPhase = 0;
    if (wideRaw)
    {
      rawFdcCounts = ((uint32_t)buffer[10]) | ((uint32_t)buffer[11] << 8) |
                     ((uint32_t)buffer[12] << 16) | ((uint32_t)buffer[13] << 24);
      rawBatteryMv = buffer[14] | (buffer[15] << 8);
      rawCharging = (buffer[16] & 0x01) != 0;

      // 2026-08-25: board-temp/bare-tank-reference diagnostics extension - see
      // MSV3_DIAGNOSTIC_PACKET_LEN's comment. startAdv() always sends the full 23 bytes once its
      // firmware supports this (an invalid reading sends a zeroed field with its validity bit
      // clear, not a shorter packet), so a packet shorter than 23 here means older MSV3 firmware
      // and is left with hasMsv3Diagnostics=false and every diagnostic field at its default.
      hasMsv3Diagnostics = len >= MSV3_DIAGNOSTIC_PACKET_LEN;
      if (hasMsv3Diagnostics)
      {
        uint8_t flags = buffer[16];
        tankPhase = (flags & 0x02) ? 1 : 0;
        int16_t tempField = (int16_t)(buffer[17] | (buffer[18] << 8));
        uint32_t bareTankField = ((uint32_t)buffer[19]) | ((uint32_t)buffer[20] << 8) |
                                  ((uint32_t)buffer[21] << 16) | ((uint32_t)buffer[22] << 24);
        // Independent receiver-side range check, not just trust of the probe's own validity bit
        // - a corrupted/malformed packet could have the bit set with a nonsense value.
        boardTempValid = (flags & 0x04) != 0 &&
                          tempField >= -160 && tempField <= 340;
        rawBoardTempQuarterC = boardTempValid ? tempField : 0;
        bareTankValid = (flags & 0x08) != 0;
        rawBareTankFdcCounts = bareTankValid ? bareTankField : 0;
        caplessTank = (flags & 0x40) != 0;
        // The capless policy and a valid bare reference are mutually exclusive. Fail closed if a
        // malformed packet asserts both: retain the capless hardware identity and discard the
        // impossible reference field rather than feeding it into the retired compensation path.
        if (caplessTank)
        {
          bareTankValid = false;
          rawBareTankFdcCounts = 0;
        }

        // 2026-09-04, MSV3 probe flag bit5: the probe advertised but its FDC read failed.
        //
        // The probe used to go silent on a sensor fault, which also closed the only channel for
        // reaching or updating a coated probe over the radio. It now always advertises and marks
        // the reading instead, so this bit is what stops a sensor fault from being ingested as a
        // moisture value.
        //
        // Same belt-and-braces as the temperature field directly above: do not trust the probe's
        // bit alone. Legacy C17 tanks sit around 15-23M; Probe 8's capless tank measured 39.4M
        // dry and 27M under a two-hand load. The probe zeroes the field when it marks the reading
        // invalid, and anything outside the hardware-specific sane band is not a reading whatever
        // the flags claim.
        const uint32_t MSV3_PLAUSIBLE_COUNT_MIN = 5000000UL;
        const uint32_t MSV3_LEGACY_PLAUSIBLE_COUNT_MAX = 40000000UL;
        const uint32_t MSV3_CAPLESS_PLAUSIBLE_COUNT_MAX = 80000000UL;
        const uint32_t plausibleCountMax = caplessTank
            ? MSV3_CAPLESS_PLAUSIBLE_COUNT_MAX
            : MSV3_LEGACY_PLAUSIBLE_COUNT_MAX;
        readingValid = (flags & 0x20) == 0 &&
                       rawFdcCounts >= MSV3_PLAUSIBLE_COUNT_MIN &&
                       rawFdcCounts <= plausibleCountMax;

        // 2026-10-06, MSV4 (flag bit7). Same bytes, different quantities - see
        // MSV4_MOISTURE_SCALE_VERSION - so replace the MSV3 reading of them rather than layer on
        // it. There is no tank and no bare reference: the four diagnostic bytes are kept verbatim
        // with bareTankValid false, and the plausibility band is a resistance, not a count. The
        // temperature range check above applies unchanged; for MSV4 that field is the blade tip.
        msv4 = (flags & MSV4_ADV_FLAG) != 0;
        if (msv4)
        {
          caplessTank = false;
          bareTankValid = false;
          // Split the 32-bit field before anything judges it as a resistance.
          const uint8_t msv4TopByte = (uint8_t)(rawFdcCounts >> 24);
          rawFdcCounts &= MSV4_RSOIL_MASK;
          if (len >= MSV4_EXTENDED_PACKET_LEN && (buffer[25] & MSV4_ADV_FLAG2_LAYOUT_B) != 0)
          {
            // Layout B: residual in the top byte, bytes 19-22 already Cm | Cd << 16.
            msv4FitRmsE4 = msv4TopByte;
            rawBareTankFdcCounts = bareTankField;
          }
          else
          {
            // Layout A (262148/262150): Cm, then Cp, then the residual, and no Cd.
            msv4CpDeciPf = (uint8_t)((bareTankField >> 16) & 0xFFUL);
            msv4FitRmsE4 = (uint8_t)(bareTankField >> 24);
            rawBareTankFdcCounts = bareTankField & 0xFFFFUL;
          }
          readingValid = (flags & 0x20) == 0 &&
                         rawFdcCounts >= MSV4_RSOIL_DECIOHM_MIN &&
                         rawFdcCounts <= MSV4_RSOIL_DECIOHM_MAX;
          if (len >= MSV4_EXTENDED_PACKET_LEN && (buffer[25] & MSV4_ADV_FLAG2_DIE_TEMP) != 0)
          {
            // Same range and same distrust of the probe's own validity bit as the field above.
            int16_t dieField = (int16_t)(buffer[23] | (buffer[24] << 8));
            msv4DieTempValid = dieField >= -160 && dieField <= 340;
            msv4DieTempQuarterC = msv4DieTempValid ? dieField : 0;
          }
        }
      }
      if (msv4)
      {
        moisture = calibrateMsv4Moisture(rawFdcCounts, boardTempValid, rawBoardTempQuarterC);
      }
      else
      {
        moisture = caplessTank
            ? calibrateMsv3CaplessMoisture(rawFdcCounts)
            : calibrateMsv3Moisture(rawFdcCounts);
      }
    }
    else if (hasRaw)
    {
      rawMoistureKHz = buffer[10] | (buffer[11] << 8);
      rawBatteryMv = buffer[12] | (buffer[13] << 8);
      rawCharging = (buffer[14] & 0x01) != 0;
      moisture = calibrateRawMoisture(sensorId, rawMoistureKHz);
    }
    else
    {
      moisture = buffer[10] | (buffer[11] << 8);
      batteryPercent = len >= 13 ? buffer[12] : BATTERY_UNKNOWN;
    }

    const int packetRssi = advertisedDevice.getRSSI();
    const uint32_t receivedAtMs = millis();

    if (!readingValid)
    {
      // A faulted probe is ALIVE and must look alive -- it is still reachable, still reporting its
      // battery, and still updatable over BLE, which is the entire reason it now advertises at all.
      // What it must not do is contribute a number to this plant's history.
      //
      // Deliberately placed before the history enqueue: a stored row would be indistinguishable
      // from a real measurement once it reached the cloud. (Until 2026-12-11 it also kept faults
      // out of the stateful display filter, which has since been removed.)
      portENTER_CRITICAL(&sensorsMux);
      SensorReading& faulted = sensors[sensorId];
      if (faulted.seen && wake == faulted.wake)
      {
        portEXIT_CRITICAL(&sensorsMux);
        return;
      }
      faulted.seen = true;
      faulted.wake = wake;
      faulted.received++;
      faulted.sensorFault = true;
      faulted.rssi = packetRssi;
      faulted.lastSeenMs = receivedAtMs;
      if (hasRaw)
      {
        faulted.rawBatteryMv = rawBatteryMv;
        faulted.rawCharging = rawCharging;
        faulted.batteryPercent = calibrateRawBattery(sensorId, (float)rawBatteryMv, msv4, wideRaw);
      }
      portEXIT_CRITICAL(&sensorsMux);
      sensorDataDirty = true;

      Serial.print("[Treebeard] sensor ");
      Serial.print(sensorId);
      Serial.print(" reported a FAILED measurement (wake ");
      Serial.print(wake);
      Serial.println("); still reachable, reading not stored");
      return;
    }
    // Reject duplicates before advancing either the display filter or the temperature
    // learner. A second check remains inside the publish transaction below for completeness.
    portENTER_CRITICAL(&sensorsMux);
    bool duplicateWake = sensors[sensorId].seen && wake == sensors[sensorId].wake;
    bool probeRestarted = sensors[sensorId].seen && wake < sensors[sensorId].wake;
    portEXIT_CRITICAL(&sensorsMux);
    if (duplicateWake) return;

    TemperatureCompensationResult temperatureCompensationResult;
    if (caplessTank)
    {
      // No reference exists by design. Report the derived channel as off rather than leaving the
      // UI indefinitely claiming that a model with no possible input is still "learning".
      temperatureCompensationResult.configuredMode = TEMPERATURE_COMPENSATION_OFF;
      temperatureCompensationResult.effectiveMode = TEMPERATURE_COMPENSATION_OFF;
    }
    else if (msv4)
    {
      // Same reasoning: this learner models an FDC tank against a bare reference, and MSV4 has
      // neither. Its temperature correction is the fixed one in calibrateMsv4Moisture().
      temperatureCompensationResult.configuredMode = TEMPERATURE_COMPENSATION_OFF;
      temperatureCompensationResult.effectiveMode = TEMPERATURE_COMPENSATION_OFF;
    }
    else if (wideRaw && hasMsv3Diagnostics && boardTempValid && bareTankValid)
    {
      temperatureCompensationResult = updateTemperatureCompensation(
          sensorId, rawFdcCounts, rawBareTankFdcCounts,
          rawBoardTempQuarterC, tankPhase, receivedAtMs, probeRestarted);
    }

    SensorReading publishedReading;
    portENTER_CRITICAL(&sensorsMux);
    SensorReading& reading = sensors[sensorId];

    if (reading.seen && wake == reading.wake)
    {
      portEXIT_CRITICAL(&sensorsMux);
      return;
    }

    // Battery calibration is stateful too. Keep it after duplicate rejection and inside
    // the same packet transaction so repeated advertisement frames cannot overweight one
    // physical wake in the EMA or race another callback for this sensor's filter state.
    if (hasRaw)
    {
      batteryPercent = calibrateRawBattery(sensorId, (float)rawBatteryMv, msv4, wideRaw);
    }
    const bool useTemperatureCompensatedPresentation =
        temperatureCompensationResult.valid &&
        temperatureCompensationResult.effectiveMode == TEMPERATURE_COMPENSATION_ACTIVE;
    // 2026-12-11: shown as measured, no smoothing (maintainer: the display must update as
    // soon as a reading arrives). Only the MSV3 temperature compensation, a correction rather
    // than a filter, still changes what is shown.
    const uint16_t displayMoisture = useTemperatureCompensatedPresentation
        ? temperatureCompensationResult.equivalentMoisture
        : moisture;

    // wake going DOWN (rather than up) means the probe rebooted and its wake counter
    // reset to a small value, not that ~16 million packets were dropped - computing
    // (wake - reading.wake - 1) here would underflow and wrap to a huge spurious number
    // (masked to 24 bits since wake is only ever a 24-bit field on the wire). Previously
    // logged as "cosmetic, isolated to the missedTotal diagnostic stat" (2026-07-24), but
    // a probe reflash on 2026-07-25 produced exactly this condition (wake reset to a low
    // value) right before the receiver's WebServer/render loop hung - suspected trigger
    // via a corrupted value reaching the blocking HTTPClient cloud-sync call, not fully
    // confirmed, but worth fixing either way regardless of whether it was the cause here.
    reading.missed = (reading.seen && wake > reading.wake) ? (wake - reading.wake - 1) : 0;
    // Publish the whole record inside the critical section begun before duplicate rejection
    // and battery calibration (a stateful EMA on this same record), so no reader ever sees a
    // half-updated packet.
    reading.missedTotal += reading.missed;
    if (msv4)
    {
      // Before the fields below are overwritten. tankPhase 1 = measured on this wake. A repeat
      // carrying a different resistance or Cm/Cd means the measuring packet was missed; it happened
      // after the last packet heard, so that time is the oldest it can be.
      if (tankPhase != 0)
      {
        reading.msv4MeasuredMs = receivedAtMs;
        reading.msv4MeasuredAtLeast = false;
      }
      else if (!reading.moistureSeen || !reading.msv4)
      {
        reading.msv4MeasuredMs = receivedAtMs;
        reading.msv4MeasuredAtLeast = true;
      }
      else if (rawFdcCounts != reading.rawFdcCounts || rawBareTankFdcCounts != reading.rawBareTankFdcCounts)
      {
        reading.msv4MeasuredMs = reading.lastMoistureMs;
        reading.msv4MeasuredAtLeast = false;
      }
    }
    reading.received++;
    reading.seen = true;
    reading.wake = wake;
    reading.sensorFault = false;
    reading.moisture = displayMoisture;
    reading.measuredMoisture = moisture;
    reading.batteryPercent = batteryPercent;
    reading.hasRaw = hasRaw;
    reading.wideRaw = wideRaw;
    reading.rawMoistureKHz = rawMoistureKHz;
    reading.rawFdcCounts = rawFdcCounts;
    reading.rawBatteryMv = rawBatteryMv;
    reading.rawCharging = rawCharging;
    reading.hasMsv3Diagnostics = hasMsv3Diagnostics;
    reading.boardTempValid = boardTempValid;
    reading.rawBoardTempQuarterC = rawBoardTempQuarterC;
    reading.bareTankValid = bareTankValid;
    reading.rawBareTankFdcCounts = rawBareTankFdcCounts;
    reading.caplessTank = caplessTank;
    reading.msv4 = msv4;
    reading.msv4DieTempValid = msv4DieTempValid;
    reading.msv4DieTempQuarterC = msv4DieTempQuarterC;
    reading.msv4FitRmsE4 = msv4FitRmsE4;
    reading.msv4CpDeciPf = msv4CpDeciPf;
    reading.tankPhase = tankPhase;
    reading.temperatureCompensationValid = temperatureCompensationResult.valid;
    reading.temperatureCompensatedLogRatioPpm = temperatureCompensationResult.logRatioPpm;
    reading.temperatureCompensatedEquivalentMoisture = temperatureCompensationResult.equivalentMoisture;
    reading.temperatureCompensationModelVersion = temperatureCompensationResult.valid
        ? TEMPERATURE_COMPENSATION_MODEL_VERSION : 0;
    reading.temperatureCompensationConfiguredMode = temperatureCompensationResult.configuredMode;
    reading.temperatureCompensationEffectiveMode = temperatureCompensationResult.effectiveMode;
    reading.temperatureCompensationConfidencePercent = temperatureCompensationResult.confidencePercent;
    reading.temperatureCompensationGainPerC = temperatureCompensationResult.gainPerC;
    reading.temperatureCompensationReferenceC = temperatureCompensationResult.referenceTempC;
    reading.temperatureCompensationEpoch = temperatureCompensationResult.epoch;
    reading.rssi = packetRssi;
    reading.lastSeenMs = receivedAtMs;
    reading.moistureSeen = true;
    reading.lastMoistureMs = receivedAtMs;
    publishedReading = reading;
    portEXIT_CRITICAL(&sensorsMux);
    sensorDataDirty = true;
    if (msv4)
    {
      waterBeaconRequestedAtMs = receivedAtMs;
      waterBeaconRequested = true;
    }

    // Queue this immutable wake before another advertisement can overwrite sensors[].
    // Duplicate BLE packets for the same wake returned above, so each queued item is one
    // real receiver-observed sample rather than one row per repeated advertisement frame.
    if (!enqueueHistoryReading(sensorId, publishedReading))
    {
      Serial.print("[Treebeard cloud] history queue full; dropped sensor ");
      Serial.print(sensorId);
      Serial.print(" wake ");
      Serial.println(wake);
    }
#if TREEBEARD_ENABLE_WIFI
    // The receiver's own hourly record for the MSV4 slope rule (SlopeLocal.h), cloud or not.
    slopeLocalIngest(sensorId, publishedReading);
#endif

#if TREEBEARD_DEBUG_READINGS
    Serial.print("[Treebeard debug] sensor ");
    Serial.print(sensorId);
    Serial.print(" wake ");
    Serial.print(wake);
    Serial.print(" hasRaw=");
    Serial.print(hasRaw);
    Serial.print(" rawBatteryMv=");
    Serial.print(rawBatteryMv);
    Serial.print(" rawCharging=");
    Serial.print(rawCharging);
    Serial.print(" batteryPercent=");
    Serial.print(batteryPercent);
    Serial.print(" rawMoistureKHz=");
    Serial.print(rawMoistureKHz);
    Serial.print(" rawFdcCounts=");
    Serial.print(rawFdcCounts);
    Serial.print(" measuredMoisture=");
    Serial.print(moisture);
    Serial.print(" displayMoisture=");
    Serial.print(displayMoisture);
    if (temperatureCompensationResult.valid)
    {
      Serial.print(" tempCompLogRatioPpm=");
      Serial.print(temperatureCompensationResult.logRatioPpm);
      Serial.print(" tempCompMode=");
      Serial.print(temperatureCompensationModeName(temperatureCompensationResult.effectiveMode));
      Serial.print(" tempCompConfidence=");
      Serial.print(temperatureCompensationResult.confidencePercent);
      Serial.print(" tempCompGain=");
      Serial.print(temperatureCompensationResult.gainPerC, 6);
      Serial.print(" tempCompEpoch=");
      Serial.print(temperatureCompensationResult.epoch);
    }
    if (hasMsv3Diagnostics)
    {
      Serial.print(" tankPhase=");
      Serial.print(tankPhase);
      Serial.print(" boardTempQ4C=");
      Serial.print(boardTempValid ? rawBoardTempQuarterC : 0);
      Serial.print(" boardTempValid=");
      Serial.print(boardTempValid);
      Serial.print(" bareTankFdcCounts=");
      Serial.print(bareTankValid ? rawBareTankFdcCounts : 0);
      Serial.print(" bareTankValid=");
      Serial.print(bareTankValid);
    }
    Serial.println();
#endif

    // Do not schedule cloud work from packet reception. The periodic uploader drains all
    // queued wakes at cloudSyncIntervalSeconds cadence, so retaining every sample no longer
    // requires turning frequent BLE advertisements into frequent TLS handshakes.
  }
};

void bleScanTask(void* parameter)
{
  (void)parameter;
  for (;;)
  {
    if (cloudRadioExclusive || backlightTestBlePaused)
    {
      vTaskDelay(pdMS_TO_TICKS(BLE_SCAN_IDLE_MS));
      continue;
    }
    if (bleScan != nullptr)
    {
      setBleCheckpoint("ble task: scan start");
      bleScanSessionStartMs = millis();
      bleScan->start(BLE_SCAN_SECONDS, false);
      // Active scanning holds reports that a cloud slot's stop() would otherwise discard.
      bleRedeliveringStoredResults = true;
      ble_scan_flush::deliverStoredResults(bleScan, bleScanCallbacks);
      bleRedeliveringStoredResults = false;
      bleScan->clearResults();
      setBleCheckpoint("ble task: scan done");
    }
    vTaskDelay(pdMS_TO_TICKS(BLE_SCAN_IDLE_MS));
  }
}
#endif

// See BLE_SCAN_RECYCLE_FREE_HEAP_BYTES. Runs on the cloud task, the one that already stops scans.
void serviceBleScanHeap()
{
#if TREEBEARD_ENABLE_BLE
  if (cloudRadioExclusive || bleScan == nullptr || !bleScan->isScanning() ||
      (uint32_t)(millis() - bleScanSessionStartMs) < BLE_SCAN_MIN_SESSION_MS)
  {
    return;
  }
  const uint32_t freeHeap = ESP.getFreeHeap();
  if (freeHeap >= BLE_SCAN_RECYCLE_FREE_HEAP_BYTES)
  {
    return;
  }
  if (freeHeap < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeap;
  bleScanRecycles++;
  bleScan->stop();
#endif
}
