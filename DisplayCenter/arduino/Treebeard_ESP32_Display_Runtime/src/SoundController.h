// The buzzer: which sounds there are, playing them, the mute and volume settings, and the hourly WATER NOW reminder.
// Silent in the quiet hours (LiveClock.h).
#pragma once

#include "esp32-hal-periman.h" // buzzer: which LEDC channel GPIO38 got (buzzerSynthIsr)
#include "hal/ledc_ll.h"

// Buzzer output on GPIO38 through PCB transistor Q3 (2N7002, low side, no flyback diode).
// The replacement buzzer on real units is an unknown-spec two-pin passive part (the original
// TDK piezo did not work).
//
// 2026-11-19, docs/BUZZER_DOG_FRIENDLY_DRIVE_2026-11-19.md: the tone used to be a 0/1 square
// wave at the note's own frequency with its volume set by a 4 % duty. A pulse that narrow puts
// ~80 % of the drive power at 4-45 kHz (2.4 kHz harmonics within 2 dB of the tone), the band
// dogs hear best, and its 8 ms onset is in the startle range. Now Q3 switches at a fixed
// BUZZER_CARRIER_HZ carrier, far above any dog's hearing, and a timer interrupt
// (buzzerSynthIsr) moves that carrier's duty as a smooth sine at the note frequency, under a
// slow raised-cosine envelope. The coil and diaphragm average the carrier away, so the volume
// is the size of that swing (soundVolumePercent), not a pulse width. NOT YET TRIED BY EAR on a
// bench unit: how loud each volume is depends on the unknown buzzer.
const uint8_t BUZZER_PIN = 38;
// The LEDC runs from the 40 MHz crystal on this core (LEDC_USE_XTAL_CLK), so 156.25 kHz allows
// exactly 8 bits. v1 asked for 9, ledcAttach() failed, and the buzzer was dead (2026-11-19).
const uint32_t BUZZER_CARRIER_HZ = 156250;      // 40 MHz / 256
const uint8_t BUZZER_CARRIER_BITS = 8;
const uint32_t BUZZER_SAMPLE_HZ = 40000;        // duty updates; images land at 39-41 kHz, 30+ dB down
const uint16_t BUZZER_ATTACK_MS = 120;          // raised-cosine fade in (startle is onset-driven)
const uint16_t BUZZER_RELEASE_MS = 220;         // and out, so each note dies away like a chime
const uint8_t SOUND_VOLUME_DEFAULT_PERCENT = 35;
// How often the water-warning re-fires while a plant stays critically low. The bench
// audition looped every 60s indefinitely; shipped behavior is once immediately on the
// critical transition, then hourly until watered, to avoid nagging.
const uint32_t BUZZER_WATER_ALERT_REPEAT_MS = 3600000UL;

struct BuzzerStep
{
  uint16_t frequencyHz;
  uint16_t toneMs;
  uint16_t silenceMs;
};

// 2026-11-19: a choice of sounds, picked in the phone app (Setup > Sound Alerts) and stored in
// /sound.json by key. Every note gets the same slow envelope (BUZZER_ATTACK_MS/RELEASE_MS, halved
// for short notes), so they all fade in and out. Kept to C5-C6 (523-1047 Hz): low enough to
// stay under a dog's best band, high enough for this buzzer to carry. Was one fixed startup
// blip (C6-E6-G6, 55-115 ms) and a 2400 Hz double buzz played three times.
// { frequencyHz, toneMs, silenceMs after }
const BuzzerStep SOUND_STARTUP_CHIME[] = { { 523, 260, 0 }, { 659, 260, 0 }, { 784, 420, 0 } };
const BuzzerStep SOUND_STARTUP_SUNRISE[] = { { 523, 330, 0 }, { 784, 330, 0 }, { 1047, 650, 0 } };
const BuzzerStep SOUND_STARTUP_HELLO[] = { { 784, 220, 30 }, { 1047, 520, 0 } };
const BuzzerStep SOUND_STARTUP_SPROUT[] = { { 523, 140, 0 }, { 587, 140, 0 }, { 659, 140, 0 }, { 784, 140, 0 }, { 1047, 480, 0 } };
const BuzzerStep SOUND_STARTUP_BELL[] = { { 659, 900, 0 } };
const BuzzerStep SOUND_WATER_DINGDONG[] = { { 880, 420, 60 }, { 659, 620, 0 } };
const BuzzerStep SOUND_WATER_DROPLETS[] = { { 784, 120, 90 }, { 659, 120, 90 }, { 523, 320, 0 } };
const BuzzerStep SOUND_WATER_FALLING[] = { { 1047, 200, 0 }, { 880, 200, 0 }, { 698, 200, 0 }, { 587, 460, 0 } };
const BuzzerStep SOUND_WATER_LOWBELL[] = { { 523, 900, 0 } };
const BuzzerStep SOUND_WATER_TWICE[] = { { 880, 360, 40 }, { 659, 480, 320 }, { 880, 360, 40 }, { 659, 600, 0 } };

