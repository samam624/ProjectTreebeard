// What each generation of probe sends over Bluetooth: IDs, packet lengths, flag bits and field ranges. An ABI with the
// probe firmware; the comments name the writer of each layout. BleReceiver.h reads the packets.
#pragma once

const uint16_t MSV2_COMPANY_ID = 0xFFFF;
const uint8_t MSV2_MAGIC[] = { 'M', 'S', 'V', '2' };
const uint8_t MAX_SENSOR_ID = 16;

// 2026-07-28: probes were reworked to send raw, uncalibrated readings (raw oscillator kHz,
// raw battery mV, raw charging flag) instead of interpreting them on-device - see
// MSV2_Moisture_BLE_Sleep.ino and calibrateRawMoisture()/calibrateRawBattery() below. That
// widened the packet from 13 to 15 bytes, which doubles as a format-version check: probes
// still running pre-rework firmware send the shorter legacy packet with already-calibrated
// values, handled as a fallback in Msv2AdvertisedDeviceCallbacks::onResult().
const size_t MSV2_RAW_PACKET_MIN_LEN = 15;
// 2026-08-22: MSV3 probes (arduino/MSV3_Moisture_BLE_Sleep/) send a real
// sensor - the FDC2214, a 28-bit LC-tank frequency counter - instead of
// MSV2's RC-oscillator kHz count, so the raw field at byte 10 is widened
// from 2 bytes to 4 (real values on the bench are ~18-22 million, nowhere
// near fitting in uint16_t). Same magic/company-id/sensorId/wake layout as
// the narrow raw packet (bytes 0-9 identical), just a wider raw-value field
// and battery mV/charging shifted two bytes later - see
// Msv2AdvertisedDeviceCallbacks::onResult() below, which MUST check this
// (wider) length threshold before MSV2_RAW_PACKET_MIN_LEN, since a wide
// packet also satisfies the narrower >= check and would otherwise be
// misparsed with the old field offsets.
const size_t MSV2_RAW_PACKET_WIDE_LEN = 17;
// 2026-08-25: MSV3_Moisture_BLE_Sleep.ino's software-only board-temperature/bare-tank-reference
// addition widens the wide packet again, 17 -> 23 bytes (byte 16 gains phase/validity flag bits,
// bytes 17-18 are signed board temp in quarter-degrees C, bytes 19-22 are the bare-tank FDC
// count). The 2026-09-14 capless policy keeps that length, zeros/invalidates the retired bare
// field, and uses flag bit6 to select the capless scale. See the probe firmware's wire-format
// comment above startAdv() for the exact layout. A
// packet is wideRaw at length>=17 same as before (first 17 bytes are unchanged, so an older
// receiver parses those fields identically); it additionally carries these diagnostics only at
// length>=23. Named "diagnostic" rather than folded into wideRaw's own meaning because a shorter
// wide packet (an MSV3 probe running older firmware) must keep working exactly as today with no
// diagnostics, not be misparsed or rejected.
const size_t MSV3_DIAGNOSTIC_PACKET_LEN = 23;
// Version the receiver-derived numeric scale written to history. Scale 1 covers the
// existing legacy/MSV2 mappings. Scale 2 is MSV3 with the original 270pF C17 tank capacitor.
// Scale 3 is the 2026-09-14 capless/no-bare-reference MSV3 policy. The probe marks scale 3 with
// flag bit6, allowing old and reworked probes to coexist during rollout. The cloud uses a version
// change to start a fresh calibration epoch without deleting older measurements or mixing
// incompatible numeric ranges.
const uint8_t MSV2_MOISTURE_SCALE_VERSION = 1;
const uint8_t MSV3_MOISTURE_SCALE_VERSION = 2;
const uint8_t MSV3_CAPLESS_MOISTURE_SCALE_VERSION = 3;
// 2026-10-06: MSV4 probes (MSV4/arduino/MSV4_Moisture_BLE_Sleep) keep the 23-byte MSV3 layout and
// set flag bit7. The sensor fields then mean something else entirely: bytes 10-13 are the fitted
// soil resistance in 0.1 ohm (not an FDC count), bytes 17-18 are the blade-tip NTC temperature
// (not die temperature), and bytes 19-22 hold fit diagnostics (not a bare-tank count).
// They travel through the SAME SensorReading/PendingHistoryReading fields as their MSV3
// counterparts so the durable history record and the cloud columns do not change; scale 4 is
// what tells every consumer which meaning applies. See that sketch's layout comment above
// startAdv() -- the packet is an ABI with this parser.
const uint8_t MSV4_MOISTURE_SCALE_VERSION = 4;
const uint8_t MSV4_ADV_FLAG = 0x80;
// The probe saturates Rsoil here (400 kohm): with its source resistor (R15, 5.6 kohm on every
// board since 2026-11-21; 1 kohm when this was written) it cannot tell
// larger values apart, and in air the fit runs off to 1e14 ohm. Below 1 ohm is the fit collapsing
// with nothing to conduct, which the probe already marks invalid.
const uint32_t MSV4_RSOIL_DECIOHM_MIN = 10UL;
const uint32_t MSV4_RSOIL_DECIOHM_MAX = 4000000UL;

