// Runs the repeater's rules (RepeaterCore.h) on the PC between a pretend probe and a pretend receiver that use the shipped
// headers: the receiver's packet decoder and answer writer, and the probe's answer reader. It says nothing about real radio
// range. Run by verify_repeater.mjs.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <random>
#include <vector>

#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ProbePacket.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ReadingCalibration.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/PacketDecoder.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/WaterBeacon.h"
#include "../../MSV4/arduino/MSV4_Moisture_BLE_Sleep/WaterStatus.h"
#include "../arduino/Treebeard_BLE_Repeater/RepeaterCore.h"

using repeater::Kind;
using repeater::Status;

#define CHECK(ok, ...) do { if (!(ok)) { printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); exit(1); } } while (0)

static std::mt19937 rng(20261226);
static bool chance(double p) { return std::uniform_real_distribution<>(0, 1)(rng) < p; }

typedef std::vector<uint8_t> Bytes;

// Time since the run began. Everything that happens every so often goes by this: millis() starts again from 0 after 49 days,
// and 2^32 is not a multiple of any of these periods.
static uint32_t tick = 0;

static Bytes advert(const Bytes& data)
{
  Bytes out = { 2, 1, 6, (uint8_t)(data.size() + 1), 0xFF };
  out.insert(out.end(), data.begin(), data.end());
  return out;
}

static Bytes reading(uint8_t sensor, uint32_t wake, size_t len, bool msv4)
{
  Bytes d = { 0xFF, 0xFF, 'M', 'S', 'V', '2', sensor, (uint8_t)wake, (uint8_t)(wake >> 8), (uint8_t)(wake >> 16) };
  while (d.size() < len) d.push_back((uint8_t)rng());
  if (len > 16) d[16] = (uint8_t)((d[16] & 0x7F) | (msv4 ? 0x80 : 0));
  return d;
}

// The receiver: hears a third of the time and not at all while it uploads, drops the wake it already holds, and answers a new
// MSV4 reading for 8 s (BleReceiver.h, Beacons.h).
struct Receiver
{
  double hears = 0;       // chance to catch one packet while it listens
  bool hasAnswer = true;
  bool alive = true;
  uint16_t water = 0;
  std::vector<uint32_t> wakes[17];
  std::vector<uint32_t> times[17];
  uint32_t answerUntil = 0;
  bool answering = false;

  void hear(const uint8_t* bytes, size_t len, uint32_t now)
  {
    if (!alive || tick % 75 >= 25 || tick % 60000 < 2500 || !chance(hears)) return;
    if (len < 5 + 12 || bytes[4] != 0xFF) return;
    ProbePacket p;
    if (!p.decode(bytes + 5, len - 5)) return;
    if (!wakes[p.sensorId].empty() && wakes[p.sensorId].back() == p.wake) return;
    wakes[p.sensorId].push_back(p.wake);
    times[p.sensorId].push_back(now);
    if (p.msv4) { answering = true; answerUntil = now + 8000; }
  }
  bool onAir(uint32_t now, Bytes& out)
  {
    if (answering && (int32_t)(now - answerUntil) >= 0) answering = false;
    if (!alive || !answering || !hasAnswer || tick % 40 != 0) return false;
    uint8_t packet[water_beacon::PACKET_LEN];
    water_beacon::buildPacket(0xFFFF, water, false, packet);
    out = advert(Bytes(packet, packet + sizeof(packet)));
    return true;
  }
};

struct Probe
{
  uint8_t sensor = 12;
  bool msv4 = true;
  uint32_t everyMs = 600000;
  uint32_t wake = 100;
  uint32_t firstWakeMs = 0;
  Bytes now_;
  water_status::Answer answer = water_status::Answer::None;
  std::vector<water_status::Answer> answers;

  uint32_t phase(uint32_t t) const { return (t - firstWakeMs) % everyMs; }
  bool onAir(uint32_t t, Bytes& out)
  {
    const uint32_t p = phase(t);
    if (p == 0) { wake++; now_ = advert(reading(sensor, wake, 26, msv4)); answer = water_status::Answer::None; }
    if (p == 6500) answers.push_back(answer);
    if (now_.empty() || p >= 5000 || (p < 1000 ? p % 20 : p % 250) != 0) return false;
    out = now_;
    return true;
  }
  void hear(const uint8_t* bytes, size_t len, uint32_t t)
  {
    const uint32_t p = phase(t);
    if (now_.empty() || p < 5000 || p >= 6500 || answer != water_status::Answer::None) return;
    answer = water_status::parseAdvertisement(bytes, len, sensor);
  }
};

