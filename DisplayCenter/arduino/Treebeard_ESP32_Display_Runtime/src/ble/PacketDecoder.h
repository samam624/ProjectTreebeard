// Reads one probe advertisement into plain values: which probe, which wake, and what it measured. No Bluetooth, no
// clock and no shared state, so packet_decoder_host_test.cpp runs exactly this code on the PC.
#pragma once

struct ProbePacket
{
  uint8_t sensorId = 0;
  uint32_t wake = 0;  // 24 bits on the wire; goes down when the probe restarts

  // Defaults to true so every pre-MSV3 packet and every older MSV3 firmware behaves exactly as
  // before: only a probe that explicitly reports a fault, or reports an implausible count, is
  // treated as faulted.
  bool readingValid = true;
  uint16_t moisture = 0;
  uint8_t batteryPercent = BATTERY_UNKNOWN;  // only the oldest packets carry a percent

  // Raw values as sent. What each one means depends on the probe; see SensorReading.
  bool hasRaw = false;
  bool wideRaw = false;  // a 32-bit reading: MSV3 or MSV4
  uint16_t rawMoistureKHz = 0;
  uint32_t rawFdcCounts = 0;
  uint16_t rawBatteryMv = 0;
  bool rawCharging = false;
  bool hasMsv3Diagnostics = false;
  bool boardTempValid = false;
  int16_t rawBoardTempQuarterC = 0;
  bool bareTankValid = false;
  uint32_t rawBareTankFdcCounts = 0;
  bool caplessTank = false;
  uint8_t tankPhase = 0;
  bool msv4 = false;
  bool msv4DieTempValid = false;
  int16_t msv4DieTempQuarterC = 0;
  uint8_t msv4FitRmsE4 = 0;
  uint8_t msv4CpDeciPf = 0;

