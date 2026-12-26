// Why the receiver last restarted and what it was doing, a watchdog on start-up, and the lowest memory seen. For /device.
#pragma once

RTC_DATA_ATTR char lastCheckpoint[48] = "fresh boot";
// Separate per-subsystem checkpoints (2026-08-23 telemetry) - the original lastCheckpoint
// above only ever recorded boot/setup and the main-loop render path (verified: every prior
// call site is in setup() or the render section of loop()), so a crash inside the BLE-scan
// or cloud-sync tasks - which run on their own FreeRTOS tasks - left no trace distinct from
// whatever render happened to be doing. All three survive a reset (RTC memory), same as
// lastCheckpoint, but not a full power loss - see the one-time LittleFS boot record in
// setup() for that case.
RTC_DATA_ATTR char lastCheckpointBle[48] = "fresh boot";
RTC_DATA_ATTR char lastCheckpointCloud[48] = "fresh boot";
// Set immediately before every ESP.restart() call site (WiFi-retry-exhausted, pending
// config-change) and consumed/cleared at the top of the next setup(), so a genuine
// crash/watchdog/brownout reset can be told apart from a deliberate one in /device.
RTC_DATA_ATTR bool intentionalRestartPending = false;

uint32_t pendingRestartMs = 0;
// 2026-08-23 telemetry (diagnostic only, no behavior change). Plain (non-RTC) globals reset
// each boot on purpose - these describe the CURRENT session's memory health, not something
// that needs to survive a reset. minFreeHeapEverBytes starts at UINT32_MAX so the first
// loop()/cloud-task sample always records a real value.
uint32_t minFreeHeapEverBytes = UINT32_MAX;
// 2026-09-02: smallest free loopTask stack seen this boot. Tracked rather than only sampled
// on demand because /device's own handler runs on loopTask at a shallower depth than the
// paths we actually care about (sensorDataJson()'s 8KB document), so an on-demand read alone
// would systematically under-report the real peak.
uint32_t minLoopTaskStackFreeEverBytes = UINT32_MAX;

// Boot watchdog: setup() normally finishes in ~3 s. A board seen on 2026-11-19 sat on "MSV2
// booting" indefinitely with a silent serial port and no core dump, so a hang in setup() was
// leaving neither recovery nor evidence. If setup() has not returned by this deadline the timer
// panics on purpose (see bootWatchdogFired()). The longest legitimate setup() is a full touch
// calibration: 30 s + 3 x 20 s of target waits plus settling, well under this.
const uint32_t BOOT_WATCHDOG_MS = 180000UL;
esp_timer_handle_t bootWatchdogTimer = nullptr;

const char* resetReasonName(esp_reset_reason_t reason)
{
  switch (reason)
  {
    case ESP_RST_POWERON:
      return "power-on";
    case ESP_RST_EXT:
      return "external reset";
    case ESP_RST_SW:
      return "software reset";
    case ESP_RST_PANIC:
      return "panic/exception";
    case ESP_RST_INT_WDT:
      return "interrupt watchdog";
    case ESP_RST_TASK_WDT:
      return "task watchdog";
    case ESP_RST_WDT:
      return "other watchdog";
    case ESP_RST_DEEPSLEEP:
      return "deep sleep wake";
    case ESP_RST_BROWNOUT:
      return "brownout";
    case ESP_RST_SDIO:
      return "SDIO reset";
    case ESP_RST_USB:
      return "USB peripheral reset";
    case ESP_RST_JTAG:
      return "JTAG reset";
    case ESP_RST_EFUSE:
      return "efuse error";
    case ESP_RST_PWR_GLITCH:
      return "power glitch";
    case ESP_RST_CPU_LOCKUP:
      return "CPU lockup (double exception)";
    default:
      return "unknown";
  }
}

void setCheckpoint(const char* message)
{
  strlcpy(lastCheckpoint, message, sizeof(lastCheckpoint));
}

void setBleCheckpoint(const char* message)
{
  strlcpy(lastCheckpointBle, message, sizeof(lastCheckpointBle));
}

void setCloudCheckpoint(const char* message)
{
  strlcpy(lastCheckpointCloud, message, sizeof(lastCheckpointCloud));
}

void bootLog(const char* message)
{
  setCheckpoint(message);
  Serial.print("[Treebeard boot] ");
  Serial.println(message);
  Serial.flush();
#if TREEBEARD_ENABLE_DISPLAY
  if (bootScreenActive)
  {
    // One fixed-width line, cleared and rewritten per step; boot-only, so there is no
    // periodic path for the surgical-redraw rule to apply to.
    tft.fillRect(8, 24, 464, 10, TFT_BLACK);
    drawTextLeft(message, 8, 24, 1, TFT_WARNING, TFT_BLACK);
  }
#endif
}

// Deliberate panic rather than esp_restart(): the panic path writes a core dump (the coredump
// partition is enabled in this core) holding loopTask's backtrace, which is the evidence a hung
// boot otherwise never leaves. The reset that follows shows as "reset: panic" on the boot screen.
void bootWatchdogFired(void* arg)
{
  (void)arg;
  abort();
}

void startBootWatchdog()
{
  esp_timer_create_args_t args = {};
  args.callback = bootWatchdogFired;
  args.name = "boot_wdt";
  if (esp_timer_create(&args, &bootWatchdogTimer) == ESP_OK)
  {
    esp_timer_start_once(bootWatchdogTimer, (uint64_t)BOOT_WATCHDOG_MS * 1000ULL);
  }
  else
  {
    bootWatchdogTimer = nullptr;
  }
}

void stopBootWatchdog()
{
  if (bootWatchdogTimer != nullptr)
  {
    esp_timer_stop(bootWatchdogTimer);
    esp_timer_delete(bootWatchdogTimer);
    bootWatchdogTimer = nullptr;
  }
}

// Records the smallest free loopTask stack seen this boot. Call from any code that actually
// runs ON loopTask - loop() itself, and the /data handler after its 8KB document exists.
void recordLoopTaskStackFree()
{
  uint32_t freeBytes = (uint32_t)uxTaskGetStackHighWaterMark(nullptr);
  if (freeBytes < minLoopTaskStackFreeEverBytes)
  {
    minLoopTaskStackFreeEverBytes = freeBytes;
  }
}
