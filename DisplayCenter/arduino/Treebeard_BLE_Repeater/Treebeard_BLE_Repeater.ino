// Treebeard Bluetooth repeater, for an ESP32-S3 in a wall outlet between a far probe and the receiver.
//
// It hears a probe's reading and sends the same packet again, louder and for longer, until the receiver answers. It passes the
// receiver's water answer back, so a far probe can still blink. It needs no Wi-Fi and no setup, and no change to the probes or
// the receiver. The rules are in RepeaterCore.h; how to use it is in DisplayCenter/docs/BLE_REPEATER.md.
//
// Light: blue = no MSV4 probe heard yet, yellow = sending, green = the receiver answered the last reading, red = it did not.
// Serial (115200): one line per reading and answer; send "s" for the state.
//
// Build and flash with DisplayCenter/scripts/arduino_repeater.ps1.
#include <Arduino.h>
#include <BLEDevice.h>
#include <host/ble_gap.h>

#include "RepeaterCore.h"

#if !defined(CONFIG_NIMBLE_ENABLED)
#error "This sketch talks to NimBLE directly. Build it for an ESP32-S3 with arduino-esp32 3.3 or newer."
#endif

#ifndef REPEATER_LED_PIN
#define REPEATER_LED_PIN 35  // the RGB light on M5Stack's AtomS3 family
#endif

const char BUILD_NAME[] = "ble-repeater-v1";
const uint32_t SLOT_MS = 200;
const uint32_t LED_SHOWS_IN_QUIET_HOURS_MS = 30UL * 60UL * 1000UL;  // after power-on, so it can be placed at night
const uint32_t RADIO_SILENCE_RESTART_MS = 60UL * 60UL * 1000UL;
const uint8_t LED_LEVEL = 10;  // of 255: enough to see, not to light a room

struct HeardAdvert
{
  uint8_t len;
  int8_t rssi;
  uint8_t data[repeater::ADVERT_MAX_LEN];
};

QueueHandle_t heardQueue = nullptr;
volatile uint32_t lastAdvertMs = 0;  // of any device
volatile uint32_t droppedAdverts = 0;
repeater::Repeater rules;
repeater::Packet onAir;
uint32_t slotStartedMs = 0;
uint32_t readingsHeard = 0;
uint32_t sendFailures = 0;
repeater::Status shownStatus = repeater::Status::Nothing;

// On NimBLE's own task: keep only our packets and leave the rest to loop().
int onGapEvent(ble_gap_event* event, void*)
{
  if (event->type != BLE_GAP_EVENT_DISC) return 0;
  lastAdvertMs = millis();
  const uint8_t* data = nullptr;
  size_t len = 0;
  if (event->disc.length_data > repeater::ADVERT_MAX_LEN ||
      repeater::find(event->disc.data, event->disc.length_data, data, len) == repeater::Kind::Other)
  {
    return 0;
  }
  HeardAdvert heard;
  heard.len = event->disc.length_data;
  heard.rssi = event->disc.rssi;
  memcpy(heard.data, event->disc.data, heard.len);
  if (xQueueSend(heardQueue, &heard, 0) != pdTRUE) droppedAdverts++;
  return 0;
}

void startScan()
{
  ble_gap_disc_params params = {};
  params.itvl = BLE_GAP_SCAN_ITVL_MS(100);
  params.window = BLE_GAP_SCAN_WIN_MS(70);  // the rest is room to send in
  params.passive = 1;
  params.filter_duplicates = 0;
  const int rc = ble_gap_disc(BLE_OWN_ADDR_PUBLIC, BLE_HS_FOREVER, &params, onGapEvent, nullptr);
  if (rc != 0) Serial.printf("scan did not start: %d\n", rc);
}

void putOnAir(const repeater::Packet& packet)
{
  if (packet.len == onAir.len && memcmp(packet.bytes, onAir.bytes, packet.len) == 0 && (packet.len == 0 || ble_gap_adv_active()))
  {
    return;
  }
  if (ble_gap_adv_active()) ble_gap_adv_stop();
  onAir = packet;
  if (packet.len == 0) return;
  int rc = ble_gap_adv_set_data(packet.bytes, packet.len);
  if (rc == 0)
  {
    ble_gap_adv_params params = {};
    params.conn_mode = BLE_GAP_CONN_MODE_NON;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    params.itvl_min = BLE_GAP_ADV_ITVL_MS(20);
    params.itvl_max = BLE_GAP_ADV_ITVL_MS(25);
    rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, nullptr, BLE_HS_FOREVER, &params, onGapEvent, nullptr);
  }
  if (rc != 0)
  {
    sendFailures++;
    onAir = repeater::Packet();  // try again at the next slot
    if (sendFailures <= 5) Serial.printf("send failed: %d\n", rc);
  }
}

