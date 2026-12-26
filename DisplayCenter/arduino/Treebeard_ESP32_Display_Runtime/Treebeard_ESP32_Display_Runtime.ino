/*********************************************************************
  Treebeard ESP32 BLE advertisement display runtime.

  Flash this sketch once. After that, update the screen layout by pushing
  ui.json over WiFi:

    python scripts/push_display_ui.py --file ui/display_default.json

  Arduino library requirements:
    - ESP32 board package
    - GFX Library for Arduino
    - ArduinoJson
    - XPT2046_Touchscreen

  The board starts an access point named Display-Center by default (MSV2-Display before rename-pass2-v3):
    SSID:     Display-Center
    password: none
    updater:  http://192.168.4.1/ui
    status:   http://192.168.4.1/data
*********************************************************************/

// Bring-up stage:
//   0 = serial-only safe boot
//   1 = display-only smoke test
//   2 = display + WiFi updater runtime, BLE off
//   3 = full runtime with BLE scanning
#define TREEBEARD_BRINGUP_STAGE 3

#define TREEBEARD_SAFE_BOOT (TREEBEARD_BRINGUP_STAGE == 0)
#define TREEBEARD_DISPLAY_TEST (TREEBEARD_BRINGUP_STAGE == 1)
#define TREEBEARD_ENABLE_DISPLAY (TREEBEARD_BRINGUP_STAGE >= 1)
#define TREEBEARD_ENABLE_WIFI (TREEBEARD_BRINGUP_STAGE >= 2)
#define TREEBEARD_ENABLE_BLE (TREEBEARD_BRINGUP_STAGE >= 3)
#define TREEBEARD_SAFE_BOOT_LED_PIN 2
#define TREEBEARD_SAFE_BOOT_BLINK_MS 500
// 2026-09-02: build-tag prefix changed MSV2 -> Treebeard with the project rename. Given its
// own date/suffix rather than reusing the 2026-08-31 one, so the two prefixes never describe
// the same tag - every historical record at or before 2026-08-31 legitimately reads
// "MSV2 runtime build ..." because that is what those binaries actually reported.
#define TREEBEARD_BUILD_TAG "Treebeard runtime build 2026-12-25 phone-page-files-v1"

// 1 prints every accepted probe reading on the serial port, about 40 short writes each
// (arduino_display.ps1 -DebugReadings). Off in every image a receiver runs.
#ifndef TREEBEARD_DEBUG_READINGS
#define TREEBEARD_DEBUG_READINGS 0
#endif

#ifndef TREEBEARD_FORCE_WIFI_SETUP
#define TREEBEARD_FORCE_WIFI_SETUP 0
#endif

#include <Arduino.h>
#include "esp_heap_caps.h"
#include <math.h>
#if TREEBEARD_ENABLE_WIFI
#include <FS.h>
using fs::FS;
using fs::File;
#endif

#if TREEBEARD_ENABLE_DISPLAY
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include "PlantSpriteCatalog.h"
#endif

#if TREEBEARD_SAFE_BOOT || TREEBEARD_DISPLAY_TEST

void setup()
{
  pinMode(TREEBEARD_SAFE_BOOT_LED_PIN, OUTPUT);
  digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, LOW);

  Serial.begin(115200);
  uint32_t startMs = millis();
  while (millis() - startMs < 5000)
  {
    Serial.println("[Treebeard safe boot] waiting for serial");
    digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, !digitalRead(TREEBEARD_SAFE_BOOT_LED_PIN));
    delay(250);
  }

  Serial.println();
  Serial.println("[Treebeard safe boot] setup reached");
