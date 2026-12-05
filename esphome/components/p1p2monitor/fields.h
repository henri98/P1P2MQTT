#pragma once

// Field definitions for Daikin Altherma (E-series) P1/P2 packets.
// No ESPHome dependencies. Tests: esphome/tests/components/p1p2monitor/fields_test.cpp (run_tests.sh).
//
// Packet layout: [0] source, [1] destination (peripheral address), [2] packet type, [3..n-2] payload, [n-1] CRC.
// The names are the same as in the P1P2MQTT firmware: packetSrc, packetDst, packetType.
// Positions come from P1P2_ParameterConversion.h (P1P2MQTT project, E-series).
// The field name must be the same as the sensor key in sensor.py.
//
// LAST is the payload index of the LAST byte of the value. Multi-byte values are most significant byte first.
// SRC, DST and TYPE are the 3 header bytes that the packet must have.
// SUBTYPE is the value of payload byte 0 that the packet must have (ANY = no check).

#include <cstddef>
#include <cstdint>

namespace esphome::p1p2monitor::fields {

// Source (packetSrc). The main controller sends the requests. The addressed peripheral sends the responses.
static constexpr uint8_t REQUEST = 0x00;   // from the main controller (MQTT src digit 0)
static constexpr uint8_t RESPONSE = 0x40;  // from the peripheral (MQTT src digit 1)

// Destination (packetDst): the peripheral that the main controller talks to.
static constexpr uint8_t HEAT_PUMP = 0x00;  // also used by the ATmega pseudo packets 00 00 0E / 0F
// Auxiliary controllers use 0xF0 and higher (packet types 0x3x). No fields use them yet.
static constexpr int16_t ANY = -1;

template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, uint8_t SIZE, int16_t SUBTYPE> struct Field {
  static_assert(LAST + 1 >= SIZE, "LAST is too small for the field size");
  static bool matches(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t payload_len) {
    return src == SRC && dst == DST && type == TYPE && payload_len > LAST &&
           (SUBTYPE < 0 || payload[0] == SUBTYPE);
  }

 protected:
  // First byte of the value
  static const uint8_t *bytes(const uint8_t *payload) { return payload + LAST + 1 - SIZE; }
};

// Unsigned 8-bit
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U8Field : Field<SRC, DST, TYPE, LAST, 1, SUBTYPE> {
  static float decode(const uint8_t *payload) { return payload[LAST]; }
};

// Unsigned 8-bit / 10
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U8Div10Field : Field<SRC, DST, TYPE, LAST, 1, SUBTYPE> {
  static float decode(const uint8_t *payload) { return payload[LAST] * 0.1f; }
};

// 4-bit magnitude, bit 4 is the sign
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct S4Abs1cField : Field<SRC, DST, TYPE, LAST, 1, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const float v = payload[LAST] & 0x0F;
    return (payload[LAST] & 0x10) ? -v : v;
  }
};

// Signed integer byte + fraction byte / 256
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct F8_8Field : Field<SRC, DST, TYPE, LAST, 2, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = F8_8Field::bytes(payload);
    return (float) (int8_t) b[0] + b[1] / 256.0f;
  }
};

// Signed integer byte + fraction byte / 10
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct F8S8Field : Field<SRC, DST, TYPE, LAST, 2, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = F8S8Field::bytes(payload);
    return (float) (int8_t) b[0] + b[1] / 10.0f;
  }
};

// Unsigned 16-bit
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U16Field : Field<SRC, DST, TYPE, LAST, 2, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = U16Field::bytes(payload);
    return (float) (((uint16_t) b[0] << 8) | b[1]);
  }
};

// Unsigned 16-bit / 10. 0xFF in the first byte means 0.
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U16Div10Field : Field<SRC, DST, TYPE, LAST, 2, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = U16Div10Field::bytes(payload);
    return (b[0] == 0xFF) ? 0.0f : (b[0] * 256 + b[1]) * 0.1f;
  }
};

// Unsigned 24-bit
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U24Field : Field<SRC, DST, TYPE, LAST, 3, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = U24Field::bytes(payload);
    return (float) (((uint32_t) b[0] << 16) | ((uint32_t) b[1] << 8) | b[2]);
  }
};

// Unsigned 32-bit
template<uint8_t SRC, uint8_t DST, uint8_t TYPE, uint8_t LAST, int16_t SUBTYPE = ANY>
struct U32Field : Field<SRC, DST, TYPE, LAST, 4, SUBTYPE> {
  static float decode(const uint8_t *payload) {
    const uint8_t *b = U32Field::bytes(payload);
    return (float) (((uint32_t) b[0] << 24) | ((uint32_t) b[1] << 16) | ((uint32_t) b[2] << 8) | b[3]);
  }
};