void showStatus(uint32_t now)
{
  uint8_t red = 0, green = 0, blue = 0;
  if (!rules.quiet(now) || now < LED_SHOWS_IN_QUIET_HOURS_MS)
  {
    switch (rules.status())
    {
      case repeater::Status::Nothing: blue = LED_LEVEL; break;
      case repeater::Status::Sending: red = green = LED_LEVEL; break;
      case repeater::Status::Answered: green = LED_LEVEL; break;
      case repeater::Status::NoAnswer: red = LED_LEVEL; break;
    }
  }
  static uint32_t shown = 0xFFFFFFFF;
  const uint32_t colour = ((uint32_t)red << 16) | ((uint32_t)green << 8) | blue;
  if (colour != shown) rgbLedWrite(REPEATER_LED_PIN, red, green, blue);
  shown = colour;
}

// BLEDevice::getPower() knows no level above +9 dBm. The chip's levels go up in steps of 3 dB from -24, and the last is +20.
int sendDbm()
{
  const int level = (int)esp_ble_tx_power_get(ESP_BLE_PWR_TYPE_ADV);
  return level == (int)ESP_PWR_LVL_P20 ? 20 : level * 3 - 24;
}

const char* statusName(repeater::Status status)
{
  switch (status)
  {
    case repeater::Status::Sending: return "sending";
    case repeater::Status::Answered: return "answered by the receiver";
    case repeater::Status::NoAnswer: return "no answer from the receiver";
    default: return "no MSV4 reading yet";
  }
}

void printState(uint32_t now)
{
  uint32_t answerMs = 0;
  const bool heard = rules.receiverHeard(answerMs);
  Serial.printf("%s: up %lu s, %lu readings, last: %s, power %+d dBm, dropped %lu, send failures %lu, free heap %lu\n", BUILD_NAME,
                (unsigned long)(now / 1000), (unsigned long)readingsHeard, statusName(rules.status()), sendDbm(),
                (unsigned long)droppedAdverts, (unsigned long)sendFailures, (unsigned long)ESP.getFreeHeap());
  if (heard) Serial.printf("receiver last heard %lu s ago\n", (unsigned long)((now - answerMs) / 1000));
  else Serial.println("receiver not heard yet");
}

void setup()
{
  Serial.begin(115200);
  rgbLedWrite(REPEATER_LED_PIN, 0, 0, LED_LEVEL);
  heardQueue = xQueueCreate(64, sizeof(HeardAdvert));
  BLEDevice::init("");
  BLEDevice::setPower(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_ADV);
  BLEDevice::setPower(ESP_PWR_LVL_P20, ESP_BLE_PWR_TYPE_DEFAULT);
  startScan();
  lastAdvertMs = millis();
  printState(millis());
}

void loop()
{
  HeardAdvert heard;
  while (xQueueReceive(heardQueue, &heard, 0) == pdTRUE)
  {
    if (rules.hear(heard.data, heard.len, millis()) != repeater::Heard::NewReading) continue;
    readingsHeard++;
    const uint8_t* data = nullptr;
    size_t len = 0;
    repeater::find(heard.data, heard.len, data, len);
    Serial.printf("sensor %u wake %lu at %d dBm: sending\n", data[6],
                  (unsigned long)(data[7] | (data[8] << 8) | ((uint32_t)data[9] << 16)), heard.rssi);
    slotStartedMs = millis() - SLOT_MS;  // send it now, not at the next slot
  }

  const uint32_t now = millis();
  if (now - slotStartedMs >= SLOT_MS)
  {
    slotStartedMs = now;
    putOnAir(rules.next(now));
  }
  if (rules.status() != shownStatus)
  {
    shownStatus = rules.status();
    if (shownStatus != repeater::Status::Sending) Serial.println(statusName(shownStatus));
  }
  showStatus(now);

  static uint32_t scanCheckedMs = 0;
  if (now - scanCheckedMs >= 1000)
  {
    scanCheckedMs = now;
    if (!ble_gap_disc_active()) startScan();
  }
  if (now - lastAdvertMs > RADIO_SILENCE_RESTART_MS && (int32_t)(now - lastAdvertMs) > 0)
  {
    Serial.println("nothing heard from any device for an hour: restarting");
    ESP.restart();
  }
  while (Serial.available())
  {
    if (Serial.read() == 's') printState(now);
  }
  delay(5);
}
