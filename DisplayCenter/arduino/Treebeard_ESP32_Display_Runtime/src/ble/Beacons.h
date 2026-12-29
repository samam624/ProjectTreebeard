// The three things this receiver sends over Bluetooth, one at a time on its one advertiser: WATER NOW for the MSV4
// probes' LEDs, a bench command, and a plain named beacon to measure its own signal with.
#pragma once

#include "WaterBeacon.h"

#if TREEBEARD_ENABLE_BLE
// The one way this sketch starts Bluetooth; a second call does nothing. It asks for +20 dBm, the most this chip sends, where the
// library's default is +9 (2026-12-26). The Bluetooth repeater sends at +20, so at +9 it could be heard here and not hear the
// answer. This covers all this receiver sends: the three things below, and the scan requests that fetch a probe's raw sweep. How
// well it hears does not change.
bool startBluetooth(const char* name)
{
  if (!BLEDevice::init(name)) return false;
  BLEDevice::setPower(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_ADV);
  BLEDevice::setPower(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_SCAN);
  return true;
}

// BLEDevice::getPower() knows no level above +9 and returns -128. The chip's levels go up in steps of 3 dB from -24, and the last is +20.
int bluetoothSendDbm()
{
  const int level = (int)esp_ble_tx_power_get(ESP_BLE_PWR_TYPE_ADV);
  return level == (int)ESP_PWR_LVL_P20 ? 20 : level * 3 - 24;
}
#endif

// ---- WATER NOW for the probes' own LEDs: receiver -> MSV4 probe, connectionless (2026-12-12) ----
//
// An MSV4 probe built with -WaterBlink listens for up to 1.5 s once its 5 s advertising window has
// closed. So each new MSV4 packet asks for this long on air, which covers a packet caught at the
// very start of the window plus the listen. See serviceWaterBeacon() and WaterBeacon.h.
const uint32_t WATER_BEACON_BROADCAST_MS = 8000;
// A new reading may end a plant's alert, or give the first answer after a restart, so the answer waits for it to be worked out, a
// fraction of a second.
// Not longer than this: then the last answer goes out.
const uint32_t WATER_BEACON_WAIT_MS = 2000;
volatile bool waterBeaconRequested = false;   // set by the BLE callback, taken by loop()
volatile uint32_t waterBeaconRequestedAtMs = 0;
bool waterBeaconActive = false;
uint32_t waterBeaconUntilMs = 0;
uint16_t waterBeaconKnown = 0;                // masks last put on air, for GET /water-beacon
uint16_t waterBeaconWater = 0;
bool waterBeaconQuiet = false;
uint32_t waterBeaconSends = 0;
uint32_t waterBeaconLastSendMs = 0;
// Bench check: says WATER NOW for one sensor for a while, on the beacon only (never on a card, in
// the history or in the cloud). POST /water-beacon. 0 = off; a restart clears it.
uint8_t waterBeaconTestSensor = 0;
uint32_t waterBeaconTestUntilMs = 0;

// ---- Bench command beacon: receiver -> probe, connectionless ----
//
// ABI shared with benchCommandScanCallback() in MSV3_Probe_Bringup_Test.ino; that function's
// comment is the authoritative description, including why the direction is receiver-advertises /
// probe-scans rather than the other way round, and the explicit statement that this channel is
// unauthenticated and therefore carries nothing but a light.
//
// "TBCM" is a third magic, distinct from both "MSV2" and "MSV3", so a command can never be
// parsed as sensor data nor sensor data as a command.
const uint8_t BENCH_CMD_MAGIC[] = { 'T', 'B', 'C', 'M' };
const uint8_t BENCH_CMD_TARGET_ALL = 0xFF;
const uint8_t BENCH_CMD_OP_IDENTIFY = 0x01;
const size_t BENCH_CMD_PACKET_LEN = 14;
// How long one command stays on air. Long enough that a probe scanning at 50% duty cannot miss
// it, short enough that the radio is back to plain scanning almost immediately.
const uint32_t BENCH_CMD_BROADCAST_MS = 2500;
uint32_t benchCommandUntilMs = 0;
uint32_t benchCommandCounter = 0;
bool benchCommandAdvertising = false;
// Randomised once, lazily, on the first command after boot. The probe compares the counter only
// within one session, because the counter alone restarts at 1 on every receiver boot and would
// then collide with the last value a probe already acted on -- measured 2026-09-21, and it made
// the first identify after a receiver reflash silently do nothing. See
// benchCommandScanCallback()'s comment in MSV3_Probe_Bringup_Test.ino.
uint16_t benchCommandSessionId = 0;

