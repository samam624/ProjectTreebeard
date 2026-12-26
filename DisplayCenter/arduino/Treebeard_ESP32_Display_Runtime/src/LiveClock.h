// What time it is, from the cloud, a phone or before the last restart, and whether the quiet hours apply. Only for sound
// and LEDs: a reading's own time comes from the cloud alone (HistoryStore.h).
#pragma once

#include "QuietHours.h"

// Who told this boot the time (liveClockUtcMs()); a later one wins over an earlier.
enum class ClockSource : uint8_t { None, Restart, Phone, Cloud };

// Clock for the quiet hours, as the offset from esp_timer (0 = this boot has not been told): the
// cloud's time, or with no cloud (local-only mode) a phone with the receiver's page open. SlopeLocal.h
// keeps it across a restart. History timestamps stay with the cloud's time alone.
int64_t liveClockOffsetMs = 0;
ClockSource liveClockSource = ClockSource::None;

// The cloud's time always wins over a phone's.
void setLiveClock(uint64_t utcMs, ClockSource source)
{
  const int64_t offset = (int64_t)utcMs - esp_timer_get_time() / 1000;
  portENTER_CRITICAL(&historyQueueMux);
  if (source >= liveClockSource)
  {
    liveClockOffsetMs = offset;
    liveClockSource = source;
  }
  portEXIT_CRITICAL(&historyQueueMux);
}

bool liveClockUtcMs(uint64_t& utcMs)
{
  portENTER_CRITICAL(&historyQueueMux);
  const int64_t offset = liveClockOffsetMs;
  portEXIT_CRITICAL(&historyQueueMux);
  if (offset == 0) return false;
  utcMs = (uint64_t)(esp_timer_get_time() / 1000 + offset);
  return true;
}

// UTC now: from the cloud or a phone this boot, or else kept from before the restart (SlopeLocal.h,
// once a probe has reported). False while none of them can say.
bool localClockUtcMs(uint64_t& utcMs)
{
#if TREEBEARD_ENABLE_WIFI
  bool pending = false;
  return liveClockUtcMs(utcMs) || slopeRestoredUtcMs(utcMs, pending);
#else
  return liveClockUtcMs(utcMs);
#endif
}

const char* localClockSource()
{
  uint64_t utcMs = 0;
  switch (liveClockSource)
  {
    case ClockSource::Cloud: return "cloud";
    case ClockSource::Phone: return "phone";
    case ClockSource::Restart: return "restart";
    default: return localClockUtcMs(utcMs) ? "kept" : "none";
  }
}

// The time across the receiver's own restarts (WiFi saved, update, crash), which take about a second
// and need no probe: choosing local-only mode restarts it before any probe is stored. After a power
// cut the time off is unknown, so only these reset reasons count (SlopeLocal.h covers power cuts).
struct RtcKeptClock
{
  uint32_t magic;
  uint32_t check;
  uint64_t utcMs;
};
RTC_NOINIT_ATTR RtcKeptClock rtcKeptClock;
const uint32_t RTC_KEPT_CLOCK_MAGIC = 0x4B434C4BUL;  // "KCLK"

uint32_t rtcKeptClockCheck(uint64_t utcMs)
{
  return ~((uint32_t)utcMs ^ (uint32_t)(utcMs >> 32) ^ RTC_KEPT_CLOCK_MAGIC);
}

void serviceKeptClock(uint32_t now)
{
  static uint32_t lastMs = 0;
  if (lastMs != 0 && now - lastMs < 1000) return;
  lastMs = now == 0 ? 1 : now;
  uint64_t utcMs = 0;
  const bool known = localClockUtcMs(utcMs);
  rtcKeptClock.magic = 0;
  if (!known) return;
  rtcKeptClock.utcMs = utcMs;
  rtcKeptClock.check = rtcKeptClockCheck(utcMs);
  rtcKeptClock.magic = RTC_KEPT_CLOCK_MAGIC;
}

// Once, from setup().
void restoreKeptClock(esp_reset_reason_t reason)
{
  const bool ownRestart = reason == ESP_RST_SW || reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
                          reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
  const RtcKeptClock kept = rtcKeptClock;
  rtcKeptClock.magic = 0;
  if (!ownRestart || kept.magic != RTC_KEPT_CLOCK_MAGIC || kept.check != rtcKeptClockCheck(kept.utcMs)) return;
  setLiveClock(kept.utcMs + esp_timer_get_time() / 1000, ClockSource::Restart);
}

// LEDs dark: the hours say so, or the kept time is still waiting for a probe after a restart.
bool ledsQuietNow()
{
  uint64_t utcMs = 0;
  if (localClockUtcMs(utcMs)) return quiet_hours::ledDark(utcMs);
#if TREEBEARD_ENABLE_WIFI
  bool pending = false;
  slopeRestoredUtcMs(utcMs, pending);
  return pending;
#else
  return false;
#endif
}

// The receiver makes no sound of any kind from 8 pm to 10 am (the maintainer, 2026-12-12). A boot
// that does not know the time yet is silent too: a power cut at 3 am must not end in a chime.
bool soundsMutedNow()
{
  uint64_t utcMs = 0;
  return !localClockUtcMs(utcMs) || quiet_hours::soundMuted(utcMs);
}