  // False if this is not a reading from a probe. The caller has checked for the company ID and a length of at least
  // 12. Call it on a fresh ProbePacket: a field the packet does not carry keeps the value above.
  bool decode(const uint8_t* buffer, size_t len)
  {
    if (memcmp(&buffer[2], MSV2_MAGIC, sizeof(MSV2_MAGIC)) != 0)
    {
      return false;
    }

    sensorId = buffer[6];
    if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
    {
      return false;
    }

    wake = ((uint32_t)buffer[7]) | ((uint32_t)buffer[8] << 8) | ((uint32_t)buffer[9] << 16);

    // The length doubles as the format version (ProbePacket.h). The wide check comes first: a wide packet also passes
    // the narrower one, and would then be read with the old field offsets.
    wideRaw = len >= MSV2_RAW_PACKET_WIDE_LEN;
    hasRaw = wideRaw || len >= MSV2_RAW_PACKET_MIN_LEN;
    if (wideRaw)
    {
      rawFdcCounts = ((uint32_t)buffer[10]) | ((uint32_t)buffer[11] << 8) |
                     ((uint32_t)buffer[12] << 16) | ((uint32_t)buffer[13] << 24);
      rawBatteryMv = buffer[14] | (buffer[15] << 8);
      rawCharging = (buffer[16] & 0x01) != 0;

      // 2026-08-25: board-temp/bare-tank-reference diagnostics extension - see
      // MSV3_DIAGNOSTIC_PACKET_LEN's comment. The probe always sends the full 23 bytes once its
      // firmware supports this (an invalid reading sends a zeroed field with its validity bit
      // clear, not a shorter packet), so a packet shorter than 23 here means older MSV3 firmware
      // and is left with hasMsv3Diagnostics=false and every diagnostic field at its default.
      hasMsv3Diagnostics = len >= MSV3_DIAGNOSTIC_PACKET_LEN;
      if (hasMsv3Diagnostics)
      {
        uint8_t flags = buffer[16];
        tankPhase = (flags & 0x02) ? 1 : 0;
        int16_t tempField = (int16_t)(buffer[17] | (buffer[18] << 8));
        uint32_t bareTankField = ((uint32_t)buffer[19]) | ((uint32_t)buffer[20] << 8) |
                                  ((uint32_t)buffer[21] << 16) | ((uint32_t)buffer[22] << 24);
        // Independent receiver-side range check, not just trust of the probe's own validity bit
        // - a corrupted/malformed packet could have the bit set with a nonsense value.
        boardTempValid = (flags & 0x04) != 0 &&
                          tempField >= -160 && tempField <= 340;
        rawBoardTempQuarterC = boardTempValid ? tempField : 0;
        bareTankValid = (flags & 0x08) != 0;
        rawBareTankFdcCounts = bareTankValid ? bareTankField : 0;
        caplessTank = (flags & 0x40) != 0;
        // The capless policy and a valid bare reference are mutually exclusive. Fail closed if a
        // malformed packet asserts both: retain the capless hardware identity and discard the
        // impossible reference field rather than feeding it into the retired compensation path.
        if (caplessTank)
        {
          bareTankValid = false;
          rawBareTankFdcCounts = 0;
        }

        // 2026-09-04, MSV3 probe flag bit5: the probe advertised but its FDC read failed.
        //
        // The probe used to go silent on a sensor fault, which also closed the only channel for
        // reaching or updating a coated probe over the radio. It now always advertises and marks
        // the reading instead, so this bit is what stops a sensor fault from being ingested as a
        // moisture value.
        //
        // Same belt-and-braces as the temperature field directly above: do not trust the probe's
        // bit alone. Legacy C17 tanks sit around 15-23M; Probe 8's capless tank measured 39.4M
        // dry and 27M under a two-hand load. The probe zeroes the field when it marks the reading
        // invalid, and anything outside the hardware-specific sane band is not a reading whatever
        // the flags claim.
        const uint32_t MSV3_PLAUSIBLE_COUNT_MIN = 5000000UL;
        const uint32_t MSV3_LEGACY_PLAUSIBLE_COUNT_MAX = 40000000UL;
        const uint32_t MSV3_CAPLESS_PLAUSIBLE_COUNT_MAX = 80000000UL;
        const uint32_t plausibleCountMax = caplessTank
            ? MSV3_CAPLESS_PLAUSIBLE_COUNT_MAX
            : MSV3_LEGACY_PLAUSIBLE_COUNT_MAX;
        readingValid = (flags & 0x20) == 0 &&
                       rawFdcCounts >= MSV3_PLAUSIBLE_COUNT_MIN &&
                       rawFdcCounts <= plausibleCountMax;

        // 2026-10-06, MSV4 (flag bit7). Same bytes, different quantities - see
        // MSV4_MOISTURE_SCALE_VERSION - so replace the MSV3 reading of them rather than layer on
        // it. There is no tank and no bare reference: the four diagnostic bytes are kept verbatim
        // with bareTankValid false, and the plausibility band is a resistance, not a count. The
        // temperature range check above applies unchanged; for MSV4 that field is the blade tip.
        msv4 = (flags & MSV4_ADV_FLAG) != 0;
        if (msv4)
        {
          caplessTank = false;
          bareTankValid = false;
          // Split the 32-bit field before anything judges it as a resistance.
          const uint8_t msv4TopByte = (uint8_t)(rawFdcCounts >> 24);
          rawFdcCounts &= MSV4_RSOIL_MASK;
          if (len >= MSV4_EXTENDED_PACKET_LEN && (buffer[25] & MSV4_ADV_FLAG2_LAYOUT_B) != 0)
          {
            // Layout B: residual in the top byte, bytes 19-22 already Cm | Cd << 16.
            msv4FitRmsE4 = msv4TopByte;
            rawBareTankFdcCounts = bareTankField;
          }
          else
          {
            // Layout A (262148/262150): Cm, then Cp, then the residual, and no Cd.
            msv4CpDeciPf = (uint8_t)((bareTankField >> 16) & 0xFFUL);
            msv4FitRmsE4 = (uint8_t)(bareTankField >> 24);
            rawBareTankFdcCounts = bareTankField & 0xFFFFUL;
          }
          readingValid = (flags & 0x20) == 0 &&
                         rawFdcCounts >= MSV4_RSOIL_DECIOHM_MIN &&
                         rawFdcCounts <= MSV4_RSOIL_DECIOHM_MAX;
          if (len >= MSV4_EXTENDED_PACKET_LEN && (buffer[25] & MSV4_ADV_FLAG2_DIE_TEMP) != 0)
          {
            // Same range and same distrust of the probe's own validity bit as the field above.
            int16_t dieField = (int16_t)(buffer[23] | (buffer[24] << 8));
            msv4DieTempValid = dieField >= -160 && dieField <= 340;
            msv4DieTempQuarterC = msv4DieTempValid ? dieField : 0;
          }
        }
      }
      if (msv4)
      {
        moisture = calibrateMsv4Moisture(rawFdcCounts, boardTempValid, rawBoardTempQuarterC);
      }
      else
      {
        moisture = caplessTank
            ? calibrateMsv3CaplessMoisture(rawFdcCounts)
            : calibrateMsv3Moisture(rawFdcCounts);
      }
    }
    else if (hasRaw)
    {
      rawMoistureKHz = buffer[10] | (buffer[11] << 8);
      rawBatteryMv = buffer[12] | (buffer[13] << 8);
      rawCharging = (buffer[14] & 0x01) != 0;
      moisture = calibrateRawMoisture(sensorId, rawMoistureKHz);
    }
    else
    {
      moisture = buffer[10] | (buffer[11] << 8);
      batteryPercent = len >= 13 ? buffer[12] : BATTERY_UNKNOWN;
    }
    return true;
  }
};
