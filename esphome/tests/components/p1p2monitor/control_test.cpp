// Tests for control.h: parameter read-back from the bus and the "E" commands, with packets from captures.
// Ported from tests/test_p1p2monitor2_control.cpp of the esphome-p1p2monitor test project, plus f8s8.

#include <cstdio>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "esphome/components/p1p2monitor/control.h"

namespace esphome::p1p2monitor::testing {

// Feed one packet in hex (header + payload + CRC), as in the bus log.
static bool feed(ParameterControl &c, const char *hex) {
  std::vector<uint8_t> b;
  for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
    unsigned v;
    sscanf(hex + i, "%2x", &v);
    b.push_back((uint8_t) v);
  }
  return c.handle_packet(b[0], b[1], b[2], b.data() + 3, b.size() - 4);
}

static std::string command(const ParameterControl &c) {
  char buf[96];
  c.build_command(buf, sizeof(buf));
  return buf;
}

// Status packets from the captures.
static const char *const MAIN_10 = "000010000101000000001405C005000800001600402F004F";
static const char *const HEAT_PUMP_10 = "400010000081012F0016001405DA050000000000400A00E5";
static const char *const MAIN_14 = "000014190014001900140000010000000000E9";

TEST(P1P2MonitorControl, SpaceOperationParameterReadBack) {
  // Three targets in one command. Without a status position, only the parameter packet counts.
  ParameterControl c;
  c.add_target(0x35, 0x002F);
  c.add_target(0x35, 0x0031);
  c.add_target(0x35, 0x002D);
  EXPECT_FALSE(feed(c, MAIN_10));
  EXPECT_TRUE(feed(c, "00F0352E00012F0001300001310001FFFFFFFFFFFF05"));
  EXPECT_EQ(c.value(), 1);
  EXPECT_TRUE(feed(c, "00F0352E00002F0000300000310000FFFFFFFFFFFFE4"));
  EXPECT_EQ(c.value(), 0);
  EXPECT_FALSE(feed(c, "40F0352E00012F0001300001310001FFFFFFFFFFFF05")) << "own reply 40 F0 35 is ignored";
  c.set_requested(1);
  EXPECT_EQ(command(c), "E35002F01 35003101 35002D01");
  EXPECT_FALSE(c.confirmed());
}

TEST(P1P2MonitorControl, SpaceOperationStatusBit) {
  // SPACE_OPERATION in __init__.py: status 00 00 10 byte 0 bit 0.
  ParameterControl c;
  c.add_target(0x35, 0x002F);
  c.set_status_bits(0x00, 0x10, 0, 0, 1);
  EXPECT_TRUE(feed(c, "000010018101000000001405C004000800001600402F00C3"));
  EXPECT_EQ(c.value(), 1);
}

TEST(P1P2MonitorControl, DhwStatusBit) {
  ParameterControl c;
  c.add_target(0x35, 0x0040);
  c.add_target(0x35, 0x003E);
  c.set_status_bits(0x40, 0x10, 3, 0, 1);
  EXPECT_TRUE(feed(c, HEAT_PUMP_10));
  EXPECT_EQ(c.value(), 1) << "byte 3 = 2F";
  c.set_requested(0);
  EXPECT_EQ(command(c), "E35004000 35003E00");
}

TEST(P1P2MonitorControl, OperationModeFromTwoBits) {
  ParameterControl c;
  c.add_target(0x3A, 0x004E);
  c.set_status_operation_mode();
  EXPECT_FALSE(feed(c, HEAT_PUMP_10)) << "needs both packets";
  EXPECT_TRUE(feed(c, MAIN_10));
  EXPECT_EQ(c.value(), 0) << "heating";
  EXPECT_FALSE(feed(c, "00F03A45005047004A4E00005B00005E00015F000091")) << "3A:004E = 0, no change";
  EXPECT_TRUE(feed(c, "00F03A4E0002FFFFFFFFFFFFFFFFFFFFFFFFFFFFFF00"));
  EXPECT_EQ(c.value(), 2) << "auto";
  c.set_requested(1);
  EXPECT_EQ(command(c), "E3A004E01");
}

TEST(P1P2MonitorControl, LwtProgramBits) {
  ParameterControl c;
  c.add_target(0x35, 0x0056);
  c.set_status_bits(0x00, 0x13, 2, 6, 3);
  EXPECT_TRUE(feed(c, "0000130000D0DD"));
  EXPECT_EQ(c.value(), 3) << "WD + schedule";
}

TEST(P1P2MonitorControl, LwtSetpointF8_8) {
  ParameterControl c;
  c.add_target(0x36, 0x0006);
  c.set_status_f8_8(0x00, 0x14, 1);
  EXPECT_TRUE(feed(c, MAIN_14));
  EXPECT_EQ(c.value(), 250) << "25.0";
  EXPECT_FALSE(feed(c, "00F0360600FA000700C8000800000009000A000A00FA00CD")) << "36:0006 = 250, no change";
  c.set_requested(255);
  EXPECT_EQ(command(c), "E36000600FF");
}

TEST(P1P2MonitorControl, LwtDeviationS4Abs1c) {
  ParameterControl c;
  c.add_target(0x36, 0x0008);
  c.set_status_s4abs1c(0x00, 0x14, 8);
  EXPECT_TRUE(feed(c, MAIN_14));
  EXPECT_EQ(c.value(), 0);
  c.set_requested(-20);
  EXPECT_EQ(command(c), "E360008FFEC") << "-2 K as two's complement";
  EXPECT_TRUE(feed(c, "0000141900140019001400120001000000000000"));
  EXPECT_EQ(c.value(), -20);
  EXPECT_TRUE(c.confirmed());
}

TEST(P1P2MonitorControl, LwtCoolingDeviationSigned) {
  ParameterControl c;
  c.add_target(0x36, 0x0009);
  EXPECT_FALSE(feed(c, MAIN_14));
  EXPECT_TRUE(feed(c, "00F0360600FA000700C8000800000009000A000A00FA00CD"));
  EXPECT_EQ(c.value(), 10) << "+1.0 K";
  EXPECT_TRUE(feed(c, "00F0360900F6FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF00"));
  EXPECT_EQ(c.value(), -10) << "-1.0 K, signed";
}

TEST(P1P2MonitorControl, RoomHeatingSetpointF8s8) {
  // ROOM_HEATING_SETPOINT: 00 00 10 bytes 7-8 = 14 05 -> 20.5 C.
  ParameterControl c;
  c.add_target(0x36, 0x0000);
  c.set_status_f8s8(0x00, 0x10, 8);
  EXPECT_TRUE(feed(c, MAIN_10));
  EXPECT_EQ(c.value(), 205);
  c.set_requested(210);
  EXPECT_EQ(command(c), "E36000000D2");
}

TEST(P1P2MonitorControl, F8s8Negative) {
  ParameterControl c;
  c.add_target(0x36, 0x0001);
  c.set_status_f8s8(0x00, 0x10, 1);
  EXPECT_TRUE(feed(c, "000010FD0300"));  // -3 + 0.3 -> -2.7, stored as -30 + 3 = -27
  EXPECT_EQ(c.value(), -27);
}

}  // namespace esphome::p1p2monitor::testing
