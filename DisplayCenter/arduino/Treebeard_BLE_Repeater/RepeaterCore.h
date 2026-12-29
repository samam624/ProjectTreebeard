// What the repeater sends and for how long. No radio and no clock of its own, so repeater_host_test.cpp runs exactly this
// code on the PC against the receiver's and the probe's own headers.
//
// Two packets pass through, both unencrypted Bluetooth advertisements with company ID 0xFFFF:
//   "MSV2"  a probe's reading, on its way to the receiver. Sent on byte for byte.
//   "TBWS"  the receiver's water answer, on its way to the probes. Sent on with one spare flag bit set.
// The layouts belong to ProbePacket.h and WaterBeacon.h in the receiver's sketch.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace repeater
{
constexpr uint8_t MAX_SENSOR_ID = 16;
constexpr size_t READING_MIN_LEN = 12;
constexpr size_t READING_MAX_LEN = 26;  // 3 bytes of flags and a 2-byte header fill the 31-byte advertisement
constexpr size_t ANSWER_LEN = 12;
constexpr uint8_t ANSWER_LAYOUT = 2;
// Set on an answer a repeater sends. Probes test only bit 0 of that byte (WaterStatus.h). A repeater ignores a marked answer:
// two of them would otherwise keep an old answer alive between themselves after the receiver is gone.
constexpr uint8_t ANSWER_REPEATED = 0x80;
constexpr size_t ADVERT_MAX_LEN = 31;

// The receiver listens a third of the time and not at all for 2 to 3 s around an upload, so a reading is always sent for this
// long, even once the receiver has answered: the answer does not say which probe it is for.
constexpr uint32_t MIN_SEND_MS = 10000;
constexpr uint32_t MAX_SEND_MS = 120000;
// Only MSV4 readings are answered. The older probes send every minute, so another copy comes soon anyway.
constexpr uint32_t MAX_SEND_UNANSWERED_KIND_MS = 20000;
// Before two readings have shown how often this probe wakes.
constexpr uint32_t MAX_SEND_UNKNOWN_GAP_MS = 30000;
// The receiver answers for 8 s after a new reading (WATER_BEACON_BROADCAST_MS), plus some slack.
constexpr uint32_t RECEIVER_ANSWER_MS = 8500;
constexpr uint32_t ANSWER_SILENCE_MS = 3000;  // this long without one, and the next one is a new answer
// A probe sends for 5 s and then listens for 1.5 s, so the saved answer is on air until here.
constexpr uint32_t PROBE_LISTENS_UNTIL_MS = 9000;
constexpr uint32_t ANSWER_KEEP_MS = 30UL * 60UL * 1000UL;
// A wake number heard this recently is a copy, from the probe or from another repeater, and is never sent again.
constexpr uint32_t COPY_MEMORY_MS = 5UL * 60UL * 1000UL;
constexpr size_t COPY_MEMORY = 6;

enum class Kind : uint8_t { Other, Reading, Answer };

// Finds our packet in an advertisement. Anything in range can send one, so every length is checked before it is used.
inline Kind find(const uint8_t* advert, size_t len, const uint8_t*& data, size_t& dataLen)
{
  size_t at = 0;
  while (advert != nullptr && at + 2 <= len)
  {
    const size_t fieldLen = advert[at];  // type byte + value
    if (fieldLen == 0 || fieldLen > len - at - 1) break;
    const uint8_t* value = advert + at + 2;
    const size_t valueLen = fieldLen - 1;
    if (advert[at + 1] == 0xFF && valueLen >= READING_MIN_LEN && value[0] == 0xFF && value[1] == 0xFF)
    {
      data = value;
      dataLen = valueLen;
      if (memcmp(value + 2, "MSV2", 4) == 0 && valueLen <= READING_MAX_LEN && value[6] >= 1 && value[6] <= MAX_SENSOR_ID)
      {
        return Kind::Reading;
      }
      if (memcmp(value + 2, "TBWS", 4) == 0 && valueLen == ANSWER_LEN && value[6] == ANSWER_LAYOUT) return Kind::Answer;
    }
    at += fieldLen + 1;
  }
  return Kind::Other;
}

struct Packet
{
  Kind kind = Kind::Other;  // Other: nothing to send
  uint8_t sensorId = 0;     // of a reading
  uint8_t bytes[ADVERT_MAX_LEN] = {};
  uint8_t len = 0;
};

enum class Heard : uint8_t { Ignored, Copy, NewReading, Answer };
// The last MSV4 reading: on its way, answered by the receiver, or sent for the full time without an answer.
enum class Status : uint8_t { Nothing, Sending, Answered, NoAnswer };

class Repeater
{
public:
  Heard hear(const uint8_t* advert, size_t len, uint32_t now)
  {
    const uint8_t* data = nullptr;
    size_t dataLen = 0;
    const Kind kind = find(advert, len, data, dataLen);
    if (kind == Kind::Reading) return hearReading(data, dataLen, now);
    if (kind == Kind::Answer) return hearAnswer(data, now);
    return Heard::Ignored;
  }

  // What should be on air now. Called once per slot; the readings still being sent take turns, and while a probe may be
  // listening every other slot is the receiver's answer.
  Packet next(uint32_t now)
  {
    Packet out;
    bool listening = false;
    for (uint8_t id = 1; id <= MAX_SENSOR_ID; id++)
    {
      Sensor& s = sensors[id];
      if (!s.sending) continue;
      const uint32_t sent = now - s.heardMs;
      if (sent >= s.maxMs || (s.answered && sent >= MIN_SEND_MS))
      {
        s.sending = false;
        if (s.msv4 && id == statusSensor) lastStatus = s.answered ? Status::Answered : Status::NoAnswer;
        continue;
      }
      if (s.msv4 && sent < PROBE_LISTENS_UNTIL_MS && answerFor(id, now)) listening = true;
    }
    answerTurn = listening && !answerTurn;
    if (answerTurn)
    {
      out.kind = Kind::Answer;
      pack(answer, ANSWER_LEN, out);
      out.bytes[out.len - 1] |= ANSWER_REPEATED;
      return out;
    }
    for (uint8_t step = 1; step <= MAX_SENSOR_ID; step++)
    {
      const uint8_t id = (uint8_t)((turn + step - 1) % MAX_SENSOR_ID + 1);
      if (!sensors[id].sending) continue;
      turn = id;
      out.kind = Kind::Reading;
      out.sensorId = id;
      pack(sensors[id].data, sensors[id].len, out);
      return out;
    }
    return out;
  }

  Status status() const { return lastStatus; }
  // The receiver's quiet hours, as its last answer gave them.
  bool quiet(uint32_t now) const { return answerSaved && now - answerMs < ANSWER_KEEP_MS && (answer[11] & 0x01) != 0; }
  bool receiverHeard(uint32_t& atMs) const { atMs = answerMs; return answerSaved; }

private:
  struct Copy
  {
    bool used = false;
    uint32_t wake = 0;
    uint32_t ms = 0;
  };
  struct Sensor
  {
    uint8_t data[READING_MAX_LEN] = {};
    uint8_t len = 0;
    bool seen = false;
    bool msv4 = false;
    bool sending = false;
    bool answered = false;
    uint32_t wake = 0;
    uint32_t heardMs = 0;  // when this reading was first heard, and so first sent
    uint32_t maxMs = 0;
    Copy copies[COPY_MEMORY];
    uint8_t nextCopy = 0;
  };

  Heard hearReading(const uint8_t* data, size_t len, uint32_t now)
  {
    Sensor& s = sensors[data[6]];
    const uint32_t wake = (uint32_t)data[7] | ((uint32_t)data[8] << 8) | ((uint32_t)data[9] << 16);
    for (Copy& copy : s.copies)
    {
      if (!copy.used || copy.wake != wake || now - copy.ms >= COPY_MEMORY_MS) continue;
      copy.ms = now;
      return Heard::Copy;
    }
    // An older reading reaching the receiver after a newer one reads as a probe restart, so sending stops well before the
    // next wake even if that wake is never heard here.
    const bool msv4 = len >= 17 && (data[16] & 0x80) != 0;
    uint32_t maxMs = msv4 ? MAX_SEND_MS : MAX_SEND_UNANSWERED_KIND_MS;
    if (s.seen && wake > s.wake)
    {
      const uint32_t half = (now - s.heardMs) / (wake - s.wake) / 2;
      if (half < maxMs) maxMs = half;
    }
    else if (maxMs > MAX_SEND_UNKNOWN_GAP_MS)
    {
      maxMs = MAX_SEND_UNKNOWN_GAP_MS;
    }
    memcpy(s.data, data, len);
    s.len = (uint8_t)len;
    s.seen = true;
    s.msv4 = msv4;
    s.sending = true;
    s.answered = false;
    s.wake = wake;
    s.heardMs = now;
    s.maxMs = maxMs;
    s.copies[s.nextCopy].used = true;
    s.copies[s.nextCopy].wake = wake;
    s.copies[s.nextCopy].ms = now;
    s.nextCopy = (uint8_t)((s.nextCopy + 1) % COPY_MEMORY);
    if (msv4)
    {
      statusSensor = data[6];
      lastStatus = Status::Sending;
    }
    return Heard::NewReading;
  }

  Heard hearAnswer(const uint8_t* data, uint32_t now)
  {
    if (data[11] & ANSWER_REPEATED) return Heard::Ignored;
    if (!answerSaved || now - answerMs > ANSWER_SILENCE_MS) answerBeganMs = now;
    memcpy(answer, data, ANSWER_LEN);
    answerSaved = true;
    answerMs = now;
    for (uint8_t id = 1; id <= MAX_SENSOR_ID; id++)
    {
      Sensor& s = sensors[id];
      if (!s.sending || !s.msv4) continue;
      // An answer that was already on air when this reading came belongs to another probe, unless it goes on for longer
      // than one answer lasts.
      if ((int32_t)(answerBeganMs - s.heardMs) >= 0 || now - s.heardMs >= RECEIVER_ANSWER_MS) s.answered = true;
    }
    return Heard::Answer;
  }

  bool answerFor(uint8_t id, uint32_t now) const
  {
    const uint16_t known = (uint16_t)(answer[7] | (answer[8] << 8));
    return answerSaved && now - answerMs < ANSWER_KEEP_MS && (known & (1U << (id - 1))) != 0;
  }

  static void pack(const uint8_t* data, size_t len, Packet& out)
  {
    const uint8_t head[] = { 2, 0x01, 0x06, (uint8_t)(len + 1), 0xFF };
    memcpy(out.bytes, head, sizeof(head));
    memcpy(out.bytes + sizeof(head), data, len);
    out.len = (uint8_t)(sizeof(head) + len);
  }

  Sensor sensors[MAX_SENSOR_ID + 1];
  uint8_t turn = 0;
  bool answerTurn = false;
  uint8_t answer[ANSWER_LEN] = {};
  bool answerSaved = false;
  uint32_t answerMs = 0;
  uint32_t answerBeganMs = 0;
  uint8_t statusSensor = 0;
  Status lastStatus = Status::Nothing;
};
} // namespace repeater