#if TREEBEARD_DISPLAY_TEST
  // Backlight is gated by Q2 (2N7002) on GPIO11, non-inverted -- see
  // Treebeard_ESP32_Backlight_Test. Arduino_GFX doesn't drive this pin itself,
  // so it has to be switched on explicitly or the panel stays dark even
  // though SPI init/draw succeeds.
  Serial.println("[Treebeard display test] enabling 75% backlight PWM (GPIO11)");
  if (!ledcAttach(11, 1000, 10))
  {
    Serial.println("[Treebeard display test] backlight PWM attach failed");
  }
  ledcWrite(11, 575); // 75%^2 perceived-brightness curve, 10-bit duty

  Serial.println("[Treebeard display test] initializing Arduino_GFX");
  Arduino_DataBus* testBus = new Arduino_ESP32SPI(14, 16, 12, 13, -1);
  Arduino_GFX* testGfx = new Arduino_ST7796(testBus, 15, 1, false, 320, 480);
  if (testBus == nullptr || testGfx == nullptr)
  {
    Serial.println("[Treebeard display test] allocation failed");
    return;
  }
  Serial.println("[Treebeard display test] allocation complete");

  Serial.println("[Treebeard display test] calling begin()");
  testGfx->begin();
  Serial.println("[Treebeard display test] begin() complete");

  Serial.println("[Treebeard display test] drawing");
  testGfx->setRotation(1);
  testGfx->fillScreen(0x0000);
  testGfx->setTextColor(0xFFFF, 0x0000);
  testGfx->setCursor(8, 8);
  testGfx->setTextSize(2);
  testGfx->println("Treebeard display test");
  testGfx->setTextColor(0x07E0, 0x0000);
  testGfx->setCursor(8, 32);
  testGfx->setTextSize(1);
  testGfx->println("If you see this, display works.");
  Serial.println("[Treebeard display test] init/draw complete");
#else
  Serial.println("[Treebeard safe boot] no display, WiFi, BLE, LittleFS, or ArduinoJson loaded");
#endif
  Serial.println("[Treebeard safe boot] GPIO 2 heartbeat active if your board has that LED");
  Serial.flush();
}

void loop()
{
  static uint32_t lastPrintMs = 0;
  static uint32_t lastBlinkMs = 0;
  static bool blinkState = false;
  uint32_t now = millis();

  if (now - lastBlinkMs >= TREEBEARD_SAFE_BOOT_BLINK_MS)
  {
    lastBlinkMs = now;
    blinkState = !blinkState;
    digitalWrite(TREEBEARD_SAFE_BOOT_LED_PIN, blinkState ? HIGH : LOW);
  }

  if (now - lastPrintMs >= 1000)
  {
    lastPrintMs = now;
    Serial.print("[Treebeard safe boot] alive ms=");
    Serial.println(now);
  }
}

#else

#include <ArduinoJson.h>
#if TREEBEARD_ENABLE_BLE
#include <BLEDevice.h>
#include <BLEScan.h>
#endif
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_partition.h>
#include <esp_cpu.h>
#include <soc/io_mux_reg.h>
#include <soc/gpio_reg.h>
#include <string.h>

#if TREEBEARD_ENABLE_WIFI
#include <LittleFS.h>
// 2026-08-31: for the postErrno diagnostic in runCloudSnapshotUploader() - lwIP sets errno on
// the failing socket call even though NetworkClientSecure collapses its return to -1.
#include <errno.h>
#include "MobileAppPage.h"
#include "MobileAppPageGz.h"
#include <DNSServer.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/platform.h>
#if defined(TREEBEARD_INCLUDE_WIFI_CREDENTIALS) && __has_include("WiFiCredentials.h")
#include "WiFiCredentials.h"
#endif

#endif

// Cloud HTTP/TLS and BLE scanning intentionally stay off the render/WebServer core.
// BLE gets the higher application-task priority so a due cloud request cannot delay the
// next scan window. The ESP32 BLE host/controller tasks retain their own higher priorities.
const UBaseType_t CLOUD_SYNC_TASK_PRIORITY = 1;
const UBaseType_t BLE_SCAN_TASK_PRIORITY = 2;
// 2026-09-02: stack sizes named rather than inlined at the xTaskCreate call sites, so
// /device can report size alongside high-water and a reader can see the real margin
// instead of having to cross-reference two places. Values unchanged from what was already
// being passed - only the loopTask size below is actually new.
const uint32_t CLOUD_SYNC_TASK_STACK_BYTES = 16384;
const uint32_t BLE_SCAN_TASK_STACK_BYTES = 8192;
// Arduino's loopTask default. It runs the WebServer, display rendering, touch handling and
// WiFi maintenance, and was the only task with no stack telemetry until 2026-09-02.
// Briefly raised to 12288 that day on the theory that sensorDataJson()'s
// StaticJsonDocument<8192> sat on this stack. It does not: ArduinoJson 7 (7.4.3 here)
// allocates JsonDocument on the HEAP, and StaticJsonDocument is only a deprecated alias.
// Measurement then showed loopTask peaking at 3,608 bytes with the default 8192 already
// giving ~56% headroom, so this was reverted - task stacks come out of the same heap that is
// this receiver's real constraint. Left as a named constant so /device can report it.
const uint32_t TREEBEARD_LOOP_TASK_STACK_BYTES = 8192;

