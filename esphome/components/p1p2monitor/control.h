#pragma once

// Parameter writes and read-back for the control entities (switch/, select/, number/, climate/).
// No ESPHome dependencies. Tests: esphome/tests/components/p1p2monitor/control_test.cpp (run_tests.sh).
//
// A control writes one or more parameters with one "E" command (the same command as the stock P1P2MQTT
// firmware). It reads its current value back from the bus, from one or two sources:
//   - a status position in a packet that the main controller or the heat pump sends all the time, and
//   - the parameter itself, which the main controller sends to the auxiliary controllers (00 Fx 35..3D)
//     some seconds after each change.
// All positions are checked against P1P2_ParameterConversion.h of the stock firmware (see README).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace esphome::p1p2monitor {

class P1P2MonitorComponent;

// A parameter write that an entity asks for. The entity keeps the requested value, so a new request of the
// same entity replaces the older one.
class ParameterWrite {
 public:
  virtual ~ParameterWrite() = default;
  // Write the P1P2Monitor command for the requested value into buf, for example "E3600080014".
  virtual void build_command(char *buf, size_t size) const = 0;
  // True when the read-back from the bus shows the requested value.
  virtual bool confirmed() const = 0;

 protected:
  friend class P1P2MonitorComponent;
  uint32_t requested_ms_{0};
};

// Number of value bytes in a parameter of packet type 35..3D.
inline size_t parameter_size(uint8_t type) {
  switch (type) {
    case 0x35:
    case 0x3A:
      return 1;
    case 0x36:
    case 0x3B:
      return 2;
    case 0x37:
    case 0x3C:
      return 3;
    default:
      return 4;
  }
}

// Value conventions: the value is the number in the "E" command. For a 16-bit temperature parameter
// (type 36) that is the temperature x 10, and status positions are converted to the same scale.
class ParameterControl : public ParameterWrite {
 public:
  static constexpr size_t MAX_TARGETS = 3;

  // Parameters that one write changes. The first one is also read back from the parameter packets.
  void add_target(uint8_t type, uint16_t number) {
    if (this->target_count_ < MAX_TARGETS)
      this->targets_[this->target_count_++] = {type, number};
  }
  // Read the first target from the parameter packets of the main controller (default on).
  void set_parameter_read_back(bool on) { this->parameter_read_back_ = on; }

  // Status position: value = (payload[index] >> shift) & mask.
  void set_status_bits(uint8_t src, uint8_t type, uint8_t index, uint8_t shift, uint8_t mask) {
    this->status_ = {StatusKind::BITS, src, type, index, shift, mask};
  }
  // Status position: f8.8 temperature, payload[last - 1] = integer part, payload[last] = 1/256. Value x 10.
  void set_status_f8_8(uint8_t src, uint8_t type, uint8_t last) {
    this->status_ = {StatusKind::F8_8, src, type, last, 0, 0};
  }
  // Status position: f8s8 temperature, payload[last - 1] = signed integer part, payload[last] = 1/10. Value x 10.
  void set_status_f8s8(uint8_t src, uint8_t type, uint8_t last) {
    this->status_ = {StatusKind::F8S8, src, type, last, 0, 0};
  }
  // Status position: 4-bit magnitude, bit 4 = sign (deviation in K). Value x 10.
  void set_status_s4abs1c(uint8_t src, uint8_t type, uint8_t index) {
    this->status_ = {StatusKind::S4ABS1C, src, type, index, 0, 0};
  }
  // Operation mode (0 heating, 1 cooling, 2 auto) from two status bits:
  // 40 00 10 byte 2 bit 1 = cooling, 00 00 10 byte 9 bit 5 = auto (stock: Climate_Cooling, Climate_HC_Auto).
  void set_status_operation_mode() { this->status_ = {StatusKind::OPERATION_MODE, 0, 0, 0, 0, 0}; }

  // Handle a valid packet. Returns true if the read-back value changed (or is known for the first time).
  bool handle_packet(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
    int value;
    if (this->read_status_(src, dst, type, payload, len, &value) ||
        this->read_parameter_(src, dst, type, payload, len, &value))
      return this->set_value_(value);
    return false;
  }

  bool has_value() const { return this->has_value_; }
  int value() const { return this->value_; }
  int requested() const { return this->requested_; }
  void set_requested(int value) { this->requested_ = value; }

