// Tests for fields.h: packet positions and conversions of the sensors, with real packets.
// Packets and expected values come from the captures of the esphome-p1p2monitor test project
// (tests/test_decoder.cpp), checked against the MMI of an EHVX08S23EA6V.

#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "esphome/components/p1p2monitor/fields.h"

namespace esphome::p1p2monitor::fields::testing {

// A bus packet in hex: header (3 bytes) + payload + CRC.
struct Packet {
  std::vector<uint8_t> bytes;
  uint8_t src() const { return bytes[0]; }
  uint8_t dst() const { return bytes[1]; }
  uint8_t type() const { return bytes[2]; }
  const uint8_t *payload() const { return bytes.data() + 3; }
  size_t payload_len() const { return bytes.size() - 4; }
};

static Packet parse(const char *hex) {
  Packet p;
  for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
    unsigned v;
    sscanf(hex + i, "%2x", &v);
    p.bytes.push_back((uint8_t) v);
  }
  return p;
}

// Same CRC as p1p2monitor.cpp: the packets below must be real, complete packets.
static uint8_t crc(const Packet &p) {
  uint8_t crc = 0;
  for (size_t i = 0; i + 1 < p.bytes.size(); i++) {
    uint8_t c = p.bytes[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = ((crc ^ c) & 0x01) ? ((crc >> 1) ^ 0xD9) : (crc >> 1);
      c >>= 1;
    }
  }
  return crc;
}

// Check that the field matches the packet, then return the decoded value.
template<typename F> static float decode(const Packet &p) {
  EXPECT_TRUE(F::matches(p.src(), p.dst(), p.type(), p.payload(), p.payload_len()));
  return F::decode(p.payload());
}

static const char *const MAIN_10 = "000010018101000000001405C004000800001600402F00C3";
static const char *const TEMPERATURES = "40001119A62F48028016C019BC1990154C00E2000000009E";
static const char *const DHW_13 = "4000132F0008D08080128000540222FFFF00002B";
static const char *const SETPOINTS_14 = "40001419001400190014000001000000000019002D0080";
static const char *const ELECTRICITY = "4000B80000011800034B000A8600008A0006D700164A66";
static const char *const ENERGY = "4000B8010033A10003F5001522004CB82C";
static const char *const HOURS = "4000B8020017AC00115A00011400033806";
static const char *const BRIDGE_STATUS = "00000F0000640F000014000500F001010300012E1297217F";

TEST(P1P2MonitorFields, PacketsHaveValidCrc) {
  for (const char *hex :
       {MAIN_10, TEMPERATURES, DHW_13, SETPOINTS_14, ELECTRICITY, ENERGY, HOURS, BRIDGE_STATUS}) {
    const Packet p = parse(hex);
    EXPECT_EQ(crc(p), p.bytes.back()) << hex;
  }
}

TEST(P1P2MonitorFields, Temperatures) {
  const Packet p = parse(TEMPERATURES);
  EXPECT_NEAR(decode<leaving_water_temperature>(p), 25.65f, 0.01f);
  EXPECT_NEAR(decode<return_water_temperature>(p), 22.75f, 0.01f);
  EXPECT_NEAR(decode<dhw_tank_temperature>(p), 47.28f, 0.01f);
  EXPECT_NEAR(decode<room_temperature>(p), 21.30f, 0.01f);
  EXPECT_NEAR(decode<outdoor_temperature>(p), 0.88f, 0.01f);
}

TEST(P1P2MonitorFields, DhwPressureFlow) {
  const Packet p = parse(DHW_13);
  EXPECT_NEAR(decode<dhw_setpoint>(p), 47.0f, 0.01f);
  EXPECT_NEAR(decode<water_pressure>(p), 1.8f, 0.01f);
  EXPECT_NEAR(decode<water_flow>(p), 8.4f, 0.01f);
}

TEST(P1P2MonitorFields, Setpoints) {
  EXPECT_NEAR(decode<room_heating_setpoint>(parse(MAIN_10)), 20.5f, 0.01f);
  EXPECT_NEAR(decode<lwt_setpoint>(parse(SETPOINTS_14)), 25.0f, 0.01f);
}

TEST(P1P2MonitorFields, CountersUseSubtype) {
  const Packet electricity = parse(ELECTRICITY);
  const Packet energy = parse(ENERGY);
  const Packet hours = parse(HOURS);
  EXPECT_NEAR(decode<electricity_compressor_heating>(electricity), 2694.0f, 0.5f);
  EXPECT_NEAR(decode<electricity_total>(electricity), 5706.0f, 0.5f);
  EXPECT_NEAR(decode<energy_produced_heating>(energy), 13217.0f, 0.5f);
  EXPECT_NEAR(decode<energy_produced_total>(energy), 19640.0f, 0.5f);
  EXPECT_NEAR(decode<hours_compressor_heating>(hours), 4442.0f, 0.5f);
  // Payload byte 0 selects the counter group: an energy field must not match the electricity packet.
  EXPECT_FALSE(energy_produced_total::matches(electricity.src(), electricity.dst(), electricity.type(),
                                              electricity.payload(), electricity.payload_len()));
}

TEST(P1P2MonitorFields, BridgeStatus) {
  const Packet p = parse(BRIDGE_STATUS);
  EXPECT_NEAR(decode<bus_voltage>(p), 15.1f, 0.01f);
  EXPECT_NEAR(decode<atmega_supply_voltage>(p), 3.3f, 0.01f);
  EXPECT_NEAR(decode<atmega_uptime>(p), 77330.0f, 0.5f);
  EXPECT_NEAR(decode<atmega_parameter_writes>(p), 5.0f, 0.01f);
}

TEST(P1P2MonitorFields, WrongSourceDoesNotMatch) {
  // thermostat_room_temperature (00 00 11) must not match the heat pump packet 40 00 11.
  const Packet p = parse(TEMPERATURES);
  EXPECT_FALSE(thermostat_room_temperature::matches(p.src(), p.dst(), p.type(), p.payload(), p.payload_len()));
}

}  // namespace esphome::p1p2monitor::fields::testing
