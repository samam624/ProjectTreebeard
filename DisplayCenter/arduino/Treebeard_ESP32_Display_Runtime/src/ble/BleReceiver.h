// Listens to the probes: has each packet decoded (PacketDecoder.h), drops repeats, and hands every new reading to the
// latest-reading store, the history queue and the watering record.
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

extern volatile bool backlightTestBlePaused;  // display/BacklightTest.h: a sweep can pause scanning

#if TREEBEARD_ENABLE_BLE
#include "BleScanFlush.h"
#include "PacketDecoder.h"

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

    ProbePacket packet;
    if (!packet.decode(buffer, len))
    {
      return;
    }
    const uint8_t sensorId = packet.sensorId;
    const uint32_t wake = packet.wake;
    const int packetRssi = advertisedDevice.getRSSI();
    const uint32_t receivedAtMs = millis();

    if (!packet.readingValid)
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
      if (packet.hasRaw)
      {
        faulted.rawBatteryMv = packet.rawBatteryMv;
        faulted.rawCharging = packet.rawCharging;
        faulted.batteryPercent = calibrateRawBattery(sensorId, (float)packet.rawBatteryMv, packet.msv4, packet.wideRaw);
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
    if (packet.caplessTank)
    {
      // No reference exists by design. Report the derived channel as off rather than leaving the
      // UI indefinitely claiming that a model with no possible input is still "learning".
      temperatureCompensationResult.configuredMode = TEMPERATURE_COMPENSATION_OFF;
      temperatureCompensationResult.effectiveMode = TEMPERATURE_COMPENSATION_OFF;
    }
    else if (packet.msv4)
    {
      // Same reasoning: this learner models an FDC tank against a bare reference, and MSV4 has
      // neither. Its temperature correction is the fixed one in calibrateMsv4Moisture().
      temperatureCompensationResult.configuredMode = TEMPERATURE_COMPENSATION_OFF;
      temperatureCompensationResult.effectiveMode = TEMPERATURE_COMPENSATION_OFF;
    }
    else if (packet.wideRaw && packet.hasMsv3Diagnostics && packet.boardTempValid && packet.bareTankValid)
    {
      temperatureCompensationResult = updateTemperatureCompensation(
          sensorId, packet.rawFdcCounts, packet.rawBareTankFdcCounts,
          packet.rawBoardTempQuarterC, packet.tankPhase, receivedAtMs, probeRestarted);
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
    if (packet.hasRaw)
    {
      packet.batteryPercent = calibrateRawBattery(sensorId, (float)packet.rawBatteryMv, packet.msv4, packet.wideRaw);
    }
    const bool useTemperatureCompensatedPresentation =
        temperatureCompensationResult.valid &&
        temperatureCompensationResult.effectiveMode == TEMPERATURE_COMPENSATION_ACTIVE;
    // 2026-12-11: shown as measured, no smoothing (maintainer: the display must update as
    // soon as a reading arrives). Only the MSV3 temperature compensation, a correction rather
    // than a filter, still changes what is shown.
    const uint16_t displayMoisture = useTemperatureCompensatedPresentation
        ? temperatureCompensationResult.equivalentMoisture
        : packet.moisture;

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
    if (packet.msv4)
    {
      // Before the fields below are overwritten. tankPhase 1 = measured on this wake. A repeat
      // carrying a different resistance or Cm/Cd means the measuring packet was missed; it happened
      // after the last packet heard, so that time is the oldest it can be.
      if (packet.tankPhase != 0)
      {
        reading.msv4MeasuredMs = receivedAtMs;
        reading.msv4MeasuredAtLeast = false;
      }
      else if (!reading.moistureSeen || !reading.msv4)
      {
        reading.msv4MeasuredMs = receivedAtMs;
        reading.msv4MeasuredAtLeast = true;
      }
      else if (packet.rawFdcCounts != reading.rawFdcCounts || packet.rawBareTankFdcCounts != reading.rawBareTankFdcCounts)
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
    reading.measuredMoisture = packet.moisture;
    reading.batteryPercent = packet.batteryPercent;
    reading.hasRaw = packet.hasRaw;
    reading.wideRaw = packet.wideRaw;
    reading.rawMoistureKHz = packet.rawMoistureKHz;
    reading.rawFdcCounts = packet.rawFdcCounts;
    reading.rawBatteryMv = packet.rawBatteryMv;
    reading.rawCharging = packet.rawCharging;
    reading.hasMsv3Diagnostics = packet.hasMsv3Diagnostics;
    reading.boardTempValid = packet.boardTempValid;
    reading.rawBoardTempQuarterC = packet.rawBoardTempQuarterC;
    reading.bareTankValid = packet.bareTankValid;
    reading.rawBareTankFdcCounts = packet.rawBareTankFdcCounts;
    reading.caplessTank = packet.caplessTank;
    reading.msv4 = packet.msv4;
    reading.msv4DieTempValid = packet.msv4DieTempValid;
    reading.msv4DieTempQuarterC = packet.msv4DieTempQuarterC;
    reading.msv4FitRmsE4 = packet.msv4FitRmsE4;
    reading.msv4CpDeciPf = packet.msv4CpDeciPf;
    reading.tankPhase = packet.tankPhase;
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
    // After the line above, so the answer for the probe's LED can wait for what this reading changes.
    if (packet.msv4)
    {
      waterBeaconRequestedAtMs = receivedAtMs;
      waterBeaconRequested = true;
    }

#if TREEBEARD_DEBUG_READINGS
    Serial.print("[Treebeard debug] sensor ");
    Serial.print(sensorId);
    Serial.print(" wake ");
    Serial.print(wake);
    Serial.print(" hasRaw=");
    Serial.print(packet.hasRaw);
    Serial.print(" rawBatteryMv=");
    Serial.print(packet.rawBatteryMv);
    Serial.print(" rawCharging=");
    Serial.print(packet.rawCharging);
    Serial.print(" batteryPercent=");
    Serial.print(packet.batteryPercent);
    Serial.print(" rawMoistureKHz=");
    Serial.print(packet.rawMoistureKHz);
    Serial.print(" rawFdcCounts=");
    Serial.print(packet.rawFdcCounts);
    Serial.print(" measuredMoisture=");
    Serial.print(packet.moisture);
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
    if (packet.hasMsv3Diagnostics)
    {
      Serial.print(" tankPhase=");
      Serial.print(packet.tankPhase);
      Serial.print(" boardTempQ4C=");
      Serial.print(packet.boardTempValid ? packet.rawBoardTempQuarterC : 0);
      Serial.print(" boardTempValid=");
      Serial.print(packet.boardTempValid);
      Serial.print(" bareTankFdcCounts=");
      Serial.print(packet.bareTankValid ? packet.rawBareTankFdcCounts : 0);
      Serial.print(" bareTankValid=");
      Serial.print(packet.bareTankValid);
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