// The receiver otherwise never transmits over BLE (it only scans), so a PC has nothing to
// measure its BLE signal from. "ble-beacon <s>" puts a plain named beacon on air for that.
bool rssiBeaconActive = false;
uint32_t rssiBeaconUntilMs = 0;

// Whether this receiver has a WATER NOW answer for an MSV4 probe, and what it is: the card's own
// (readCardMoisture()), from the same waterVerdict(), so the probe's LED and the card cannot disagree.
// No answer while the card reads "--", LEARNING or UNCERTAIN.
bool waterNowAnswer(uint8_t sensorId, bool& waterNow)
{
  SensorReading reading;
  if (!copySensorReading(sensorId, reading) || !reading.msv4 || moistureStale(&reading))
  {
    return false;
  }
  portENTER_CRITICAL(&cardSettingsMux);
  const BeaconCardMode mode = beaconCardModes[sensorId];
  portEXIT_CRITICAL(&cardSettingsMux);
  if (mode == BeaconCardMode::Absent) return false;
  if (mode == BeaconCardMode::Manual)
  {
    waterNow = false;  // An explicit OK clears any alert held from before auto was switched off.
    return true;
  }
  AutoCalState learned;
  if (!copyAutoCalState(sensorId, learned) || !learned.ready || !learned.region)
  {
    return false;
  }
  waterNow = waterVerdict(learned.verdict, reading.moisture, learned.dryBound, learned.wetBound) != WaterVerdict::Ok;
  return true;
}

void stopWaterBeacon()
{
#if TREEBEARD_ENABLE_BLE
  if (!waterBeaconActive)
  {
    return;
  }
  waterBeaconActive = false;
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (advertising != nullptr)
  {
    advertising->stop();
  }
#endif
}

// From loop(), like the two beacons it shares the advertiser with, so none of them can race.
void serviceWaterBeacon(uint32_t now)
{
#if TREEBEARD_ENABLE_BLE
  if (waterBeaconTestSensor != 0 && (int32_t)(now - waterBeaconTestUntilMs) >= 0)
  {
    waterBeaconTestSensor = 0;
  }
  if (waterBeaconActive && (int32_t)(now - waterBeaconUntilMs) >= 0)
  {
    stopWaterBeacon();
  }
  if (!waterBeaconRequested)
  {
    return;
  }
  const uint32_t untilMs = waterBeaconRequestedAtMs + WATER_BEACON_BROADCAST_MS;
  if ((int32_t)(now - untilMs) >= 0)
  {
    waterBeaconRequested = false;  // too late for that wake; the probe asks again at its next
    return;
  }
  // A bench command or the RSSI beacon owns the advertiser, or an upload owns the radio. All are
  // over in seconds, so the request waits.
  if (benchCommandAdvertising || rssiBeaconActive || cloudRadioExclusive)
  {
    return;
  }
#if TREEBEARD_ENABLE_WIFI
  // Signed: loop() read `now` before a packet that came in just since.
  if ((int32_t)(now - waterBeaconRequestedAtMs) < (int32_t)WATER_BEACON_WAIT_MS && slopeLocalJudging())
  {
    return;
  }
#endif
  waterBeaconRequested = false;

  uint16_t known = 0;
  uint16_t water = 0;
  for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
  {
    bool waterNow = false;
    if (waterNowAnswer(sensorId, waterNow))
    {
      known |= water_beacon::sensorBit(sensorId);
      if (waterNow) water |= water_beacon::sensorBit(sensorId);
    }
  }
  if (waterBeaconTestSensor != 0)
  {
    known |= water_beacon::sensorBit(waterBeaconTestSensor);
    water |= water_beacon::sensorBit(waterBeaconTestSensor);
  }
  // The probes have no clock, so their LEDs' quiet hours travel with the answer. On a receiver
  // nobody has ever told the time they may blink: a light is not a noise. A bench check always shows.
  const bool quiet = waterBeaconTestSensor == 0 && ledsQuietNow();
  waterBeaconKnown = known;
  waterBeaconWater = water;
  waterBeaconQuiet = quiet;
  // Nothing to say: stay off the air. A probe that hears nothing keeps its LED off.
  if (known == 0)
  {
    stopWaterBeacon();
    return;
  }

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (advertising == nullptr)
  {
    return;
  }
  stopWaterBeacon();
  uint8_t payload[water_beacon::PACKET_LEN];
  water_beacon::buildPacket(known, water, quiet, payload);
  // String(ptr, len) and the backend split below: see benchSendCommand()'s comments for both.
  BLEAdvertisementData advertisementData;
  advertisementData.setFlags(0x06);  // LE General Discoverable, BR/EDR not supported
  advertisementData.setManufacturerData(String((const char*)payload, sizeof(payload)));
  if (!advertising->setAdvertisementData(advertisementData))
  {
    return;
  }
  advertising->setScanResponse(false);
#if defined(CONFIG_NIMBLE_ENABLED)
  advertising->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
#elif defined(CONFIG_BLUEDROID_ENABLED)
  advertising->setAdvertisementType(ADV_TYPE_NONCONN_IND);
#endif
  if (!advertising->start())
  {
    return;
  }
  waterBeaconActive = true;
  waterBeaconUntilMs = untilMs;
  waterBeaconLastSendMs = now;
  waterBeaconSends++;
#else
  (void)now;
#endif
}