struct BuzzerSound
{
  const char* key;
  const char* label;
  const BuzzerStep* steps;
  uint8_t count;
};
#define BUZZER_SOUND_ENTRY(key, label, notes) { key, label, notes, (uint8_t)(sizeof(notes) / sizeof(notes[0])) }

const BuzzerSound STARTUP_SOUNDS[] = {
  BUZZER_SOUND_ENTRY("chime", "Rising chime", SOUND_STARTUP_CHIME),
  BUZZER_SOUND_ENTRY("sunrise", "Sunrise", SOUND_STARTUP_SUNRISE),
  BUZZER_SOUND_ENTRY("hello", "Two-note hello", SOUND_STARTUP_HELLO),
  BUZZER_SOUND_ENTRY("sprout", "Sprout (quick climb)", SOUND_STARTUP_SPROUT),
  BUZZER_SOUND_ENTRY("bell", "Single bell", SOUND_STARTUP_BELL),
  { "off", "Off (silent)", nullptr, 0 },
};
const BuzzerSound WATER_SOUNDS[] = {
  BUZZER_SOUND_ENTRY("dingdong", "Ding-dong", SOUND_WATER_DINGDONG),
  BUZZER_SOUND_ENTRY("droplets", "Droplets", SOUND_WATER_DROPLETS),
  BUZZER_SOUND_ENTRY("falling", "Falling four", SOUND_WATER_FALLING),
  BUZZER_SOUND_ENTRY("lowbell", "Low bell", SOUND_WATER_LOWBELL),
  BUZZER_SOUND_ENTRY("twice", "Ding-dong twice", SOUND_WATER_TWICE),
};
const uint8_t STARTUP_SOUND_COUNT = sizeof(STARTUP_SOUNDS) / sizeof(STARTUP_SOUNDS[0]);
const uint8_t WATER_SOUND_COUNT = sizeof(WATER_SOUNDS) / sizeof(WATER_SOUNDS[0]);

bool soundEnabled = true;
uint8_t soundVolumePercent = SOUND_VOLUME_DEFAULT_PERCENT; // 1-100, persisted in /sound.json
// 2026-11-19: false = tone, Q3 driven at the note's own pitch with the slow envelope and the
// volume as its duty. true = the 156 kHz carrier sine: SILENT on the bench buzzer at every
// volume (maintainer, after v3 fixed the LEDC clock): a coil's current cannot build in sub-3 us
// pulses with no flyback diode. No longer selectable; kept for a board with a diode fitted.
bool soundModeSine = false;
uint8_t startupSoundIndex = 0; // STARTUP_SOUNDS, persisted by key
uint8_t waterSoundIndex = 0;   // WATER_SOUNDS
bool buzzerReady = false;
bool waterAlertActive = false;
uint32_t nextWaterAlertMs = 0;

enum class BuzzerPhase : uint8_t { Idle, Tone, Gap };