  // "E" + for each target: type (2 hex) + number (4 hex) + value (2 hex per byte, two's complement).
  void build_command(char *buf, size_t size) const override {
    size_t pos = 0;
    for (size_t i = 0; i < this->target_count_ && pos < size; i++) {
      const Target &t = this->targets_[i];
      const size_t bytes = parameter_size(t.type);
      const unsigned long mask = bytes >= 4 ? 0xFFFFFFFFul : ((1ul << (8 * bytes)) - 1);
      const int n = snprintf(buf + pos, size - pos, "%s%02X%04X%0*lX", i == 0 ? "E" : " ", t.type, t.number,
                             (int) (2 * bytes), ((unsigned long) (long) this->requested_) & mask);
      if (n < 0)
        break;
      pos += (size_t) n;
    }
  }

  bool confirmed() const override { return this->has_value_ && this->value_ == this->requested_; }

 protected:
  enum class StatusKind : uint8_t { NONE, BITS, F8_8, F8S8, S4ABS1C, OPERATION_MODE };
  struct Status {
    StatusKind kind;
    uint8_t src, type, index, shift, mask;
  };
  struct Target {
    uint8_t type;
    uint16_t number;
  };

  bool set_value_(int value) {
    if (this->has_value_ && value == this->value_)
      return false;
    this->value_ = value;
    this->has_value_ = true;
    return true;
  }

  // Status packets are sent to the heat pump address (destination 00).
  bool read_status_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *p, size_t len, int *value) {
    const Status &s = this->status_;
    if (s.kind == StatusKind::NONE || dst != 0x00)
      return false;
    if (s.kind == StatusKind::OPERATION_MODE) {
      if (src == 0x40 && type == 0x10 && len > 2) {
        this->cooling_ = (p[2] >> 1) & 0x01;
      } else if (src == 0x00 && type == 0x10 && len > 9) {
        this->auto_ = (p[9] >> 5) & 0x01;
      } else {
        return false;
      }
      if (this->cooling_ < 0 || this->auto_ < 0)
        return false;
      *value = this->auto_ ? 2 : this->cooling_;
      return true;
    }
    if (src != s.src || type != s.type || len <= s.index)
      return false;
    switch (s.kind) {
      case StatusKind::BITS:
        *value = (p[s.index] >> s.shift) & s.mask;
        return true;
      case StatusKind::F8_8:
        if (s.index < 1)
          return false;
        *value = (int) lroundf(((float) (int8_t) p[s.index - 1] + p[s.index] / 256.0f) * 10.0f);
        return true;
      case StatusKind::F8S8:
        if (s.index < 1)
          return false;
        *value = (int) (int8_t) p[s.index - 1] * 10 + p[s.index];
        return true;
      case StatusKind::S4ABS1C: {
        const int v = (p[s.index] & 0x0F) * 10;
        *value = (p[s.index] & 0x10) ? -v : v;
        return true;
      }
      default:
        return false;
    }
  }

  // Parameter packet from the main controller to an auxiliary controller (00 F0/F1/FF <type>):
  // groups of <number LSB> <number MSB> <value, LSB first>. FFFF = empty group.
  bool read_parameter_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *p, size_t len, int *value) const {
    if (!this->parameter_read_back_ || this->target_count_ == 0)
      return false;
    const Target &t = this->targets_[0];
    if (src != 0x00 || (dst & 0xF0) != 0xF0 || type != t.type)
      return false;
    const size_t bytes = parameter_size(type);
    bool found = false;
    for (size_t i = 0; i + 2 + bytes <= len; i += 2 + bytes) {
      const uint16_t number = (uint16_t) (p[i] | (p[i + 1] << 8));
      if (number != t.number)
        continue;
      uint32_t v = 0;
      for (size_t b = 0; b < bytes; b++)
        v |= (uint32_t) p[i + 2 + b] << (8 * b);
      // 16-bit values are signed (deviations are negative as two's complement).
      *value = bytes == 2 ? (int) (int16_t) v : (int) v;
      found = true;
    }
    return found;
  }

  Target targets_[MAX_TARGETS]{};
  size_t target_count_{0};
  bool parameter_read_back_{true};
  Status status_{StatusKind::NONE, 0, 0, 0, 0, 0};
  int8_t cooling_{-1};
  int8_t auto_{-1};
  bool has_value_{false};
  int value_{0};
  int requested_{0};
};

}  // namespace esphome::p1p2monitor