String waterBeaconJson()
{
  const uint32_t now = millis();
  StaticJsonDocument<256> doc;
  doc["ok"] = true;
  doc["onAir"] = waterBeaconActive;
  doc["knownMask"] = waterBeaconKnown;   // bit (sensorId - 1)
  doc["waterMask"] = waterBeaconWater;
  doc["quiet"] = waterBeaconQuiet;       // LEDs told to stay dark
  doc["sends"] = waterBeaconSends;
  if (waterBeaconSends > 0) doc["lastSendAgeMs"] = now - waterBeaconLastSendMs;
  doc["testSensor"] = waterBeaconTestSensor;
  if (waterBeaconTestSensor != 0) doc["testLeftMs"] = waterBeaconTestUntilMs - now;
  String out;
  serializeJson(doc, out);
  return out;
}

// Puts one command on air for BENCH_CMD_BROADCAST_MS. Returns false if BLE is not up, so the
// caller can say so rather than silently appearing to work.
//
// The counter is monotonic per boot and is what makes a probe act once on a command it will hear
// dozens of times during the broadcast window. See benchCommandScanCallback()'s replay handling,
// which also tolerates this counter restarting when the receiver reboots.
bool benchSendCommand(uint8_t targetSensorId, uint8_t opcode)
{
#if !TREEBEARD_ENABLE_BLE
  (void)targetSensorId;
  (void)opcode;
  return false;
#else
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (advertising == nullptr)
  {
    return false;
  }

  // One advertiser, and a person is waiting for this command: the water beacon gives way.
  stopWaterBeacon();

  if (benchCommandSessionId == 0)
  {
    // esp_random() is seeded by the RF/entropy hardware once WiFi or BLE is up, which it is by
    // the time any command can be sent. Zero is reserved as "not yet drawn", so retry past it.
    while (benchCommandSessionId == 0)
    {
      benchCommandSessionId = (uint16_t)(esp_random() & 0xFFFF);
    }
  }
  benchCommandCounter++;
  uint8_t payload[BENCH_CMD_PACKET_LEN];
  payload[0] = (uint8_t)(MSV2_COMPANY_ID & 0xFF);
  payload[1] = (uint8_t)((MSV2_COMPANY_ID >> 8) & 0xFF);
  memcpy(&payload[2], BENCH_CMD_MAGIC, sizeof(BENCH_CMD_MAGIC));
  payload[6] = targetSensorId;
  payload[7] = opcode;
  payload[8] = (uint8_t)(benchCommandCounter & 0xFF);
  payload[9] = (uint8_t)((benchCommandCounter >> 8) & 0xFF);
  payload[10] = (uint8_t)((benchCommandCounter >> 16) & 0xFF);
  payload[11] = (uint8_t)((benchCommandCounter >> 24) & 0xFF);
  payload[12] = (uint8_t)(benchCommandSessionId & 0xFF);
  payload[13] = (uint8_t)((benchCommandSessionId >> 8) & 0xFF);

  // String(ptr, len), never String(ptr). The counter above routinely contains zero bytes and a
  // NUL-terminated construction would truncate the payload mid-field - the probe would then see
  // a short packet and drop it, which looks exactly like a radio problem.
  BLEAdvertisementData advertisementData;
  advertisementData.setFlags(0x06);  // LE General Discoverable, BR/EDR not supported
  advertisementData.setManufacturerData(String((const char*)payload, sizeof(payload)));
  if (!advertising->setAdvertisementData(advertisementData))
  {
    return false;
  }
  advertising->setScanResponse(false);
  // Non-connectable. This receiver has never advertised before and runs no GATT server; the
  // default connectable type would invite any phone in the room to open a connection to it,
  // which is both pointless and radio time taken away from scanning.
  //
  // BACKEND-DEPENDENT, and NOT interchangeable. setAdvertisementType() forwards its argument to
  // two different fields: esp_ble_adv_params_t::adv_type under Bluedroid, and
  // ble_gap_adv_params::conn_mode under NimBLE (see BLEAdvertising.cpp). This build is
  // NimBLE-backed, where the correct value is BLE_GAP_CONN_MODE_NON (0); passing Bluedroid's
  // ADV_TYPE_NONCONN_IND (3) there would set an out-of-range connection mode, not a
  // non-connectable advertisement. Mirroring the library's own #if split is the only way to be
  // right on both.
#if defined(CONFIG_NIMBLE_ENABLED)
  advertising->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
#elif defined(CONFIG_BLUEDROID_ENABLED)
  advertising->setAdvertisementType(ADV_TYPE_NONCONN_IND);
#endif
  advertising->start();
  benchCommandAdvertising = true;
  benchCommandUntilMs = millis() + BENCH_CMD_BROADCAST_MS;
  return true;
#endif
}

