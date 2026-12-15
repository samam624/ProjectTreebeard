// The WATER NOW answer the receiver broadcasts for MSV4 probes, so a probe can blink its own LED
// (2026-12-12). Only the packet is here, as plain C++ so the host test compiles it together with
// the probe's reader; when it is sent is in the .ino, at serviceWaterBeacon().
//
// THE PACKET IS AN ABI with MSV4/arduino/MSV4_Moisture_BLE_Sleep/WaterStatus.h, whose header comment
// has the layout. Change one side, change the other; MSV4/scripts/test_msv4_water_blink.py checks it.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace water_beacon
{
constexpr uint8_t LAYOUT = 2;
constexpr size_t PACKET_LEN = 12;
constexpr uint8_t FLAG_QUIET = 0x01;

inline uint16_t sensorBit(uint8_t sensorId)
{
  return sensorId >= 1 && sensorId <= 16 ? (uint16_t)(1U << (sensorId - 1)) : 0;
}

inline void buildPacket(uint16_t known, uint16_t water, bool quiet, uint8_t out[PACKET_LEN])
{
  water &= known;  // never an alert for a sensor this receiver has no answer for
  out[0] = 0xFF;
  out[1] = 0xFF;
  out[2] = 'T';
  out[3] = 'B';
  out[4] = 'W';
  out[5] = 'S';
  out[6] = LAYOUT;
  out[7] = (uint8_t)(known & 0xFF);
  out[8] = (uint8_t)(known >> 8);
  out[9] = (uint8_t)(water & 0xFF);
  out[10] = (uint8_t)(water >> 8);
  out[11] = quiet ? FLAG_QUIET : 0;
}
} // namespace water_beacon