// Packet 40 00 11 / 00 00 11: temperatures
using leaving_water_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 1>;          // R2T
using dhw_tank_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 3>;               // R5T
using outdoor_unit_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 5>;           // 0.5 C steps
using return_water_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 7>;           // R4T
using heat_exchanger_water_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 9>;   // R1T
using refrigerant_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 11>;           // R3T
using room_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 13>;
using outdoor_temperature = F8_8Field<RESPONSE, HEAT_PUMP, 0x11, 15>;
using thermostat_room_temperature = F8_8Field<REQUEST, HEAT_PUMP, 0x11, 1>;

// Packet 40 00 13: DHW setpoint, pressure, flow
using dhw_setpoint = F8S8Field<RESPONSE, HEAT_PUMP, 0x13, 1>;
using water_pressure = U8Div10Field<RESPONSE, HEAT_PUMP, 0x13, 6>;
using water_flow = U16Div10Field<RESPONSE, HEAT_PUMP, 0x13, 9>;

// Packet 0x10 / 0x14: setpoints
using room_heating_setpoint = F8S8Field<REQUEST, HEAT_PUMP, 0x10, 8>;
using dhw_user_setpoint = F8S8Field<REQUEST, HEAT_PUMP, 0x10, 19>;  // dhw_setpoint = active target
using room_cooling_setpoint = F8S8Field<REQUEST, HEAT_PUMP, 0x10, 16>;
using lwt_setpoint = F8S8Field<RESPONSE, HEAT_PUMP, 0x14, 16>;
using lwt_heating_setpoint_abs = F8_8Field<REQUEST, HEAT_PUMP, 0x14, 1>;
using lwt_heating_deviation = S4Abs1cField<REQUEST, HEAT_PUMP, 0x14, 8>;

// Pseudo packet 00 00 0F made by P1P2Monitor on the ATmega (bridge status, about every 2 s)
using bus_voltage = U8Div10Field<REQUEST, HEAT_PUMP, 0x0F, 18>;
using atmega_supply_voltage = U8Div10Field<REQUEST, HEAT_PUMP, 0x0F, 19>;
using atmega_uptime = U32Field<REQUEST, HEAT_PUMP, 0x0F, 17>;
using atmega_read_errors = U8Field<REQUEST, HEAT_PUMP, 0x0F, 0>;
using atmega_error_budget = U8Field<REQUEST, HEAT_PUMP, 0x0F, 6>;
using atmega_write_budget = U8Field<REQUEST, HEAT_PUMP, 0x0F, 2>;
using atmega_parameter_writes = U16Field<REQUEST, HEAT_PUMP, 0x0F, 8>;
using aux_control_active = U8Field<REQUEST, HEAT_PUMP, 0x0F, 11>;       // 1 = L1 active (needed for writes)
using counter_requests_active = U8Field<REQUEST, HEAT_PUMP, 0x0F, 12>;  // 1 = C2 active (used by the switch)

// Packet 40 00 B8: counters. These packets only appear if a controller requests them.
using electricity_backup_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 3, 0x00>;
using electricity_backup_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 6, 0x00>;
using electricity_compressor_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 9, 0x00>;
using electricity_compressor_cooling = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 12, 0x00>;
using electricity_compressor_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 15, 0x00>;
using electricity_total = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 18, 0x00>;
using energy_produced_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 3, 0x01>;
using energy_produced_cooling = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 6, 0x01>;
using energy_produced_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 9, 0x01>;
using energy_produced_total = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 12, 0x01>;
using hours_circulation_pump = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 3, 0x02>;
using hours_compressor_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 6, 0x02>;
using hours_compressor_cooling = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 9, 0x02>;
using hours_compressor_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 12, 0x02>;
using hours_backup_heater_1_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 3, 0x03>;
using hours_backup_heater_1_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 6, 0x03>;
using hours_backup_heater_2_heating = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 9, 0x03>;
using hours_backup_heater_2_dhw = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 12, 0x03>;
using hours_booster_heater = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 15, 0x03>;
using hours_drain_pan_heater = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 18, 0x03>;
using compressor_starts = U24Field<RESPONSE, HEAT_PUMP, 0xB8, 12, 0x04>;

}  // namespace esphome::p1p2monitor::fields
