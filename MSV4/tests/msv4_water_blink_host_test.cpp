// Host test for the WATER NOW beacon: the probe's reader (WaterStatus.h) against the receiver's
// writer (WaterBeacon.h), both compiled exactly as shipped. Run by test_msv4_water_blink.py.
#include "../arduino/MSV4_Moisture_BLE_Sleep/WaterStatus.h"
#include "../../DisplayCenter/arduino/Treebeard_ESP32_Display_Runtime/src/ble/WaterBeacon.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

using namespace water_status;
static int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

// One readable page followed by one that faults: data placed against the boundary makes a read of
// even one byte past the end crash this test.
static uint8_t* guardedEnd()
{
#ifdef _WIN32
  uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  DWORD old;
  CHECK(p && VirtualProtect(p + 4096, 4096, PAGE_NOACCESS, &old));
  return p + 4096;
#else
  const long page = sysconf(_SC_PAGESIZE);
  uint8_t* p = (uint8_t*)mmap(nullptr, 2 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  CHECK(p != MAP_FAILED && mprotect(p + page, page, PROT_NONE) == 0);
  return p + page;
#endif
}

static Answer parse(uint8_t* end, const std::vector<uint8_t>& v, uint8_t id)
{
  uint8_t* at = end - v.size();
  if (!v.empty()) memcpy(at, v.data(), v.size());
  return parseAdvertisement(at, v.size(), id);
}

static std::vector<uint8_t> onAir(uint16_t known, uint16_t water, bool quiet = false)
{
  std::vector<uint8_t> v = {2, 0x01, 0x06, (uint8_t)(water_beacon::PACKET_LEN + 1), 0xFF};
  uint8_t p[water_beacon::PACKET_LEN];
  water_beacon::buildPacket(known, water, quiet, p);
  v.insert(v.end(), p, p + sizeof(p));
  return v;
}

static bool wake(Link& s, bool batteryOk, Answer reply, bool& listened)
{
  listened = wantsToListen(s, batteryOk);
  if (listened) heard(s, reply);
  return shouldBlink(s, batteryOk);
}

int main()
{
  uint8_t* end = guardedEnd();

  // Every sensor reads its own two bits and nobody else's.
  for (int id = 1; id <= 16; id++)
  {
    const uint16_t bit = water_beacon::sensorBit((uint8_t)id);
    CHECK(parse(end, onAir(bit, bit), (uint8_t)id) == Answer::WaterNow);
    CHECK(parse(end, onAir(bit, bit, true), (uint8_t)id) == Answer::WaterNowQuiet);
    CHECK(parse(end, onAir(bit, 0), (uint8_t)id) == Answer::Ok);
    CHECK(parse(end, onAir(bit, 0, true), (uint8_t)id) == Answer::Ok);
    CHECK(parse(end, onAir((uint16_t)~bit, 0xFFFF), (uint8_t)id) == Answer::None);
    CHECK(parse(end, onAir(0xFFFF, (uint16_t)~bit), (uint8_t)id) == Answer::Ok);
  }
  CHECK(water_beacon::sensorBit(0) == 0 && water_beacon::sensorBit(17) == 0);
  CHECK(parse(end, onAir(0xFFFF, 0xFFFF), 0) == Answer::None);
  CHECK(parse(end, onAir(0xFFFF, 0xFFFF), 17) == Answer::None);

  // Other traffic on the same company ID, a later layout, and a wrong length are not answers.
  for (const char* magic : {"MSV2", "MSV3", "TBCM"})
  {
    std::vector<uint8_t> v = onAir(0xFFFF, 0xFFFF);
    memcpy(&v[7], magic, 4);
    CHECK(parse(end, v, 14) == Answer::None);
  }
  { auto v = onAir(0xFFFF, 0xFFFF); v[11] = 1; CHECK(parse(end, v, 14) == Answer::None); }
  { auto v = onAir(0xFFFF, 0xFFFF); v[3]++; v.push_back(0); CHECK(parse(end, v, 14) == Answer::None); }

  // Malformed advertisements: every truncation, every length byte, and noise.
  const std::vector<uint8_t> good = onAir(0x2000, 0x2000);
  for (size_t n = 0; n < good.size(); n++)
    CHECK(parse(end, std::vector<uint8_t>(good.begin(), good.begin() + n), 14) == Answer::None);
  for (size_t at : {size_t(0), size_t(3)})
    for (int b = 0; b < 256; b++) { auto v = good; v[at] = (uint8_t)b; parse(end, v, 14); checks++; }
  std::mt19937 rng(1);
  for (int k = 0; k < 2000000; k++)
  {
    std::vector<uint8_t> v(rng() % 32);
    for (auto& b : v) b = (uint8_t)rng();
    if (v.size() > 2 && (k & 1)) { v[0] = 2; v[1] = (k & 2) ? 0xFF : 1; }
    CHECK(parse(end, v, 14) == Answer::None);
  }

  // The gate is strictly above 3800 mV on a usable reading.
  CHECK(!batteryAllows(true, 3800.0f) && batteryAllows(true, 3801.0f));
  CHECK(!batteryAllows(false, 4100.0f) && !batteryAllows(true, 3700.0f));

  bool l;
  { // Blinks on every wake while WATER NOW stands, stops on the first wake that hears OK.
    Link s;
    for (int i = 0; i < 300; i++) { CHECK(wake(s, true, Answer::WaterNow, l) && l); }
    CHECK(!wake(s, true, Answer::Ok, l) && l);
    CHECK(s.answers == 301 && s.silences == 0);
  }
  { // Quiet hours: dark, but WATER NOW is still held, and the first answer after them blinks again.
    Link s;
    CHECK(wake(s, true, Answer::WaterNow, l));
    CHECK(!wake(s, true, Answer::WaterNowQuiet, l) && s.hold == HOLD_WAKES);
    CHECK(!wake(s, true, Answer::None, l));   // a missed answer does not light it in the night
    CHECK(wake(s, true, Answer::WaterNow, l));
    CHECK(!wake(s, true, Answer::WaterNowQuiet, l) && !wake(s, true, Answer::Ok, l) && s.hold == 0);
  }
  { // The pattern inside a ten-minute wake: every 15 s, and dark for the last 30 s and more.
    for (uint32_t total : {1u, 29999u, 45000u, 45001u, 60000u, 585000u, 593000u, 600000u})
    {
      uint32_t at = 0, last = 0; int groups = 0;
      while (groupFits(at, total)) { last = at; at += BLINK_EVERY_MS; groups++; }
      CHECK(groups == 0 || last + BLINK_EVERY_MS + BLINK_PAUSE_MS <= total);
      CHECK(total > BLINK_PAUSE_MS + BLINK_EVERY_MS ? groups == (int)((total - 45000) / 15000) + 1 : groups == 0);
      if (total == 593000u) printf("blink groups in a ten-minute wake: %d\n", groups);
    }
  }
  { // One missed answer does not break the blinking; a receiver that goes away ends it in an hour.
    Link s;
    wake(s, true, Answer::WaterNow, l);
    CHECK(wake(s, true, Answer::None, l));
    CHECK(wake(s, true, Answer::WaterNow, l));
    int blinks = 0;
    for (int i = 0; i < 50; i++) blinks += wake(s, true, Answer::None, l);
    CHECK(blinks == HOLD_WAKES - 1);
  }
  { // No receiver: three listens, then one in six, for ever.
    Link s;
    int listens = 0, blinks = 0;
    for (int i = 0; i < 144; i++) { blinks += wake(s, true, Answer::None, l); listens += l; }
    CHECK(blinks == 0 && listens == 2 + (144 - 2 + 5) / 6);
    printf("no receiver: %d listens a day\n", listens);
    // It comes back: the next listen that hears it resumes every wake.
    int waited = 0;
    while (!wake(s, true, Answer::WaterNow, l)) waited++;
    CHECK(waited < BACK_OFF_EVERY);
    CHECK(wake(s, true, Answer::WaterNow, l) && l);
  }
  { // At or below the gate: neither listens nor blinks, and an old answer runs out meanwhile.
    Link s;
    wake(s, true, Answer::WaterNow, l);
    for (int i = 0; i < HOLD_WAKES; i++) { CHECK(!wake(s, false, Answer::WaterNow, l) && !l); }
    CHECK(s.hold == 0);
    CHECK(wake(s, true, Answer::WaterNow, l) && l);
  }
  { // After a fault: a day without the scanner, then normal.
    Link s;
    s.faultHold = FAULT_HOLD_WAKES;
    for (int i = 0; i < FAULT_HOLD_WAKES; i++) { CHECK(!wake(s, true, Answer::WaterNow, l) && !l); }
    CHECK(wake(s, true, Answer::WaterNow, l) && l);
  }
  { // The counters saturate.
    Link s;
    s.answers = 0xFFFF; s.silences = 0xFFFF; s.misses = 0xFF;
    heard(s, Answer::WaterNow); heard(s, Answer::None);
    CHECK(s.answers == 0xFFFF && s.silences == 0xFFFF);
    s.misses = 0xFF; heard(s, Answer::None); CHECK(s.misses == 0xFF);
  }
  printf("%d checks passed\n", checks);
  return 0;
}