#if TREEBEARD_ENABLE_WIFI
WebServer* serverPtr = nullptr;
DNSServer* dnsServerPtr = nullptr;
#define server (*serverPtr)
#define dnsServer (*dnsServerPtr)
#endif

// The modules, in the order they build on each other. They are headers under src/, so this is still one program, and
// each can use only what is above it. What each one owns: DisplayCenter/docs/RECEIVER_MODULES.md.
#include "src/Storage.h"
#include "src/ble/ProbePacket.h"
#include "src/ble/ReadingCalibration.h"
#include "src/watering/WaterVerdict.h"
#include "src/TemperatureCompensation.h"
#include "src/cloud/CloudState.h"
#include "src/SensorStore.h"
#include "src/HistoryStore.h"
#include "src/display/Panel.h"
#include "src/touch/TouchState.h"
#include "src/touch/TouchCalibration.h"
#include "src/BootDiagnostics.h"
#if TREEBEARD_ENABLE_WIFI
#include "src/watering/SlopeLocal.h"
#endif
#include "src/LiveClock.h"
#include "src/watering/CardAnswer.h"
#include "src/ble/Beacons.h"
#include "src/ble/BenchProbes.h"
#include "src/ble/BleReceiver.h"
#include "src/display/CardSlots.h"
#include "src/SoundController.h"
#include "src/cloud/CloudSettings.h"
#include "src/UiConfig.h"
#include "src/DeviceIdentity.h"
#include "src/wifi/WifiSettings.h"
#include "src/wifi/WifiScreens.h"
#include "src/display/DisplaySettings.h"
#include "src/display/BacklightTest.h"
#include "src/touch/BrightnessWindow.h"
#include "src/touch/TouchInput.h"
#include "src/display/CardRenderer.h"
#include "src/SerialCommands.h"
#include "src/cloud/SnapshotJson.h"
#include "src/cloud/CloudClient.h"
#include "src/web/StatusJson.h"
#include "src/web/LocalWebServer.h"
#include "src/wifi/WifiConnection.h"