struct BuzzerState
{
  const BuzzerStep* steps = nullptr;
  uint8_t stepCount = 0;
  uint8_t stepIndex = 0;
  uint8_t repeatsRemaining = 0;
  uint16_t interRepeatGapMs = 0;
  uint32_t stepEndMs = 0;
  BuzzerPhase phase = BuzzerPhase::Idle;
};

BuzzerState buzzerState;

// What buzzerSynthIsr() plays: one note at a time, set up by buzzerStartNote() from loop().
// The ISR only reads these and the tables, all in DRAM, and writes LEDC registers.
struct BuzzerSynth
{
  volatile bool active;
  volatile uint32_t phase;
  volatile uint32_t phaseStep;        // 2^32 * f / BUZZER_SAMPLE_HZ
  volatile uint32_t sample;
  volatile uint32_t attackSamples;
  volatile uint32_t releaseStart;
  volatile uint32_t endSample;
  volatile uint32_t peakDutyQ4;       // peak duty in 1/16 counts (the LEDC duty's 4 fraction bits)
  volatile bool sine;                 // false: constant wave (tone mode, the LEDC runs at the note's pitch)
  volatile uint32_t isrCount;         // diagnostics, /sound
  volatile uint32_t lastDutyQ4;
  uint8_t channel;
};
DRAM_ATTR BuzzerSynth buzzerSynth = {};
DRAM_ATTR uint16_t buzzerSineTable[256];  // (1 + sin) / 2, 0-65535
DRAM_ATTR uint16_t buzzerRiseTable[256];  // raised cosine 0 -> 65535
hw_timer_t* buzzerTimer = nullptr;
uint8_t buzzerSetupStep = 255; // 0 ok, else the step of buzzerBegin() that failed (/sound)
bool buzzerTimerRunning = false;

// Sound mute state is purely local receiver config, not part of the cloud-synced
// DisplaySettings/snapshot schema (no version/pendingCloudUpdate bookkeeping needed) -
// nothing outside this device needs to know whether its buzzer is muted.
int findBuzzerSound(const BuzzerSound* list, uint8_t count, const char* key)
{
  if (key == nullptr) return -1;
  for (uint8_t k = 0; k < count; k++)
  {
    if (strcmp(list[k].key, key) == 0) return k;
  }
  return -1;
}

void persistSoundSettings()
{
  StaticJsonDocument<128> doc;
  doc["enabled"] = soundEnabled;
  doc["volume"] = soundVolumePercent;
  doc["startup"] = STARTUP_SOUNDS[startupSoundIndex].key;
  doc["water"] = WATER_SOUNDS[waterSoundIndex].key;
  writeJsonFileAtomically(SOUND_SETTINGS_PATH, doc);
}

void loadSoundSettings()
{
  if (!LittleFS.exists(SOUND_SETTINGS_PATH))
  {
    return;
  }
  File file = LittleFS.open(SOUND_SETTINGS_PATH, "r");
  if (!file)
  {
    return;
  }
  StaticJsonDocument<128> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (!error)
  {
    soundEnabled = doc["enabled"] | true;
    soundVolumePercent = (uint8_t)clampInt(doc["volume"] | (int)SOUND_VOLUME_DEFAULT_PERCENT, 1, 100);
    // "mode" (sine) is ignored: the 156 kHz carrier was silent on the bench buzzer (2026-11-19).
    const int startup = findBuzzerSound(STARTUP_SOUNDS, STARTUP_SOUND_COUNT, doc["startup"] | "");
    const int water = findBuzzerSound(WATER_SOUNDS, WATER_SOUND_COUNT, doc["water"] | "");
    startupSoundIndex = startup >= 0 ? (uint8_t)startup : 0;
    waterSoundIndex = water >= 0 ? (uint8_t)water : 0;
  }
}

// ---- tone synthesis (2026-11-19; see the comment at BUZZER_PIN) ----