// Takes the command back off air once its window closes. Called unconditionally from loop(), so
// a command's broadcast window ends on time whether or not anyone is still looking at /bench.
void serviceBenchCommandBroadcast()
{
#if TREEBEARD_ENABLE_BLE
  if (!benchCommandAdvertising)
  {
    return;
  }
  if ((int32_t)(millis() - benchCommandUntilMs) < 0)
  {
    return;
  }
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (advertising != nullptr)
  {
    advertising->stop();
  }
  benchCommandAdvertising = false;
#endif
}

void startRssiBeacon(uint32_t seconds)
{
#if !TREEBEARD_ENABLE_BLE
  (void)seconds;
  Serial.println("[Treebeard beacon] BLE disabled in this build");
#else
  if (benchCommandAdvertising)
  {
    Serial.println("[Treebeard beacon] busy: a bench command is on air; try again in a few seconds");
    return;
  }
  // A no-op when the scanner already brought BLE up. In the WiFi setup portal the scanner is
  // deferred, so this is the first init, and BLE then stays up until the next reboot.
  if (!startBluetooth("MSV2-DISPLAY"))
  {
    Serial.println("[Treebeard beacon] BLE init failed");
    return;
  }
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (advertising == nullptr)
  {
    Serial.println("[Treebeard beacon] no advertiser");
    return;
  }
  stopWaterBeacon();
  BLEAdvertisementData advertisementData;
  advertisementData.setFlags(0x06);  // LE General Discoverable, BR/EDR not supported
  advertisementData.setName("MSV2-DISPLAY");
  advertising->setAdvertisementData(advertisementData);
  advertising->setScanResponse(false);
  // Non-connectable, with the same backend split as benchSendCommand() - see its comment.
#if defined(CONFIG_NIMBLE_ENABLED)
  advertising->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
#elif defined(CONFIG_BLUEDROID_ENABLED)
  advertising->setAdvertisementType(ADV_TYPE_NONCONN_IND);
#endif
  advertising->start();
  rssiBeaconActive = true;
  rssiBeaconUntilMs = millis() + seconds * 1000UL;
  Serial.printf("[Treebeard beacon] on air %lu s as MSV2-DISPLAY address=%s txPowerDbm=%d rawLevel=%d\n",
    (unsigned long)seconds, BLEDevice::getAddress().toString().c_str(), bluetoothSendDbm(),
    (int)esp_ble_tx_power_get(ESP_BLE_PWR_TYPE_ADV));
#endif
}

void serviceRssiBeacon()
{
#if TREEBEARD_ENABLE_BLE
  if (!rssiBeaconActive || (int32_t)(millis() - rssiBeaconUntilMs) < 0)
  {
    return;
  }
  rssiBeaconActive = false;
  // A bench command that started since owns the advertiser now; its own service stops it.
  if (!benchCommandAdvertising)
  {
    BLEAdvertising* advertising = BLEDevice::getAdvertising();
    if (advertising != nullptr)
    {
      advertising->stop();
    }
  }
  Serial.println("[Treebeard beacon] off air");
#endif
}