struct Link { double probe = 0, receiver = 0; };  // chance that this repeater hears each of them

struct Box
{
  repeater::Repeater rules;
  repeater::Packet out;
  Link link;
  uint32_t readingsOnAirMs = 0;
  uint32_t lastReadingOnAir = 0;
  uint32_t answersOnAirMs = 0;
};

// 5 ms steps. Repeaters hear each other always.
static void run(std::vector<Box>& boxes, Probe& probe, Receiver& receiver, uint32_t start, uint32_t ms, double answerReach = 0.7)
{
  for (uint32_t e = 0; e < ms; e += 5)
  {
    const uint32_t now = start + e;
    tick = e;
    Bytes b;
    if (probe.onAir(now, b))
      for (Box& box : boxes) if (chance(box.link.probe)) box.rules.hear(b.data(), b.size(), now);
    if (receiver.onAir(now, b))
      for (Box& box : boxes) if (chance(box.link.receiver)) box.rules.hear(b.data(), b.size(), now);
    for (Box& box : boxes)
    {
      if (tick % 200 == 0) box.out = box.rules.next(now);
      if (box.out.kind == Kind::Other) continue;
      if (box.out.kind == Kind::Reading) { box.readingsOnAirMs += 5; box.lastReadingOnAir = now; } else box.answersOnAirMs += 5;
      if (tick % 25 != 0) continue;
      receiver.hear(box.out.bytes, box.out.len, now);
      if (chance(answerReach)) probe.hear(box.out.bytes, box.out.len, now);
      for (Box& other : boxes) if (&other != &box) other.rules.hear(box.out.bytes, box.out.len, now);
    }
  }
}

static void checkOrder(const Receiver& r, uint8_t sensor)
{
  for (size_t i = 1; i < r.wakes[sensor].size(); i++)
    CHECK(r.wakes[sensor][i] > r.wakes[sensor][i - 1], "sensor %u: wake %u arrived after %u", sensor, r.wakes[sensor][i], r.wakes[sensor][i - 1]);
}

static void packets()
{
  for (size_t len = 12; len <= 26; len++)
    for (int k = 0; k < 200; k++)
    {
      const uint8_t sensor = (uint8_t)(1 + rng() % 16);
      const Bytes data = reading(sensor, rng() & 0xFFFFFF, len, k & 1);
      const Bytes in = advert(data);
      repeater::Repeater r;
      CHECK(r.hear(in.data(), in.size(), 1000) == repeater::Heard::NewReading, "a %u-byte reading was not taken", (unsigned)len);
      const repeater::Packet out = r.next(1000);
      CHECK(out.kind == Kind::Reading && out.len == in.size() && memcmp(out.bytes, in.data(), in.size()) == 0, "a reading was changed on the way");
      ProbePacket a, b;
      CHECK(a.decode(data.data(), len) && b.decode(out.bytes + 5, out.len - 5) && a.wake == b.wake && a.sensorId == b.sensorId, "the receiver reads it differently");
    }
  // Bring-up probes, other devices, bad sensor numbers and lengths are left alone.
  Bytes bench = reading(5, 9, 26, true); bench[5] = '3';
  Bytes zero = reading(5, 9, 26, true); zero[6] = 0;
  Bytes high = reading(5, 9, 26, true); high[6] = 17;
  for (const Bytes& d : { bench, zero, high, reading(5, 9, 11, false), reading(5, 9, 27, true) })
  {
    const Bytes in = advert(d);
    const uint8_t* p; size_t n;
    CHECK(repeater::find(in.data(), in.size(), p, n) == Kind::Other, "a packet that is not ours was taken");
  }
  for (int k = 0; k < 2000000; k++)
  {
    Bytes in(rng() % 32);
    for (uint8_t& v : in) v = (uint8_t)rng();
    if (in.size() > 8 && (k & 1)) { const uint8_t head[] = { (uint8_t)(rng() % 34), 0xFF, 0xFF, 0xFF, 'M', 'S', 'V', '2' }; memcpy(in.data(), head, 8); }
    const uint8_t* p = nullptr; size_t n = 0;
    if (repeater::find(in.data(), in.size(), p, n) != Kind::Other)
      CHECK(p >= in.data() && p + n <= in.data() + in.size(), "read past the end of an advertisement");
  }
  // The mark on a repeated answer changes nothing for the probe.
  for (int quiet = 0; quiet < 2; quiet++)
    for (uint8_t sensor = 1; sensor <= 16; sensor++)
    {
      uint8_t p[water_beacon::PACKET_LEN];
      water_beacon::buildPacket(0xFFFF, (uint16_t)rng(), quiet, p);
      const Bytes plain = advert(Bytes(p, p + sizeof(p)));
      Bytes marked = plain; marked.back() |= repeater::ANSWER_REPEATED;
      CHECK(water_status::parseAdvertisement(plain.data(), plain.size(), sensor) == water_status::parseAdvertisement(marked.data(), marked.size(), sensor), "the probe reads a marked answer differently");
    }
}