static inline void IRAM_ATTR buzzerWriteDutyQ4(uint32_t dutyQ4)
{
  ledc_dev_t* hw = LEDC_LL_GET_HW();
  const ledc_mode_t mode = (ledc_mode_t)(buzzerSynth.channel / SOC_LEDC_CHANNEL_NUM);
  const ledc_channel_t ch = (ledc_channel_t)(buzzerSynth.channel % SOC_LEDC_CHANNEL_NUM);
  // The same register sequence as ledc_set_duty() + ledc_update_duty(), without their locks.
  hw->channel_group[mode].channel[ch].duty.duty = dutyQ4;
  ledc_ll_set_fade_param(hw, mode, ch, 1, 1, 0, 1);
  ledc_ll_set_sig_out_en(hw, mode, ch, true);
  ledc_ll_set_duty_start(hw, mode, ch);
  ledc_ll_ls_channel_update(hw, mode, ch);
}

// BUZZER_SAMPLE_HZ timer interrupt: duty = peak x envelope x (1 + sin) / 2. Masked during flash
// writes (the gptimer interrupt is not cache-safe in this core), which only pauses a note.
void IRAM_ATTR buzzerSynthIsr()
{
  if (!buzzerSynth.active) return;
  const uint32_t n = buzzerSynth.sample;
  if (n >= buzzerSynth.endSample)
  {
    buzzerWriteDutyQ4(0);
    buzzerSynth.active = false;
    return;
  }
  uint32_t envelope;
  if (n < buzzerSynth.attackSamples)
  {
    envelope = buzzerRiseTable[(n * 255U) / buzzerSynth.attackSamples];
  }
  else if (n < buzzerSynth.releaseStart)
  {
    envelope = 65535U;
  }
  else
  {
    envelope = buzzerRiseTable[((buzzerSynth.endSample - n) * 255U) / (buzzerSynth.endSample - buzzerSynth.releaseStart)];
  }
  buzzerSynth.sample = n + 1;
  const uint32_t phase = buzzerSynth.phase + buzzerSynth.phaseStep;
  buzzerSynth.phase = phase;
  const uint32_t wave = buzzerSynth.sine ? buzzerSineTable[phase >> 24] : 65535U;
  const uint32_t dutyQ4 = (((buzzerSynth.peakDutyQ4 * (envelope >> 8)) >> 8) * (wave >> 8)) >> 8;
  buzzerSynth.isrCount++;
  if (dutyQ4 > buzzerSynth.lastDutyQ4) buzzerSynth.lastDutyQ4 = dutyQ4; // the peak since the note began
  buzzerWriteDutyQ4(dutyQ4);
}

// Peak duty for a volume: half the carrier at 100 %, on a square law so the low end of the
// slider has room (1 % -> 0.005 % duty, 35 % -> 6 %).
uint32_t buzzerPeakDutyQ4(uint8_t volumePercent)
{
  const float share = 0.5f * (volumePercent / 100.0f) * (volumePercent / 100.0f);
  return (uint32_t)(share * (float)(1UL << BUZZER_CARRIER_BITS) * 16.0f + 0.5f);
}

void buzzerStartNote(const BuzzerStep& step)
{
  buzzerSynth.active = false;
  // Tone mode: the LEDC runs at the note's own pitch; sine mode: at the fixed carrier.
  const uint32_t pwmHz = soundModeSine ? BUZZER_CARRIER_HZ : step.frequencyHz;
  if (ledcReadFreq(BUZZER_PIN) != pwmHz && ledcChangeFrequency(BUZZER_PIN, pwmHz, BUZZER_CARRIER_BITS) == 0)
  {
    return; // cannot run at that rate: stay silent rather than play at a wrong one
  }
  buzzerSynth.sine = soundModeSine;
  buzzerSynth.lastDutyQ4 = 0;
  const uint32_t total = max(2UL, (unsigned long)step.toneMs * BUZZER_SAMPLE_HZ / 1000UL);
  const uint32_t attack = max(1UL, min((unsigned long)BUZZER_ATTACK_MS * BUZZER_SAMPLE_HZ / 1000UL, (unsigned long)total / 2));
  const uint32_t release = max(1UL, min((unsigned long)BUZZER_RELEASE_MS * BUZZER_SAMPLE_HZ / 1000UL, (unsigned long)(total - attack)));
  buzzerSynth.phase = 0;
  buzzerSynth.phaseStep = (uint32_t)(((uint64_t)step.frequencyHz << 32) / BUZZER_SAMPLE_HZ);
  buzzerSynth.sample = 0;
  buzzerSynth.attackSamples = attack;
  buzzerSynth.releaseStart = total - release;
  buzzerSynth.endSample = total;
  buzzerSynth.peakDutyQ4 = buzzerPeakDutyQ4(soundVolumePercent);
  buzzerSynth.active = true;
}

