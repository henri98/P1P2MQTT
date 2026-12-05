// Tests for commands.h: syntax check and access level of P1P2Monitor commands.
// Ported from tests/test_p1p2monitor2_commands.cpp of the esphome-p1p2monitor test project.

#include <gtest/gtest.h>

#include "esphome/components/p1p2monitor/commands.h"

namespace esphome::p1p2monitor::commands::testing {

static void expect_valid(const char *cmd, Access access, bool immediate_reply = true) {
  const Check c = check_command(cmd);
  EXPECT_TRUE(c.valid) << "'" << cmd << "': " << (c.error ? c.error : "-");
  EXPECT_EQ(c.access, access) << "'" << cmd << "'";
  EXPECT_EQ(c.immediate_reply, immediate_reply) << "'" << cmd << "'";
}

static void expect_invalid(const char *cmd) { EXPECT_FALSE(check_command(cmd).valid) << "'" << cmd << "'"; }

TEST(P1P2MonitorCommands, Basic) {
  for (const char *q : {"V", "L", "C", "Q", "F", "M", "N", "I", "T", "O", "U", "X"})
    expect_valid(q, Access::BASIC);
  for (const char *b : {"L0", "L2", "C0", "C1", "C2", "C3", "Q0", "F0"})
    expect_valid(b, Access::BASIC);
}

TEST(P1P2MonitorCommands, Control) {
  for (const char *l : {"L1", "L3", "L5", "L80", "L81", "L90", "L91", "L92"})
    expect_valid(l, Access::CONTROL);
  expect_valid("F1", Access::CONTROL);
  expect_valid("F1 205", Access::CONTROL);
  // "E" commands reply only when the parameter is written on the bus.
  expect_valid("E3600080000", Access::CONTROL, false);
  expect_valid("E360008FFEC", Access::CONTROL, false);
  expect_valid("E35002F01 35003101 35002D01", Access::CONTROL, false);
  expect_valid("E3A004E2", Access::CONTROL, false);
  expect_valid("E36000800", Access::CONTROL, false);  // short value: the ATmega reads it with %8lx
  expect_valid("E3D0001FFFFFFFF", Access::CONTROL, false);
}

TEST(P1P2MonitorCommands, Expert) {
  for (const char *e : {"K", "L96", "L97", "L98", "L99", "Q9", "M3", "N255", "I15", "T50", "O2500", "U1", "X0"})
    expect_valid(e, Access::EXPERT);
  expect_valid("W400012AB", Access::EXPERT);
  expect_valid("W 40 00 12", Access::EXPERT);
}

TEST(P1P2MonitorCommands, Invalid) {
  for (const char *bad :
       {"", "Z", "V1", "K1", "L4", "L100", "L1X", "C256", "U2", "X5", "F2", "F1205", "F1 501", "F0 1", "E", "E360008",
        "E36000800X", "E340008000", "E3500400100", "E360008100000", "E35002F01  35003101", "E35002F01 ", "E35002F0G",
        "W", "W4", "W40G0", "M-1"})
    expect_invalid(bad);
  // More than MAX_WRITE_GROUPS parameters in one command.
  expect_invalid("E35002F01 35002F01 35002F01 35002F01 35002F01 35002F01 35002F01 35002F01 35002F01 35002F01 35002F01");
}

}  // namespace esphome::p1p2monitor::commands::testing
