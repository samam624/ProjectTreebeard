// Runs the receiver's real packet decoder (PacketDecoder.h) on the PC. One packet per input line, as hex; one JSON
// object per output line, or null if it is not a probe's reading. Run by verify_packet_decoder.mjs.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ProbePacket.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/ReadingCalibration.h"
#include "../arduino/Treebeard_ESP32_Display_Runtime/src/ble/PacketDecoder.h"

static void text(const uint8_t* packet, size_t len, uint8_t tail, char* out, size_t size)
{
  uint8_t buffer[64];
  memset(buffer, tail, sizeof(buffer));  // what lies past the packet must never matter
  memcpy(buffer, packet, len);
  ProbePacket p;
  if (!p.decode(buffer, len))
  {
    snprintf(out, size, "null");
    return;
  }
  snprintf(out, size,
           "{\"sensorId\":%u,\"wake\":%lu,\"readingValid\":%d,\"moisture\":%u,\"batteryPercent\":%u,\"hasRaw\":%d,"
           "\"wideRaw\":%d,\"rawMoistureKHz\":%u,\"rawFdcCounts\":%lu,\"rawBatteryMv\":%u,\"rawCharging\":%d,"
           "\"hasMsv3Diagnostics\":%d,\"boardTempValid\":%d,\"rawBoardTempQuarterC\":%d,\"bareTankValid\":%d,"
           "\"rawBareTankFdcCounts\":%lu,\"caplessTank\":%d,\"tankPhase\":%u,\"msv4\":%d,\"msv4DieTempValid\":%d,"
           "\"msv4DieTempQuarterC\":%d,\"msv4FitRmsE4\":%u,\"msv4CpDeciPf\":%u}",
           p.sensorId, (unsigned long)p.wake, p.readingValid, p.moisture, p.batteryPercent, p.hasRaw, p.wideRaw,
           p.rawMoistureKHz, (unsigned long)p.rawFdcCounts, p.rawBatteryMv, p.rawCharging, p.hasMsv3Diagnostics,
           p.boardTempValid, p.rawBoardTempQuarterC, p.bareTankValid, (unsigned long)p.rawBareTankFdcCounts,
           p.caplessTank, p.tankPhase, p.msv4, p.msv4DieTempValid, p.msv4DieTempQuarterC, p.msv4FitRmsE4, p.msv4CpDeciPf);
}

int main()
{
  char line[256];
  while (fgets(line, sizeof(line), stdin))
  {
    uint8_t packet[31];
    size_t len = 0;
    unsigned value;
    while (len < sizeof(packet) && sscanf(line + 2 * len, "%2x", &value) == 1) packet[len++] = (uint8_t)value;
    char zeros[640], ones[640];
    text(packet, len, 0x00, zeros, sizeof(zeros));
    text(packet, len, 0xFF, ones, sizeof(ones));
    puts(strcmp(zeros, ones) == 0 ? zeros : "\"reads past the end of the packet\"");
  }
  return 0;
}