void buzzerSilence()
{
  buzzerSynth.active = false;
  if (buzzerTimer != nullptr && buzzerTimerRunning) timerStop(buzzerTimer);
  buzzerTimerRunning = false;
  if (buzzerReady) buzzerWriteDutyQ4(0);
  buzzerState.phase = BuzzerPhase::Idle;
}

bool buzzerBegin()
{
  for (int k = 0; k < 256; k++)
  {
    buzzerSineTable[k] = (uint16_t)lroundf(32767.5f * (1.0f + sinf(2.0f * (float)M_PI * k / 256.0f)));
    buzzerRiseTable[k] = (uint16_t)lroundf(32767.5f * (1.0f - cosf((float)M_PI * k / 255.0f)));
  }
  // The first note sets the real frequency (buzzerStartNote); attach at a tone pitch, which
  // always fits, and record whether the carrier fits too.
  if (!ledcAttach(BUZZER_PIN, 1000, BUZZER_CARRIER_BITS))
  {
    buzzerSetupStep = 1;
    return false;
  }
  ledcWrite(BUZZER_PIN, 0);
  ledc_channel_handle_t* bus = (ledc_channel_handle_t*)perimanGetPinBus(BUZZER_PIN, ESP32_BUS_TYPE_LEDC);
  if (bus == nullptr)
  {
    buzzerSetupStep = 2;
    return false;
  }
  buzzerSynth.channel = bus->channel;
  buzzerTimer = timerBegin(1000000);
  if (buzzerTimer == nullptr)
  {
    buzzerSetupStep = 3;
    return false;
  }
  timerAttachInterrupt(buzzerTimer, &buzzerSynthIsr);
  timerAlarm(buzzerTimer, 1000000UL / BUZZER_SAMPLE_HZ, true, 0);
  timerStop(buzzerTimer);
  buzzerSetupStep = 0;
  return true;
}

void setSoundEnabledLocal(bool enabled)
{
  soundEnabled = enabled;
  if (!enabled)
  {
    // Cut off an in-flight pattern immediately rather than letting it finish playing
    // after the user just asked for silence.
    buzzerSilence();
  }
  persistSoundSettings();
}

void buzzerBeginStep(uint32_t now)
{
  const BuzzerStep& step = buzzerState.steps[buzzerState.stepIndex];
  buzzerStartNote(step);
  buzzerState.stepEndMs = now + step.toneMs + step.silenceMs;
  buzzerState.phase = BuzzerPhase::Tone;
}

// Starts a non-blocking tone sequence: steps[0..count) played in order, the whole
// sequence repeated repeatCount times with interRepeatGapMs of silence between
// repeats. Must never block (delay()) - this runs from the same core-1 loop() that
// also services BLE-derived sensor rendering, touch, and the WebServer, so a blocking
// player would reintroduce the exact stalls the cloud/BLE tasks were split out to avoid.
void startBuzzerPattern(const BuzzerStep* steps, uint8_t count, uint8_t repeatCount, uint16_t interRepeatGapMs)
{
  if (soundsMutedNow() || !buzzerReady || !soundEnabled || steps == nullptr || count == 0 || repeatCount == 0)
  {
    return;
  }
  buzzerState.steps = steps;
  buzzerState.stepCount = count;
  buzzerState.stepIndex = 0;
  buzzerState.repeatsRemaining = repeatCount - 1;
  buzzerState.interRepeatGapMs = interRepeatGapMs;
  if (!buzzerTimerRunning)
  {
    timerStart(buzzerTimer);
    buzzerTimerRunning = true;
  }
  buzzerBeginStep(millis());
}