void setup()
{
  // Stops the boot watchdog on every way out of setup(), including its early error returns.
  struct BootWatchdogGuard
  {
    ~BootWatchdogGuard() { stopBootWatchdog(); }
  } bootWatchdogGuard;
  startBootWatchdog();
  Serial.begin(115200);
  delay(2000);
  Serial.println();
  esp_reset_reason_t resetReason = esp_reset_reason();
  restoreKeptClock(resetReason);
  Serial.println(TREEBEARD_BUILD_TAG);
  // Before WiFi or any TLS session exists.
  installTlsPsramAllocator();
  Serial.print("[Treebeard boot] previous checkpoint before reset: ");
  Serial.println(lastCheckpoint);
  Serial.print("[Treebeard boot] reset reason: ");
  Serial.println(resetReasonName(resetReason));

  // 2026-08-23 telemetry: snapshot the prior boot's RTC-held state before this boot's own
  // setCheckpoint()/bootLog() calls below overwrite it, so it can be persisted to LittleFS
  // (see the one-time boot record after LittleFS mounts). RTC memory survives any reset but
  // not a full power loss, which is exactly the gap that LittleFS record covers.
  char prevCheckpointMain[48];
  char prevCheckpointBle[48];
  char prevCheckpointCloud[48];
  strlcpy(prevCheckpointMain, lastCheckpoint, sizeof(prevCheckpointMain));
  strlcpy(prevCheckpointBle, lastCheckpointBle, sizeof(prevCheckpointBle));
  strlcpy(prevCheckpointCloud, lastCheckpointCloud, sizeof(prevCheckpointCloud));
  bool wasIntentionalRestart = intentionalRestartPending;
  intentionalRestartPending = false;
  bootWasCloudStallRestart = rtcCloudStallRestartMagic == CLOUD_STALL_RESTART_MAGIC;
  rtcCloudStallRestartMagic = 0;
  if (bootWasCloudStallRestart)
  {
    rtcCloudStallError[sizeof(rtcCloudStallError) - 1] = '\0';
    strlcpy(bootCloudStallError, rtcCloudStallError, sizeof(bootCloudStallError));
  }

  randomSeed(esp_random());
  historyQueueBootId = esp_random();
  if (historyQueueBootId == 0)
  {
    historyQueueBootId = 1;
  }
  restoreHistoryStagingFromRtc();
  bootLog("serial ready");

  adminUnlockUntilMs = adminClockMs() + (int64_t)ADMIN_GRACE_WINDOW_MS;
  displaySettingsFileMutex = xSemaphoreCreateMutex();

  bootLog("mounting LittleFS");
  bool littleFsMounted = mountLittleFsKeepingData();
  littleFsMountFailed = !littleFsMounted;
  if (!littleFsMounted)
  {
    bootLog("LittleFS mount failed; data kept, POST /format-storage to erase");
  }
  else
  {
    // One compact record per boot, overwritten each time (not a periodic heartbeat, which
    // would wear the flash for no benefit) - captures what the PREVIOUS boot's RTC state
    // was, so a full power loss (which clears RTC memory, unlike a plain reset) still
    // leaves one prior data point instead of none.
    StaticJsonDocument<384> bootRecord;
    bootRecord["resetReason"] = resetReasonName(resetReason);
    bootRecord["wasIntentionalRestart"] = wasIntentionalRestart;
    bootRecord["wasCloudStallRestart"] = bootWasCloudStallRestart;
    bootRecord["prevCheckpointMain"] = prevCheckpointMain;
    bootRecord["prevCheckpointBle"] = prevCheckpointBle;
    bootRecord["prevCheckpointCloud"] = prevCheckpointCloud;
    File bootRecordFile = LittleFS.open("/boot-record.json", "w");
    if (bootRecordFile)
    {
      serializeJson(bootRecord, bootRecordFile);
      bootRecordFile.close();
    }
  }
  if (littleFsMounted)
  {
    bootLog("recovering durable history outbox");
    if (!initializeHistoryJournal())
    {
      bootLog("history outbox recovery failed; using RAM ingress until retry");
    }
  }
  ensureDefaultUi();
  ensureUiMetadata();
  loadTemperatureCompensationModes();
  loadDeviceIdentity();
  loadCloudConfig();
  if (littleFsMounted)
  {
    loadAutoCalCache();
    loadTemperatureCompensationModels();
    slopeLocalBegin();
  }
  loadDisplaySettings();
  loadTouchCalibration();
  loadSoundSettings();
  loadOrientationSettings();
  bootLog("LittleFS ready");

  bootLog("initializing buzzer PWM (GPIO38)");
  buzzerReady = buzzerBegin();
  if (!buzzerReady)
  {
    bootLog("buzzer carrier/timer setup failed");
  }

#if TREEBEARD_ENABLE_DISPLAY
  bootLog("initializing backlight PWM (GPIO11)");
  if (!ledcAttach(TFT_BACKLIGHT, BACKLIGHT_PWM_FREQUENCY_HZ, BACKLIGHT_PWM_RESOLUTION_BITS))
  {
    bootLog("backlight PWM attach failed");
  }
  applyBacklightFromSettings();

  // Both SPI devices have 10K CS pull-ups on the PCB. Drive them high before
  // initializing the shared bus as an additional guard against contention.
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);
  pinMode(TOUCH_IRQ, INPUT_PULLUP);

  bootLog("initializing display");
  // Arduino_HWSPI deliberately shares one SPIClass with XPT2046_Touchscreen.
  // The ST7796S is write-only at runtime, so the shared peripheral's input is
  // routed to T_MISO/GPIO8; wired TFT_MISO/GPIO10 remains available but unused.
  busPtr = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TOUCH_MISO, &displaySpi, true);
  if (busPtr == nullptr)
  {
    bootLog("display bus allocation failed");
    return;
  }
  gfxPtr = new Arduino_ST7796(busPtr, TFT_RST, 1, false, 320, 480);
  if (gfxPtr == nullptr)
  {
    bootLog("display allocation failed");
    return;
  }
  if (!tft.begin(DISPLAY_SPI_HZ))
  {
    bootLog("display begin failed");
    return;
  }
  applyDisplayRotation(1, true);
  Serial.print("[Treebeard display] rotation=");
  Serial.print(currentRotation);
  Serial.print(displayFlipped ? " flipped" : "");
  Serial.print(" size=");
  Serial.print(tft.width());
  Serial.print("x");
  Serial.println(tft.height());
  tft.fillScreen(TFT_BLACK);
  drawTextLeft("Treebeard booting", 8, 8, 1, TFT_WHITE, TFT_BLACK);
  {
    // A panic or watchdog here means a boot loop, which looks identical to a hang otherwise.
    char resetLine[48];
    snprintf(resetLine, sizeof(resetLine), "reset: %s", resetReasonName(resetReason));
    drawTextLeft(resetLine, 8, 40, 1, TFT_MUTED, TFT_BLACK);
  }
  bootScreenActive = true;
  bootLog("display ready");

  bootLog("initializing XPT2046 touch");
  touchReady = touchScreen.begin(displaySpi);
  touchScreen.setRotation(0); // Persisted affine calibration handles display rotation.
  Serial.print("[Treebeard touch] mode=polling cs=GPIO");
  Serial.print(TOUCH_CS);
  Serial.print(" irq=GPIO");
  Serial.print(TOUCH_IRQ);
  Serial.print(" irqIdle=");
  Serial.println(digitalRead(TOUCH_IRQ));
  if (!touchReady)
  {
    bootLog("XPT2046 touch init failed");
  }
  else
  {
    bool recalibrateHeld = false;
    if (touchScreen.touched())
    {
      uint32_t holdStart = millis();
      while (touchScreen.touched() && millis() - holdStart < 1200UL)
      {
        delay(10);
      }
      recalibrateHeld = millis() - holdStart >= 1000UL;
    }
    if (!touchCalibration.valid || recalibrateHeld)
    {
      bootLog(recalibrateHeld ? "touch held at boot; starting calibration" : "touch calibration missing; waiting for first target");
      // Calibration must remain visible even if screen-off was persisted before
      // this reboot. This preview does not alter the stored on/off setting.
      ledcWrite(TFT_BACKLIGHT, brightnessPercentToDuty(max((int)DEFAULT_BRIGHTNESS_PERCENT, (int)displaySettings.brightnessPercent)));
      runTouchCalibration(30000UL);
      applyBacklightFromSettings();
    }
    bootLog(touchCalibration.valid ? "touch ready/calibrated" : "touch ready with fallback calibration");
  }
