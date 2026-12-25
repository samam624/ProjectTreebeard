// Runs the receiver's real handleTouchInput() on the host: the function, its timing constants, its
// state variables and the deferred brightness save are extracted from the sketch, compiled with g++
// against a simulated T_IRQ, clock and XPT2046, and driven in 1 ms loop() steps.
// Every case runs at each phase of the press against the poll. Reports pass only if the mutations
// at the bottom (the pre-2026-12-12 behaviours) each FAIL, so a blind test cannot pass.
// This checks firmware logic and timing only; it says nothing about the electrical bus.
//   node DisplayCenter/scripts/verify_touch_input.mjs
import { execFileSync, spawnSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { delimiter, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const ino = readFileSync(
  join(here, "../arduino/Treebeard_ESP32_Display_Runtime/Treebeard_ESP32_Display_Runtime.ino"), "utf8").replace(/\r\n/g, "\n");

function fn(signature) {
  const start = ino.indexOf(`${signature}\n{`);
  if (start < 0) throw new Error(`not found in sketch: ${signature}`);
  return ino.slice(start, ino.indexOf("\n}\n", start) + 3);
}
function line(pattern) {
  const found = ino.match(new RegExp(`^${pattern}.*$`, "m"));
  if (!found) throw new Error(`not found in sketch: ${pattern}`);
  return found[0];
}

const extracted = [
  ...["TOUCH_POLL_INTERVAL_MS", "TOUCH_CONFIRM_SETTLE_MS", "TOUCH_LONG_PRESS_MS", "TOUCH_RELEASE_STABLE_MS", "TOUCH_HOLD_BREAK_MS",
    "TOUCH_POST_SPI_BLACKOUT_MS", "HISTORY_FLASH_DISPLAY_QUIET_MS", "HISTORY_FLASH_QUIET_WAIT_MAX_MS", "DISPLAY_SETTINGS_TOUCH_PERSIST_DELAY_MS"]
    .map((name) => line(`const uint32_t ${name} = `)),
  line("const uint8_t TOUCH_CONFIRM_MAX_ATTEMPTS = "),
  line("const bool TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL = "),
  line("enum class OverlayTouchTarget "),
  line("const uint8_t BRIGHTNESS_STEPS\\[\\] = "),
  "#include \"stubs.h\"",
  fn("uint8_t steppedBrightness(uint8_t current, bool up)"),
  fn("void applyDisplaySettingsFromTouch(uint8_t brightnessPercent, bool screenOn)"),
  fn("void flushDeferredDisplaySettings()"),
  fn("void serviceDeferredDisplaySettingsPersist(uint32_t now)"),
  fn("void handleDashboardSingleTap(int16_t x, int16_t y)"),
  fn("void restoreCardStateAtPress()"),
  fn("void handleDashboardLongPress()"),
  fn("void dispatchDashboardTap()"),
  fn("void dispatchOverlayTarget()"),
  fn("void handleTouchInput(uint32_t now)"),
].join("\n");

const stubs = String.raw`
#define TREEBEARD_ENABLE_WIFI 1
#define TREEBEARD_ENABLE_DISPLAY 1
#define LOW 0
#define HIGH 1
#define portENTER_CRITICAL(m) (void)0
#define portEXIT_CRITICAL(m) (void)0
const int TOUCH_IRQ = 7, TOUCH_CS = 9, TFT_CS = 16;
uint32_t clockMs = 0; uint32_t millis() { return clockMs; }
int irqLevel = HIGH, pressure = 1000, rawX = 0, rawY = 0;
int digitalRead(int) { return irqLevel; } void digitalWrite(int, int) {}
uint32_t lastReadAt = 0; int reads = 0, adjacent = 0, guardMs = 0;
uint32_t lastWriteAt = 0;
void tftWrite() { if (reads && clockMs - lastReadAt < 32) adjacent++; lastWriteAt = clockMs; }
struct TS_Point { int x, y, z; };
struct { TS_Point getPoint() { if (clockMs - lastWriteAt < 32) adjacent++; reads++; lastReadAt = clockMs; return { rawX, rawY, pressure }; } } touchScreen;
bool mapRawTouchToScreen(int rx, int ry, int16_t& x, int16_t& y) { x = rx; y = ry; return true; }
bool touchReady = true, touchWasDown = false, touchWakeOnlyThisGesture = false, longPressFired = false;
bool releaseCandidatePending = false, touchPendingConfirm = false, overlayOpenedThisGesture = false;
bool pressActionPending = false, pressHandledThisGesture = false, touchIgnoreUntilRelease = false, brightnessOverlayOpen = false, displayDirty = false;
int16_t lastTouchX = -1, lastTouchY = -1; uint8_t touchConfirmAttempts = 0;
uint32_t lastTouchPollMs = 0, touchDownStartMs = 0, releaseCandidateSinceMs = 0, lastTouchSpiMs = 0;
volatile bool touchAcquisitionPending = false; volatile uint32_t lastDisplaySpiActivityMs = 0, touchSpiTransactionCount = 0;
OverlayTouchTarget overlayTouchTarget = OverlayTouchTarget::None;
bool wifiSetupPortalActive = false, displayFlipped = false, soundEnabled = true; uint32_t pendingRestartMs = 0;
bool displaySettingsPersistPending = false; uint32_t displaySettingsPersistAfterMs = 0, nextCloudDisplaySyncMs = 0;
struct { uint8_t brightnessPercent = 50; bool screenOn = true; } displaySettings;
struct BrightnessOverlayLayout { int panelX=34,panelY=54,panelW=412,panelH=240,minusX=50,plusX=370,stepY=90,stepW=60,stepH=50,
  screenX=50,soundX=170,closeX=300,buttonY=240,buttonW=100,buttonH=34,flipX=170,flipY=190,flipW=100,flipH=30; };
BrightnessOverlayLayout brightnessOverlayLayout() { return {}; }
bool pointInside(int x,int y,int a,int b,int w,int h) { return x>=a && x<a+w && y>=b && y<b+h; }
int sounds = 0, flips = 0, taps = 0, saves = 0, paints = 0, steps = 0, closes = 0; uint32_t tapAt = 0, stepAt = 0, paintAt = 0, saveAt = 0;
bool persistDisplaySettings() { saves++; saveAt = clockMs; return true; }
void scheduleCloudSnapshotAfterStateChange() {}
void updateDisplaySettingsInMemory(uint8_t b, bool on, const char*) { displaySettings.brightnessPercent = b; displaySettings.screenOn = on; steps++; stepAt = clockMs; }
void setDisplaySettingsLocal(uint8_t b, bool on, const char* s) { updateDisplaySettingsInMemory(b, on, s); persistDisplaySettings(); }
void drawBrightnessLevelRow(uint8_t, bool) { tftWrite(); paints++; paintAt = clockMs; }
void drawBrightnessScreenButtonRow(bool) { tftWrite(); } void drawBrightnessSoundButtonRow(bool) { tftWrite(); paintAt = clockMs; }
void setSoundEnabledLocal(bool v) { soundEnabled = v; sounds++; } void setDisplayFlippedLocal(bool v) { displayFlipped = v; tftWrite(); flips++; paintAt = clockMs; }
void setupFlipButtonRect(int& x,int& y,int& w,int& h) { x=y=w=h=0; }
void restoreCardsFromCache() { tftWrite(); closes++; paintAt = clockMs; }
// Two cards. shown[] is what is on the glass; a paint once the window is up would land on top of it.
struct PlantArtSlot { int x, y, w, h; bool enabled; } artSlots[2] = {{0, 40, 238, 270, true}, {242, 40, 238, 270, true}};
int artSlotCount = 2; int8_t expandedCardSlot = -1, expandedCardSlotAtPress = -1;
bool shown[2] = {false, false}; int paintsUnderWindow = 0;
void cardPaint(PlantArtSlot& s, bool open) { tftWrite(); shown[&s - artSlots] = open; taps++; tapAt = clockMs; paintsUnderWindow += brightnessOverlayOpen; }
void expandPlantCardInPlace(PlantArtSlot& s) { cardPaint(s, true); }
void collapsePlantCardInPlace(PlantArtSlot& s) { cardPaint(s, false); }
void drawBrightnessOverlay() { tftWrite(); }
`;

const main = String.raw`
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "extracted.h"
int failures = 0;
void check(bool ok, const char* what, int phase, long got) {
  if (!ok) { failures++; printf("FAIL %s (phase %d, got %ld)\n", what, phase, got); }
}
bool art = false;
// One loop() pass per ms. With art on, the dashboard wants to write on every pass it is allowed to.
void run(uint32_t ms) {
  for (uint32_t end = clockMs + ms; clockMs < end; clockMs++) {
    handleTouchInput(clockMs);
    serviceDeferredDisplaySettingsPersist(millis());
    if (!brightnessOverlayOpen && art && !touchAcquisitionPending) { tftWrite(); lastDisplaySpiActivityMs = millis(); }
  }
}
void reset(int phase, bool overlay) {
  run(400); art = false; irqLevel = HIGH; run(2500);
  brightnessOverlayOpen = overlay; pressure = 1000; displaySettings.brightnessPercent = 50; displaySettings.screenOn = true;
  while (clockMs % 64) run(1);
  run(phase);
  expandedCardSlot = -1; shown[0] = shown[1] = false; paintsUnderWindow = 0; artSlotCount = 2; wifiSetupPortalActive = false;
  sounds = flips = taps = saves = paints = steps = closes = adjacent = reads = 0;
}
void press(uint32_t ms) { irqLevel = LOW; run(ms); irqLevel = HIGH; }
int main() {
  long worstButton = 0, worstStep = 0, worstPaint = 0, worstTap = 0;
  clockMs = 1000;
  for (int phase = 0; phase < 64; phase++) {
    for (int busy = 0; busy < 2; busy++) {  // quiet bus, then art writing right up to the contact
      reset(phase, false); rawX = 200; rawY = 100; art = busy; run(70);
      adjacent = reads = 0; uint32_t down = clockMs; press(50); run(400);
      check(taps == 1 && shown[0] && expandedCardSlot == 0, "a 50 ms dashboard tap acts once", phase, taps);
      check(reads == 1, "a tap spends one touch read", phase, reads);
      check(adjacent == 0, "tap: no TFT write within 32 ms of a touch read", phase, adjacent);
      // Busy bus: the read first waits 32 ms after the last animation write.
      check((long)(tapAt - down) <= 100, "a card acts within 100 ms of contact", phase, tapAt - down);
      if ((long)(tapAt - down) > worstTap) worstTap = tapAt - down;
      press(300); check(taps == 2 && !shown[0] && expandedCardSlot == -1, "the next press closes the card while still held", phase, taps);
      run(400);
    }

    reset(phase, true); rawX = 380; rawY = 110; uint32_t down = clockMs; press(100); run(300);
    check(steps == 1 && displaySettings.brightnessPercent == 60, "+ steps once", phase, steps);
    check(stepAt - down < 100 && paintAt - down < 100, "+ acts and paints while still held", phase, paintAt - down);
    check(paints == 1 && adjacent == 0, "+ paints once, 32 ms clear of the read", phase, adjacent);
    check(saves == 0, "+ does not write flash inline", phase, saves);
    if ((long)(stepAt - down) > worstStep) worstStep = stepAt - down;
    if ((long)(paintAt - down) > worstPaint) worstPaint = paintAt - down;
    run(2000); check(saves == 1, "+ is saved once, later", phase, saves);

    reset(phase, true); rawX = 60; for (int i = 0; i < 4; i++) { press(80); run(200); } run(2500);
    check(steps == 4 && displaySettings.brightnessPercent == 10, "four - taps give four steps", phase, steps);
    check(saves == 1, "four - taps cost one save", phase, saves);
    check(adjacent == 0 && brightnessOverlayOpen, "mashing -: no adjacency, window stays open", phase, adjacent);

    reset(phase, true); rawX = 380;  // the panel's documented release bounce: 120 ms, then contact again
    press(60); run(120); press(20); run(400);
    check(steps == 1, "release bounce does not double-step", phase, steps);

    reset(phase, true); press(3000); check(saves == 0, "no flash write under a held finger", phase, saves);
    run(400); check(saves == 1, "saved after the finger lifts", phase, saves);

    reset(phase, false); pressure = 0; art = true; run(70); adjacent = reads = 0; press(600); run(400);
    check(reads == TOUCH_CONFIRM_MAX_ATTEMPTS && taps == 0, "a too-light hold gives up after its reads", phase, reads);
    check(adjacent == 0, "light press: no TFT write within 32 ms of a failed read", phase, adjacent);

    for (int hold = 20; hold <= 160; hold += 5) {
      reset(phase, false); pressure = 0; art = true; run(70); adjacent = reads = 0; press(hold); run(400);
      check(adjacent == 0, "light press lifted mid-retry: no adjacent TFT write", phase, adjacent);
    }

    // Every other control in the window: once, while still held, and the rest of the contact is inert.
    struct Control { const char* name; int x, y; int* count; } controls[] = {
      {"Sound", 220, 257, &sounds}, {"Flip", 220, 205, &flips}, {"Close", 350, 257, &closes}, {"outside the window", 10, 10, &closes}};
    for (const Control& c : controls) {
      for (int hold : {100, 1500}) {
        reset(phase, true); rawX = c.x; rawY = c.y; down = clockMs; press(hold); run(120); press(20); run(400);
        check(*c.count == 1, c.name, phase, *c.count);
        check(paintAt - down < 100, "window buttons act while still held", phase, paintAt - down);
        check(adjacent == 0, "window buttons paint 32 ms clear of the read", phase, adjacent);
        check(taps == 0 && brightnessOverlayOpen == (c.count != &closes), "after Close the same contact does nothing else", phase, taps);
        if ((long)(paintAt - down) > worstButton) worstButton = paintAt - down;
      }
    }
    reset(phase, true); rawX = 100; rawY = 257; press(100); run(400);
    check(!displaySettings.screenOn && steps == 1 && saves == 0, "Screen off acts once, without an inline save", phase, steps);
    press(100); run(400); check(displaySettings.screenOn && taps == 0 && closes == 0, "the next touch only wakes the screen", phase, steps);

    reset(phase, false); rawX = 200; rawY = 100; press(60); run(120); press(20); run(400);
    check(taps == 1, "dashboard tap: release bounce does not tap twice", phase, taps);
    reset(phase, false); press(520); run(60); press(60); run(400);
    check(taps == 1 && !brightnessOverlayOpen, "a slow tap that bounces does not open the window", phase, taps);
    for (int i = 0; i < 3; i++) { press(70); run(200); } run(300);
    check(taps == 4, "separate taps each act", phase, taps);

    if (phase % 16 == 0) {  // card animation never leaves the bus quiet
      reset(phase, true); rawX = 380; rawY = 110; press(80); run(200); brightnessOverlayOpen = false; art = true; run(20000);
      check(saves == 1, "a busy display cannot hold the save off for good", phase, saves);
    }

    // A hold takes over: from no card, from the card under the finger, from the other card, and off any card.
    for (int before : {-1, 0, 1}) for (int y : {100, 10}) {
      reset(phase, false); expandedCardSlot = before; if (before >= 0) shown[before] = true;
      rawX = 200; rawY = y; press(300);
      check(expandedCardSlot == (before >= 0 || y == 10 ? -1 : 0), "the card acts before the hold registers", phase, expandedCardSlot);
      press(400); check(brightnessOverlayOpen, "long press opens the window", phase, 0);
      run(400);
      check(expandedCardSlot == before && shown[0] == (before == 0) && shown[1] == (before == 1), "a hold leaves the cards as they were", phase, expandedCardSlot);
      check(paintsUnderWindow == 0, "no card paint on top of the window", phase, paintsUnderWindow);
      check(steps == 0 && closes == 0 && adjacent == 0, "the opening contact does nothing else", phase, steps);
    }
    reset(phase, false); expandedCardSlot = 1; shown[1] = true; rawX = 200; rawY = 100; press(300); artSlotCount = 1; press(400); run(400);
    check(expandedCardSlot == -1 && brightnessOverlayOpen, "a card removed during the hold is not reopened", phase, expandedCardSlot);

    reset(phase, false); press(300); run(10); press(300); check(brightnessOverlayOpen, "a 10 ms contact flicker does not restart the hold", phase, 0); run(400);

    reset(phase, false); wifiSetupPortalActive = true; rawX = rawY = 5; press(1500); run(400);
    check(flips == 1 && !brightnessOverlayOpen, "setup-screen Flip acts once, even when held", phase, flips);
    wifiSetupPortalActive = false;
  }
  if (failures) { printf("%d failures\n", failures); return 1; }
  printf("PASS touch input: 64 press phases; worst case step %ld ms, repaint %ld ms and other window buttons %ld ms after contact; a card %ld ms after contact with the art animating\n",
    worstStep, worstPaint, worstButton, worstTap);
  return 0;
}
`;

const cxx = process.env.CXX ?? (existsSync("C:/msys64/ucrt64/bin/g++.exe") ? "C:/msys64/ucrt64/bin/g++.exe" : "g++");
const env = { ...process.env, PATH: "C:/msys64/ucrt64/bin" + delimiter + process.env.PATH };
function build(source) {
  const dir = mkdtempSync(join(tmpdir(), "touch-input-"));
  writeFileSync(join(dir, "extracted.h"), source);
  writeFileSync(join(dir, "stubs.h"), stubs);
  writeFileSync(join(dir, "main.cpp"), main);
  const exe = join(dir, "touch_input_host_test.exe");
  execFileSync(cxx, ["-std=c++17", "-O2", "-Wall", "-o", exe, join(dir, "main.cpp")], { stdio: "inherit", env });
  return spawnSync(exe, [], { encoding: "utf8", env });
}

const real = build(extracted);
process.stdout.write(real.stdout);
if (real.status !== 0) process.exit(1);

const mutations = [
  ["32 ms poll", "TOUCH_POLL_INTERVAL_MS = 8;", "TOUCH_POLL_INTERVAL_MS = 32;", "a 50 ms dashboard tap acts once"],
  ["guard dropped after the last failed read", "touchIgnoreUntilRelease = true;",
    "touchIgnoreUntilRelease = true; touchAcquisitionPending = false;", "within 32 ms of a failed read"],
  ["guard dropped on an early lift", "touchPendingConfirm = false;\n      return;",
    "touchPendingConfirm = false; touchAcquisitionPending = false;\n      return;", "lifted mid-retry"],
  ["step painted beside its read", "if (pressActionPending && !inPostSpiBlackout)", "if (pressActionPending)", "32 ms clear of the read"],
  ["hold keeps the card it opened", "  restoreCardStateAtPress();\n  brightnessOverlayOpen = true;", "  brightnessOverlayOpen = true;", "leaves the cards as they were"],
  ["cards put back after the window is up", "  restoreCardStateAtPress();\n  brightnessOverlayOpen = true;", "  brightnessOverlayOpen = true;\n  restoreCardStateAtPress();", "on top of the window"],
  ["removed card reopened", "expandedCardSlotAtPress < artSlotCount && ", "", "is not reopened"],
  ["no release debounce", "TOUCH_RELEASE_STABLE_MS = 160;", "TOUCH_RELEASE_STABLE_MS = 24;", "does not tap twice"],
  ["bounce timed from the original press", "TOUCH_HOLD_BREAK_MS = 24;", "TOUCH_HOLD_BREAK_MS = 100000;", "does not open the window"],
  ["any flicker restarts the hold", "TOUCH_HOLD_BREAK_MS = 24;", "TOUCH_HOLD_BREAK_MS = 0;", "does not restart the hold"],
  ["Close leaves the contact live", "pressHandledThisGesture = true;", "", "after Close the same contact"],
  ["unbounded quiet wait", "(!quietWaitExpired && ", "(", "cannot hold the save off"],
];
for (const [name, from, to, expected] of mutations) {
  if (extracted.split(from).length !== 2) throw new Error(`mutation "${name}" must match exactly once`);
  const result = build(extracted.replace(from, to));
  if (result.status === 0 || !result.stdout.includes(expected)) {
    console.error(`FAIL the test does not detect: ${name}\n${result.stdout.slice(0, 600)}`);
    process.exit(1);
  }
}
console.log(`PASS the test detects all ${mutations.length} earlier behaviours when they are put back`);