void playBuzzerSound(const BuzzerSound& sound)
{
  if (sound.steps != nullptr && sound.count > 0) startBuzzerPattern(sound.steps, sound.count, 1, 0);
}

void playStartupSound() { playBuzzerSound(STARTUP_SOUNDS[startupSoundIndex]); }
void playWaterSound() { playBuzzerSound(WATER_SOUNDS[waterSoundIndex]); }

// The boot chime waits for the time, which arrives with the first cloud reply, so that a restart in
// quiet hours stays silent. If it is not known within STARTUP_SOUND_WAIT_MS, this boot has no chime.
const uint32_t STARTUP_SOUND_WAIT_MS = 180000UL;
bool startupSoundPending = false;

void serviceStartupSound(uint32_t now)
{
  if (!startupSoundPending) return;
  uint64_t utcMs = 0;
  if (localClockUtcMs(utcMs))
  {
    startupSoundPending = false;
    playStartupSound();  // silent if it is quiet hours
  }
  else if (now >= STARTUP_SOUND_WAIT_MS)
  {
    startupSoundPending = false;
  }
}

// Advances whatever pattern startBuzzerPattern() started, purely by comparing millis()
// against scheduled deadlines - no delay() anywhere. Call every loop() iteration.
void serviceBuzzer(uint32_t now)
{
  if (buzzerState.phase == BuzzerPhase::Idle)
  {
    return;
  }
  if (soundsMutedNow())
  {
    buzzerSilence();
    return;
  }

  if (buzzerState.phase == BuzzerPhase::Gap)
  {
    if ((int32_t)(now - buzzerState.stepEndMs) >= 0)
    {
      buzzerState.stepIndex = 0;
      buzzerBeginStep(now);
    }
    return;
  }

  if ((int32_t)(now - buzzerState.stepEndMs) < 0)
  {
    return;
  }

  buzzerState.stepIndex++;
  if (buzzerState.stepIndex < buzzerState.stepCount)
  {
    buzzerBeginStep(now);
    return;
  }

  if (buzzerState.repeatsRemaining > 0)
  {
    buzzerState.repeatsRemaining--;
    buzzerState.phase = BuzzerPhase::Gap;
    buzzerState.stepEndMs = now + buzzerState.interRepeatGapMs;
    return;
  }

  buzzerSilence();
}

// Reuses the exact same "critically low" condition that already drives the physical
// blink alert (anyLowMoistureCardVisible/slotNeedsBlink) so the audible and visual
// alerts never disagree about which plants count. Fires once immediately on the
// false->true transition, then again every BUZZER_WATER_ALERT_REPEAT_MS while still
// true, and goes silent again the moment every visible card is watered/healthy - see
// docs/DISPLAY_CENTER_BUZZER_SOUND_DESIGN.md for why an unthrottled repeat was rejected.
void serviceWaterAlert(uint32_t now, bool anyCardNeedsAlert)
{
  if (!anyCardNeedsAlert)
  {
    waterAlertActive = false;
    nextWaterAlertMs = 0;
    return;
  }
  if (waterAlertActive && (int32_t)(now - nextWaterAlertMs) < 0)
  {
    return;
  }
  // Due, but in quiet hours or over the boot chime: it stays due, so a plant that went thirsty
  // overnight is announced when the quiet hours end.
  if (soundsMutedNow() || buzzerState.phase != BuzzerPhase::Idle)
  {
    return;
  }
  waterAlertActive = true;
  nextWaterAlertMs = now + BUZZER_WATER_ALERT_REPEAT_MS;
  playWaterSound();
}