#else
  bootLog("display disabled");
#endif

#if TREEBEARD_ENABLE_WIFI
  setupWifi();
  serverPtr = new WebServer(80);
  if (serverPtr == nullptr)
  {
    bootLog("web server allocation failed");
    return;
  }
  setupServer();
  bootLog("WiFi/server ready");
  if (xTaskCreatePinnedToCore(cloudSyncTask, "tb_cloud_sync", CLOUD_SYNC_TASK_STACK_BYTES, nullptr, CLOUD_SYNC_TASK_PRIORITY, &cloudSyncTaskHandle, 0) == pdPASS)
  {
    bootLog("cloud sync task running");
  }
  else
  {
    bootLog("cloud sync task failed");
  }
  // The receiver's own MSV4 slope rule (SlopeLocal.h): on its own low-priority task so its
  // 10-minute run never stalls the render/touch loop or the cloud task's HTTP calls.
  if (xTaskCreatePinnedToCore(slopeLocalTask, "tb_slope", SLOPE_LOCAL_TASK_STACK_BYTES, nullptr, 1, nullptr, 0) == pdPASS)
  {
    bootLog("slope rule task running");
  }
  else
  {
    bootLog("slope rule task failed");
  }
#else
  bootLog("WiFi disabled");
#endif

#if TREEBEARD_ENABLE_BLE
#if TREEBEARD_ENABLE_WIFI
  if (wifiSetupPortalActive && !wifiPortalRetryingSavedNetwork)
  {
    bootLog("BLE scanner deferred until WiFi setup is finished");
  }
  else
