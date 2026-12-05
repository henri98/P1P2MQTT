#pragma once

// Check of P1P2Monitor commands (Daikin E-series build of the ATmega firmware).
// No ESPHome dependencies. Tests: esphome/tests/components/p1p2monitor/commands_test.cpp (run_tests.sh).
//
// Source: P1P2Monitor.ino (command switch) and doc/P1P2Monitor-commands.md of the P1P2MQTT project.
// A command letter without a value shows the current setting. Commands are not case-sensitive.

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace esphome::p1p2monitor::commands {

// The ATmega line buffer is 99 bytes: "1P2P" + command + '\0' (+ '\r' tolerance). So 94 characters at most.
static constexpr size_t MAX_COMMAND_LENGTH = 94;
static constexpr size_t MAX_WRITE_GROUPS = 10;  // WR_MAX: parameter writes the ATmega can buffer
static constexpr size_t MAX_RAW_BYTES = 24;     // WB_SIZE - 1: longest raw packet without CRC

enum class Access : uint8_t {
  BASIC,    // status queries and commands that stop bus activity: always allowed
  CONTROL,  // the ATmega writes to the heat pump: needs allow_control
  EXPERT,   // restarts, raw bus writes, timing and output format changes: needs allow_expert_commands
};

struct Check {
  bool valid{false};
  Access access{Access::BASIC};
  // True if the ATmega replies with a "* ..." line at once. A valid "E" command gets its reply
  // ("* wr ...") only when the parameter is written on the bus, some seconds later.
  bool immediate_reply{true};
  const char *error{nullptr};
};

inline Check invalid(const char *error) {
  Check c;
  c.error = error;
  return c;
}

inline Check valid(Access access, bool immediate_reply = true) {
  Check c;
  c.valid = true;
  c.access = access;
  c.immediate_reply = immediate_reply;
  return c;
}

// Read an unsigned decimal number at p. Returns false if there is no digit or the value is above max.
inline bool read_uint(const char *&p, unsigned long max, unsigned long *out) {
  if (!isdigit((unsigned char) *p))
    return false;
  unsigned long v = 0;
  while (isdigit((unsigned char) *p)) {
    v = v * 10 + (unsigned long) (*p - '0');
    if (v > max)
      return false;
    p++;
  }
  *out = v;
  return true;
}

// Number of hex digits at p.
inline size_t hex_run(const char *p) {
  size_t n = 0;
  while (isxdigit((unsigned char) p[n]))
    n++;
  return n;
}

// "E<type 2 hex><parameter 4 hex><value hex> [<type><parameter><value> ...]"
// The value must fit in the byte count of the packet type (P1P2Monitor writeParam()).
inline Check check_e(const char *p) {
  size_t groups = 0;
  while (*p != '\0') {
    const size_t n = hex_run(p);
    if (n < 7)
      return invalid("E: each group needs <type 2 hex><parameter 4 hex><value hex>");
    char type_hex[3] = {p[0], p[1], '\0'};
    const unsigned type = (unsigned) strtoul(type_hex, nullptr, 16);
    size_t value_digits;
    switch (type) {
      case 0x35:
      case 0x3A:
        value_digits = 2;
        break;
      case 0x36:
      case 0x3B:
        value_digits = 4;
        break;
      case 0x37:
      case 0x3C:
        value_digits = 6;
        break;
      case 0x38:
      case 0x39:
      case 0x3D:
        value_digits = 8;
        break;
      default:
        return invalid("E: packet type must be 35-3D");
    }
    if (n - 6 > value_digits)
      return invalid("E: value too long for the packet type");
    if (++groups > MAX_WRITE_GROUPS)
      return invalid("E: too many parameters in one command");
    p += n;
    if (*p == ' ') {
      p++;
      if (*p == '\0')
        return invalid("E: space at the end");
    } else if (*p != '\0') {
      return invalid("E: only hex digits and single spaces are allowed");
    }
  }
  if (groups == 0)
    return invalid("E: no parameter");
  return valid(Access::CONTROL, false);
}

// "W<hex bytes>", optionally with spaces between the bytes.
inline Check check_w(const char *p) {
  size_t digits = 0;
  for (; *p != '\0'; p++) {
    if (*p == ' ')
      continue;
    if (!isxdigit((unsigned char) *p))
      return invalid("W: only hex digits and spaces are allowed");
    digits++;
  }
  if (digits == 0 || digits % 2 != 0)
    return invalid("W: needs whole hex bytes");
  if (digits / 2 > MAX_RAW_BYTES)
    return invalid("W: packet too long");
  return valid(Access::EXPERT);
}

// A letter with no value (query), or with one decimal value 0..max that is EXPERT.
inline Check check_setting(const char *p, unsigned long max) {
  if (*p == '\0')
    return valid(Access::BASIC);
  unsigned long v;
  if (!read_uint(p, max, &v) || *p != '\0')
    return invalid("value out of range or not a number");
  return valid(Access::EXPERT);
}

inline Check check_l(const char *p) {
  if (*p == '\0')
    return valid(Access::BASIC);
  unsigned long v;
  if (!read_uint(p, 99, &v) || *p != '\0')
    return invalid("L: unknown value");
  switch (v) {
    case 0:  // auxiliary controller mode off (saved)
    case 2:  // off (not saved)
      return valid(Access::BASIC);
    case 1:   // on (saved)
    case 3:   // on (not saved)
    case 5:   // partial: reply only to 00 Fx 30
    case 80:  // simulated LCD backlight off
    case 81:  // simulated LCD backlight on
    case 90:  // normal user mode
    case 91:  // advanced user mode
    case 92:  // installer mode
      return valid(Access::CONTROL);
    case 96:  // duplicate filter off
    case 97:  // duplicate filter on
    case 98:  // send all data again
    case 99:  // restart the Daikin system
      return valid(Access::EXPERT);
    default:
      return invalid("L: unknown value");
  }
}

inline Check check_c(const char *p) {
  if (*p == '\0')
    return valid(Access::BASIC);
  unsigned long v;
  if (!read_uint(p, 255, &v) || *p != '\0')
    return invalid("C: value must be 0-255");
  // C0 stop, C1 one cycle (also stops C2), C2 each minute, C3+ one cycle (refused while C2 is active).
  return valid(Access::BASIC);
}

inline Check check_q(const char *p) {
  if (*p == '\0')
    return valid(Access::BASIC);
  unsigned long v;
  if (!read_uint(p, 255, &v) || *p != '\0')
    return invalid("Q: value must be 0-255");
  // Q0 stops cycle stealing. Q<n> starts it, which can cause bus collisions.
  return valid(v == 0 ? Access::BASIC : Access::EXPERT);
}

// "F" (show), "F0" (off), "F1" (on, last temperature), "F1 <temperature x 10>".
inline Check check_f(const char *p) {
  if (*p == '\0')
    return valid(Access::BASIC);
  unsigned long v;
  if (!read_uint(p, 1, &v))
    return invalid("F: use F0, F1 or F1 <temperature x 10>");
  if (v == 0)
    return *p == '\0' ? valid(Access::BASIC) : invalid("F0: no value allowed");
  if (*p == '\0')
    return valid(Access::CONTROL);
  if (*p != ' ')
    return invalid("F1: use a space before the temperature");
  p++;
  unsigned long t;
  if (!read_uint(p, 500, &t) || *p != '\0')
    return invalid("F1: temperature x 10 must be 0-500");
  return valid(Access::CONTROL);
}

// Check a command (upper case, without the "1P2P" prefix and without the newline).
inline Check check_command(const char *cmd) {
  const size_t len = strlen(cmd);
  if (len == 0)
    return invalid("empty command");
  if (len > MAX_COMMAND_LENGTH)
    return invalid("command too long");
  const char *arg = cmd + 1;
  switch (cmd[0]) {
    case 'V':  // version and status
      return *arg == '\0' ? valid(Access::BASIC) : invalid("V: no value allowed");
    case 'K':  // restart the ATmega
      return *arg == '\0' ? valid(Access::EXPERT) : invalid("K: no value allowed");
    case 'L':
      return check_l(arg);
    case 'C':
      return check_c(arg);
    case 'Q':
      return check_q(arg);
    case 'F':
      return check_f(arg);
    case 'E':
      return check_e(arg);
    case 'W':
      return check_w(arg);
    case 'M':  // Daikin model (3 generic, 4 version DA with MMI bug)
      return check_setting(arg, 255);
    case 'N':  // write budget (255 = no limit)
      return check_setting(arg, 255);
    case 'I':  // write budget increment period, 15-255 minutes
      return check_setting(arg, 255);
    case 'T':  // write delay in ms
      return check_setting(arg, 65535);
    case 'O':  // write delay timeout in ms
      return check_setting(arg, 65535);
    case 'U':  // software scope 0/1 (adds timing data to the output)
      return check_setting(arg, 1);
    case 'X':  // echo of the serial input 0/1
      return check_setting(arg, 1);
    default:
      return invalid("unknown command letter");
  }
}

}  // namespace esphome::p1p2monitor::commands