int main()
{
  packets();
  const uint32_t HOUR = 3600000;
  const uint32_t starts[] = { 1000, 0xFFFFFFFFu - 3 * HOUR / 2 / 1000 * 1000 };  // the second one runs millis() over its end
  for (uint32_t start : starts)
  {
    start -= start % 200;
    // A probe the receiver cannot hear, one repeater with a fair link to both.
    {
      std::vector<Box> boxes(1); boxes[0].link = { 0.5, 0.5 };
      Probe probe; probe.firstWakeMs = start; Receiver receiver; receiver.hears = 0.5; receiver.water = 1 << 11;
      run(boxes, probe, receiver, start, 3 * HOUR);
      CHECK(receiver.wakes[12].size() == 18, "%u of 18 readings arrived", (unsigned)receiver.wakes[12].size());
      checkOrder(receiver, 12);
      size_t prompt = 0;
      for (uint32_t t : receiver.times[12]) prompt += probe.phase(t) < 4000;
      CHECK(prompt >= 15, "sending the water answer held the readings back: %u of 18 came within 4 s", (unsigned)prompt);
      CHECK(boxes[0].readingsOnAirMs <= 18 * 11000, "it kept sending after the answer: %u ms", boxes[0].readingsOnAirMs);
      CHECK(boxes[0].rules.status() == Status::Answered, "the light is not green");
      for (size_t i = 1; i < probe.answers.size(); i++)
        CHECK(probe.answers[i] == water_status::Answer::WaterNow, "wake %u: the probe did not get its water answer", (unsigned)i);
    }
    // A poor link to the receiver: one packet in a hundred gets through. Five seconds of sending are not enough, two minutes are.
    {
      std::vector<Box> boxes(1); boxes[0].link = { 0.5, 0.05 };
      Probe probe; probe.firstWakeMs = start; Receiver receiver; receiver.hears = 0.01;
      run(boxes, probe, receiver, start, 20 * HOUR);
      CHECK(receiver.wakes[12].size() >= 110, "poor link: only %u of 120 arrived", (unsigned)receiver.wakes[12].size());
      size_t late = 0;
      for (uint32_t t : receiver.times[12]) late += probe.phase(t) > 5000;
      CHECK(late > 40, "sending longer made no difference (%u)", (unsigned)late);
      checkOrder(receiver, 12);
    }
    // No receiver: it gives up after two minutes, and the light says so.
    {
      std::vector<Box> boxes(1); boxes[0].link = { 0.5, 0 };
      Probe probe; probe.firstWakeMs = start; Receiver receiver;
      run(boxes, probe, receiver, start, HOUR);
      CHECK(probe.phase(boxes[0].lastReadingOnAir) <= 121000, "still sending %u ms after the wake", probe.phase(boxes[0].lastReadingOnAir));
      CHECK(boxes[0].readingsOnAirMs > 5 * 110000, "it gave up early: %u ms", boxes[0].readingsOnAirMs);
      CHECK(boxes[0].rules.status() == Status::NoAnswer, "the light is not red");
    }
    // Probe -> A -> B -> receiver. Two repeaters in earshot must not echo each other.
    {
      std::vector<Box> boxes(2); boxes[0].link = { 0.5, 0 }; boxes[1].link = { 0, 0.5 };
      Probe probe; probe.firstWakeMs = start; Receiver receiver; receiver.hears = 0.5;
      run(boxes, probe, receiver, start, 3 * HOUR);
      CHECK(receiver.wakes[12].size() == 18, "chain: %u of 18 arrived", (unsigned)receiver.wakes[12].size());
      checkOrder(receiver, 12);
      CHECK(boxes[0].readingsOnAirMs <= 18 * 121000 && boxes[1].readingsOnAirMs <= 18 * 11000, "an echo: %u and %u ms", boxes[0].readingsOnAirMs, boxes[1].readingsOnAirMs);
      // The receiver goes away: its old answer must die out, not circle between them.
      receiver.alive = false;
      const uint32_t later = start + 3 * HOUR;
      run(boxes, probe, receiver, later, HOUR);
      boxes[0].answersOnAirMs = boxes[1].answersOnAirMs = 0;
      run(boxes, probe, receiver, later + HOUR, HOUR);
      CHECK(boxes[0].answersOnAirMs + boxes[1].answersOnAirMs == 0, "an old answer outlived the receiver");
    }
    // An older probe, every minute, with the receiver hearing some of it directly: never an old reading after a new one, also
    // when the repeater misses most wakes.
    {
      std::vector<Box> boxes(1); boxes[0].link = { 0.02, 0.5 };
      Probe probe; probe.firstWakeMs = start; probe.msv4 = false; probe.everyMs = 60000; probe.sensor = 5;
      Receiver receiver; receiver.hears = 0.3;
      for (uint32_t m = 0; m < 180; m++)
      {
        run(boxes, probe, receiver, start + m * 60000, 60000);
        const uint32_t onAir = probe.phase(boxes[0].lastReadingOnAir);  // heard up to 5 s into the wake, then sent for 20 s
        CHECK(boxes[0].readingsOnAirMs == 0 || onAir <= 25500, "an older probe's reading was still sent %u ms after its wake", onAir);
        if (receiver.wakes[5].empty() || receiver.wakes[5].back() != probe.wake) receiver.wakes[5].push_back(probe.wake);  // heard directly
      }
      checkOrder(receiver, 5);
      CHECK(boxes[0].readingsOnAirMs > 180 * 5000, "it hardly sent anything: %u ms", boxes[0].readingsOnAirMs);
      CHECK(boxes[0].rules.status() == Status::Nothing, "an older probe changed the light");
    }
  }

  // An MSV4 test build that wakes every minute: sending stops within half its gap.
  {
    repeater::Repeater r;
    for (uint32_t k = 0; k < 2; k++) { const Bytes in = advert(reading(14, 50 + k, 26, true)); r.hear(in.data(), in.size(), 1000 + k * 60000); }
    CHECK(r.next(61000 + 29800).kind == Kind::Reading && r.next(61000 + 30000).kind == Kind::Other, "it did not adapt to a one-minute probe");
  }
  // Another probe's answer already on air when a reading comes is not this one's, unless it lasts longer than one answer.
  {
    uint8_t p[water_beacon::PACKET_LEN]; water_beacon::buildPacket(0xFFFF, 0, false, p);
    const Bytes answer = advert(Bytes(p, p + sizeof(p))), in = advert(reading(12, 7, 26, true));
    for (bool extended : { false, true })
    {
      repeater::Repeater r;
      for (uint32_t t = 0; t < 3000; t += 100) r.hear(answer.data(), answer.size(), 1000 + t);
      r.hear(in.data(), in.size(), 4000);
      for (uint32_t t = 4000; t < (extended ? 13000u : 9000u); t += 100) r.hear(answer.data(), answer.size(), t);
      CHECK((r.next(4000 + 15000).kind == Kind::Other) == extended, "wrong idea of whose answer it was (%d)", extended);
    }
  }
  // A probe that restarts counts from 1 again, and may do so more than once; its readings go through at once.
  {
    repeater::Repeater r;
    for (uint32_t wake : { 500u, 501u, 1u, 2u, 1u, 2u })
    {
      const Bytes in = advert(reading(12, wake, 26, true));
      static uint32_t t = 1000; t += 600000;
      CHECK(r.hear(in.data(), in.size(), t) == repeater::Heard::NewReading, "wake %u was dropped", wake);
      CHECK(r.hear(in.data(), in.size(), t + 100) == repeater::Heard::Copy, "wake %u was taken twice", wake);
    }
  }
  printf("PASS repeater: delivered in order, stops when answered, gives up in time, no echo, no immortal answer\n");
  return 0;
}