#endif
  {
    bootLog("initializing BLE scanner");
    BLEDevice::init("TREEBEARD-DISPLAY");
    bleScan = BLEDevice::getScan();
    bleScanCallbacks = new Msv2AdvertisedDeviceCallbacks();
    bleScan->setAdvertisedDeviceCallbacks(bleScanCallbacks, true);
    // Active since 2026-10-15, so MSV4 probes' scan responses (their raw sweeps) are requested.
    // NimBLE then holds a scannable advertiser's report until its scan response arrives, or
    // until the 30 s session ends if it never does; see Msv2AdvertisedDeviceCallbacks::onResult().
    bleScan->setActiveScan(true);
    bleScan->setInterval(120);
    bleScan->setWindow(40);
    if (xTaskCreatePinnedToCore(bleScanTask, "tb_ble_scan", BLE_SCAN_TASK_STACK_BYTES, nullptr, BLE_SCAN_TASK_PRIORITY, &bleScanTaskHandle, 0) == pdPASS)
    {
      bootLog("BLE scanner task running");
    }
    else
    {
      bootLog("BLE scanner task failed");
    }
  }
#else
  bootLog("BLE disabled");
#endif

#if TREEBEARD_ENABLE_WIFI
  Serial.print("Treebeard display runtime ready at http://");
  Serial.println(currentIpAddress());
#else
  Serial.println("Treebeard display runtime ready");
#endif
  bootLog("initial render");
  displayDirty = false;
#if TREEBEARD_ENABLE_WIFI
  if (wifiStationConnected)
  {
    renderUi();
  }
  else if (!wifiSetupPortalActive)
  {
    renderUi();
  }
  else if (!wifiSetupScreenDrawn)
  {
    renderWifiSetupScreen("Setup page ready");
  }
#else
  renderUi();
#endif
  // Once per successful boot/reset - setup() runs on every real power-cycle and every
  // ESP.restart() (WiFi retry-exhausted reboot, config-change reboot), and "the
  // receiver came alive" is still an accurate chime in each of those cases. The WiFi
  // self-heal radio-reset path (maintainWifiConnection) does not call ESP.restart() and
  // does not replay this. A cloud stall restart (serviceCloudStallRestart) is unattended and
  // can come at night, so it stays silent.
  if (!bootWasCloudStallRestart)
  {
    startupSoundPending = true;
  }
  bootLog("setup complete");
}