// MSV4 application version 262150 grew the packet from 23 to 26 bytes: bytes 23-24 are the
// nRF52840 die temperature (quarter-degrees C, the board end of the probe, not the soil) and
// byte 25 is a second flags byte whose bit0 marks that temperature valid. The 23-byte packet
// from 262148 stays valid; the tail is optional.
const size_t MSV4_EXTENDED_PACKET_LEN = 26;
const uint8_t MSV4_ADV_FLAG2_DIE_TEMP = 0x01;
// History keeps that die temperature in the record's rawMoistureKHz slot, which an MSV4 row
// otherwise leaves empty, offset so 0 still means "absent" as it does for every use of the slot.
// It reaches the cloud's raw_moisture_khz column as plain quarter-degrees.
const int16_t MSV4_DIE_TEMP_HISTORY_OFFSET = 1000;
// MSV4 application version 262152 ("layout B", flags2 bit1). Rsoil never needs more than 22 bits
// (it saturates at 4,000,000), so the top byte of the 32-bit field now carries the fit residual,
// and the two bytes that used to hold Cp and the residual hold Cd, the direct plate capacitance,
// in 0.01 pF (0 = not sent). Cd is the one fitted quantity that is still a live measurement with
// the blade in air, where Rsoil is only its ceiling and Cm is zero. Cp left the packet; it is a
// per-boot constant and the probe publishes it in its DIS hardware revision string.
//
// Whatever the packet's layout, an MSV4 reading is STORED in one form: rawFdcCounts is the
// resistance alone, rawBareTankFdcCounts is Cm | Cd << 16, and the residual travels beside them
// (msv4FitRmsE4; in the history record, the top byte of rawFdcCounts). A layout A packet is
// converted on arrival, so history never has to know which firmware sent a row.
const uint8_t MSV4_ADV_FLAG2_LAYOUT_B = 0x02;
const uint32_t MSV4_RSOIL_MASK = 0x00FFFFFFUL;
// 2026-10-15: the MSV4 raw sweep, Service Data in the probe's scan response from application
// version 262172. Layout (an ABI with the comment above SWEEP_RSP_LEN in
// MSV4_Moisture_BLE_Sleep.ino and with MSV4/scripts/msv4_adv_scan.py): UUID 0x4D34, then
// [0] layout 1, [1] sensor ID, [2] the advertisement counter's low byte, [3-26] 8 points x 3 bytes.
// The points are forwarded untouched; the cloud and the PC decode them.
const uint16_t MSV4_SWEEP_UUID16 = 0x4D34;
const uint8_t MSV4_SWEEP_LAYOUT = 1;
const size_t MSV4_SWEEP_POINT_BYTES = 24;
const size_t MSV4_SWEEP_DATA_LEN = 3 + MSV4_SWEEP_POINT_BYTES;
// A sweep older than this is not sent; the cloud rejects older ones too (raw-sweeps.ts).
const uint32_t MSV4_SWEEP_MAX_AGE_MS = 60UL * 60UL * 1000UL;
