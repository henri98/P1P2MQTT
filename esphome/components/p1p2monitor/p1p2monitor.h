#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "esphome/components/sensor/sensor.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"

#include "commands.h"
#include "control.h"
#include "fields.h"

namespace esphome::p1p2monitor {

// sensor.py defines P1P2MONITOR_SENSOR_LIST(F, sep) with one F(name) for each configured sensor.
#ifndef P1P2MONITOR_SENSOR_LIST
#define P1P2MONITOR_SENSOR_LIST(F, SEP)
#endif

static constexpr size_t HEADER_SIZE = 3;
static constexpr size_t MAX_PACKET_SIZE = 40;

// Command queue to the ATmega (same pattern as the pipsolar and tuya components).
static constexpr size_t COMMAND_QUEUE_SIZE = 4;
static constexpr size_t COMMAND_SIZE = commands::MAX_COMMAND_LENGTH + 1;
static constexpr uint32_t COMMAND_TIMEOUT_MS = 2000;  // time to wait for the "* ..." reply (not for "E" commands)
static constexpr uint32_t REPLY_LOG_MS = 10000;       // "* ..." lines in this time after a command are logged at INFO

// Parameter writes ("E" commands). Each write is stored in the memory of the heat pump, so these limits apply.
static constexpr size_t WRITE_QUEUE_SIZE = 4;
static constexpr uint32_t WRITE_DEBOUNCE_MS = 3000;       // send 3 s after the last change of the value
static constexpr uint32_t WRITE_MIN_INTERVAL_MS = 10000;  // at most one write each 10 s
static constexpr uint32_t WRITE_VERIFY_TIMEOUT_MS = 60000;  // the read-back must show the value within 60 s
static constexpr uint32_t STATUS_TIMEOUT_MS = 10000;      // the ATmega sends its status packet about each 2 s

class P1P2MonitorComponent : public Component, public uart::UARTDevice {
 public:
  P1P2MonitorComponent(uart::UARTComponent *uart, bool crc_check, GPIOPin *serial_enable_pin)
      : uart::UARTDevice(uart), crc_check_(crc_check), serial_enable_pin_(serial_enable_pin) {}

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

// Sensor setters
#define P1P2MONITOR_SET_SENSOR(s) \
  void set_##s(sensor::Sensor *sensor) { s_##s##_ = sensor; }
  P1P2MONITOR_SENSOR_LIST(P1P2MONITOR_SET_SENSOR, )

  // Call f(src, dst, type, payload, payload_len) for each valid packet (header and CRC removed).
  // Entities in the subdirectories (switch/, button/, ...) use this, so the hub does not need to know them.
  template<typename F> void add_on_packet_callback(F &&f) { this->packet_callbacks_.add(std::forward<F>(f)); }

  // Queue a P1P2Monitor command for the ATmega, without the "1P2P" prefix (for example "C2" or "E3600080000").
  // commands.h checks the command. CONTROL commands need allow_control, EXPERT commands need
  // allow_expert_commands. The same command twice in the queue is sent once. Returns false if refused.
  bool send_command(const char *cmd);

  // Queue a parameter write. It is sent only if allow_control is true and auxiliary control (L1) is active.
  // Returns false if the write is refused.
  bool request_write(ParameterWrite *write);

  void set_allow_control(bool allow) { this->allow_control_ = allow; }
  void set_allow_expert_commands(bool allow) { this->allow_expert_commands_ = allow; }

 protected:
  void handle_line_(const char *line);
  void handle_packet_(const uint8_t *packet, size_t len);
  void publish_sensors_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t payload_len);
  void process_commands_(uint32_t now);
  void process_writes_(uint32_t now);
  void transmit_(const char *cmd, uint32_t now, bool wait_reply);
  bool aux_control_active_(uint32_t now) const;

  // Config
  bool crc_check_;
  GPIOPin *serial_enable_pin_{nullptr};
  bool allow_control_{false};
  bool allow_expert_commands_{false};
#define P1P2MONITOR_DECLARE_SENSOR(s) sensor::Sensor *s_##s##_{nullptr};
  P1P2MONITOR_SENSOR_LIST(P1P2MONITOR_DECLARE_SENSOR, )

  // State
  std::array<char, 160> line_{};
  size_t line_len_{0};
  bool line_overflow_{false};
  std::array<uint8_t, 256> chunk_{};

  // Commands that wait to be sent. The first one is sent first.
  struct QueuedCommand {
    std::array<char, COMMAND_SIZE> text;
    bool wait_reply;  // false for "E": the ATmega replies only when it writes the parameter on the bus
  };
  std::array<QueuedCommand, COMMAND_QUEUE_SIZE> commands_{};
  size_t command_count_{0};
  // The command that was sent last. waiting_reply_ is true until the ATmega replies or the timeout ends.
  std::array<char, COMMAND_SIZE> sent_command_{};
  bool waiting_reply_{false};
  uint32_t sent_ms_{0};
  bool transmit_seen_{false};

  // Parameter writes that wait to be sent. The first one is sent first.
  std::array<ParameterWrite *, WRITE_QUEUE_SIZE> writes_{};
  size_t write_count_{0};
  // The write that was sent last. It stays here until the read-back confirms it or the verify timeout ends.
  ParameterWrite *sent_write_{nullptr};
  uint32_t write_sent_ms_{0};
  bool write_ever_sent_{false};

  // From the ATmega status packet (00 00 0F byte 11): auxiliary control (L1) active.
  bool aux_active_{false};
  uint32_t status_ms_{0};
  bool status_seen_{false};

  CallbackManager<void(uint8_t, uint8_t, uint8_t, const uint8_t *, size_t)> packet_callbacks_;
};

}  // namespace esphome::p1p2monitor