void loop()
{
  uint32_t now = millis();
  uint32_t freeHeapNow = ESP.getFreeHeap();
  if (freeHeapNow < minFreeHeapEverBytes)
  {
    minFreeHeapEverBytes = freeHeapNow;
  }
  recordLoopTaskStackFree();
  serviceKeptClock(now);
  serviceStartupSound(now);
  serviceBuzzer(now);
  // Takes an identify command back off air once its window closes. Unconditional and outside the
  // display guard: the command is triggered over HTTP now, so nothing about it depends on the
  // panel being present or awake. Returns immediately when no command is in flight.
  serviceBenchCommandBroadcast();
  serviceRssiBeacon();
  serviceWaterBeacon(now);
  serviceSerialCommands();

#if TREEBEARD_ENABLE_WIFI
  serviceSavedWifiRetryFromPortal(now);
  maintainWifiConnection(now);
  if (dnsServerPtr != nullptr && !wifiStationConnected)
  {
    dnsServer.processNextRequest();
  }
  server.handleClient();
  if (pendingRestartMs != 0 && (int32_t)(now - pendingRestartMs) >= 0)
  {
    Serial.println("[Treebeard wifi] restarting after WiFi config change");
    flushDeferredDisplaySettings();
    Serial.flush();
    delay(50);
    intentionalRestartPending = true;
    ESP.restart();
  }
  // Cloud bootstrap/config-pull/auto-cal-pull/snapshot-upload now run on their own task
  // (cloudSyncTask, created in setup()) instead of inline here - see that function's
  // comment for why: these are blocking HTTPClient calls that were stalling this shared
  // render/WebServer loop every time they fired, most noticeably the ~30s config pull.
#endif

#if TREEBEARD_ENABLE_DISPLAY
  handleTouchInput(now);
  // Fresh clock: handleTouchInput() may have just stamped lastDisplaySpiActivityMs past `now`.
  serviceDeferredDisplaySettingsPersist(millis());
  // Ahead of the overlay and setup-portal early returns below: those are exactly the screens
  // that otherwise never repaint.
  serviceBootRepaint(now);
  serviceBacklightFrequencyCycle(now);
  // A low-moisture card needs to actually blink (see buildCard()), which
  // needs redraws roughly every 500ms - much faster than the normal dirty-data-gated
  // cadence, since the probe's new adaptive advertising means sensorDataDirty can go a
  // full minute between updates otherwise. 2026-12-11 review: evaluated (and the water alert
  // served) ahead of the hold window's early return, which used to keep a plant that crossed
  // the line silent for as long as the window stayed open. slotNeedsBlink() reads live sensor
  // data and serviceWaterAlert() only plays a sound; nothing here draws.
  const bool blinkNeeded = anyLowMoistureCardVisible();
  serviceWaterAlert(now, blinkNeeded);
  if (brightnessOverlayOpen)
  {
    // Keep the modal stable. Sensor data remains cached and triggers its normal redraw as soon
    // as the overlay closes.
    delay(1);
    return;
  }
#if TREEBEARD_ENABLE_WIFI
  if (pendingRestartMs != 0)
  {
    displayDirty = false;
    sensorDataDirty = false;
    delay(1);
    return;
  }

  if (wifiSetupPortalActive)
  {
    displayDirty = false;
    sensorDataDirty = false;
    delay(1);
    return;
  }
#endif

  if (sensorStaleStateChanged(now))
  {
    sensorDataDirty = true;
  }
  bool detailOpen = expandedCardSlot >= 0;
  uint32_t renderIntervalMs = blinkNeeded ? 500 : SENSOR_RENDER_INTERVAL_MS;
  // touchAcquisitionPending gates all three periodic display writers below - see its own
  // comment. A gesture in the middle of acquiring its one coordinate read needs a genuinely
  // quiet bus, so these just wait their turn for a few ms rather than racing the touch read.
  if (!touchAcquisitionPending && (sensorDataDirty || blinkNeeded || detailOpen) && now - lastSensorRenderMs >= renderIntervalMs)
  {
    bool realDataChanged = sensorDataDirty;
    sensorDataDirty = false;
    lastSensorRenderMs = now;
    if (artSlotCount > 0)
    {
      renderDashboardDataOnly(!realDataChanged);
      // Re-read the clock - `now` is loop()'s top-of-iteration snapshot, taken before this
      // blocking call ran. Stamping with it instead of the actual completion time understates
      // how recently the display bus was active and can let handleTouchInput() spend its touch
      // SPI read while a slow render is still finishing on the wire.
      lastDisplaySpiActivityMs = millis();
    }
    else
    {
      displayDirty = true;
    }
  }

  if (!touchAcquisitionPending && now - lastArtFrameMs >= ART_RENDER_POLL_MS)
  {
    lastArtFrameMs = now;
    if (!displayDirty && renderAnimatedPlantArt())
    {
      // See the comment on the renderDashboardDataOnly() stamp above - same stale-`now` risk.
      lastDisplaySpiActivityMs = millis();
    }
  }

  if (!touchAcquisitionPending && displayDirty)
  {
    displayDirty = false;
    setCheckpoint("loop: render start");
    renderUi();
    // See the comment on the renderDashboardDataOnly() stamp above - same stale-`now` risk,
    // and renderUi() is the slowest of the three (full JSON reparse + full-screen rebuild).
    lastDisplaySpiActivityMs = millis();
    setCheckpoint("loop: render done");
  }
#endif

  delay(1);
}

#endif

// At the END of this file on purpose: this line is a function definition, and the Arduino builder puts the declarations it
// generates above the first function in the .ino, so one placed above a struct broke the build ("does not name a type").
SET_LOOP_TASK_STACK_SIZE(TREEBEARD_LOOP_TASK_STACK_BYTES);
