#include "p1p2monitor.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "esphome/core/application.h"
#include "esphome/core/log.h"

namespace esphome::p1p2monitor {

static constexpr auto &TAG = "p1p2monitor";

// P1P2Monitor on the ATmega ignores input lines that do not start with this string.
static constexpr auto &MAGIC = "1P2P";

static const char *access_name(commands::Access access) {
  switch (access) {
    case commands::Access::CONTROL:
      return "control";
    case commands::Access::EXPERT:
      return "expert";
    default:
      return "basic";
  }
}

// CRC used on the Daikin P1/P2 bus: LSB first, generator 0xD9, start value 0.
static uint8_t p1p2_crc(const uint8_t *data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; i++) {
    uint8_t c = data[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = ((crc ^ c) & 0x01) ? ((crc >> 1) ^ 0xD9) : (crc >> 1);
      c >>= 1;
    }
  }
  return crc;
}

static int hex_digit(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  return -1;
}

// Parse the hex bytes that start at p (spaces before them are skipped). Returns the number of bytes.
static size_t parse_hex(const char *p, uint8_t *out, size_t capacity) {
  while (*p == ' ')
    p++;
  size_t n = 0;
  while (n < capacity) {
    const int high = hex_digit(p[0]);
    if (high < 0)
      break;
    const int low = hex_digit(p[1]);
    if (low < 0)
      break;
    out[n++] = (uint8_t) ((high << 4) | low);
    p += 2;
  }
  return n;
}

void P1P2MonitorComponent::setup() {
  if (this->serial_enable_pin_ != nullptr) {
    this->serial_enable_pin_->setup();
    this->serial_enable_pin_->digital_write(true);
  }
}

void P1P2MonitorComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "P1P2MonitorComponent:\n"
                "  CRC check: %s\n"
                "  Allow control: %s\n"
                "  Allow expert commands: %s",
                YESNO(this->crc_check_), YESNO(this->allow_control_), YESNO(this->allow_expert_commands_));
  LOG_PIN("  Serial enable pin: ", this->serial_enable_pin_);
#define P1P2MONITOR_LOG_SENSOR(s) LOG_SENSOR("  ", #s, this->s_##s##_);
  P1P2MONITOR_SENSOR_LIST(P1P2MONITOR_LOG_SENSOR, )
}

void P1P2MonitorComponent::loop() {
  // Read one chunk only in each loop() call. This limits the time in one call, for example after a WiFi stall
  // when the UART buffer is full. The remaining data stays in the UART buffer for the next call.
  // One chunk (256 B) in each loop (about 16 ms) is much more than the ATmega sends (about 700 B/s).
  this->process_commands_(App.get_loop_component_start_time());
  const size_t avail = this->available();
  if (avail == 0)
    return;
  const size_t n = std::min(avail, this->chunk_.size());
  if (!this->read_array(this->chunk_.data(), n))
    return;
  for (size_t i = 0; i < n; i++) {
    const char c = (char) this->chunk_[i];
    if (c == '\r')
      continue;
    if (c == '\n') {
      if (this->line_overflow_) {
        ESP_LOGW(TAG, "Line longer than %u characters, dropped", (unsigned) (this->line_.size() - 1));
      } else if (this->line_len_ > 0) {
        this->line_[this->line_len_] = '\0';
        this->handle_line_(this->line_.data());
      }
      this->line_len_ = 0;
      this->line_overflow_ = false;
      continue;
    }
    if (this->line_len_ < this->line_.size() - 1) {
      this->line_[this->line_len_++] = c;
    } else {
      this->line_overflow_ = true;
    }
  }
}

bool P1P2MonitorComponent::send_command(const char *cmd) {
  // Remove spaces at the start and at the end, and change to upper case (the ATmega accepts both cases).
  while (*cmd == ' ')
    cmd++;
  size_t len = strlen(cmd);
  while (len > 0 && cmd[len - 1] == ' ')
    len--;
  if (len > commands::MAX_COMMAND_LENGTH) {
    ESP_LOGW(TAG, "Command refused: longer than %u characters", (unsigned) commands::MAX_COMMAND_LENGTH);
    return false;
  }
  std::array<char, COMMAND_SIZE> text{};
  for (size_t i = 0; i < len; i++)
    text[i] = (char) toupper((unsigned char) cmd[i]);

  const commands::Check check = commands::check_command(text.data());
  if (!check.valid) {
    ESP_LOGW(TAG, "Command '%s' refused: %s", text.data(), check.error);
    return false;
  }
  if (check.access == commands::Access::CONTROL && !this->allow_control_) {
    ESP_LOGW(TAG, "Command '%s' refused: needs allow_control", text.data());
    return false;
  }
  if (check.access == commands::Access::EXPERT && !this->allow_expert_commands_) {
    ESP_LOGW(TAG, "Command '%s' refused: needs allow_expert_commands", text.data());
    return false;
  }
  for (size_t i = 0; i < this->command_count_; i++) {
    if (strcmp(this->commands_[i].text.data(), text.data()) == 0) {
      ESP_LOGD(TAG, "Command '%s' is already in the queue", text.data());
      return true;
    }
  }
  if (this->command_count_ >= COMMAND_QUEUE_SIZE) {
    ESP_LOGW(TAG, "Command '%s' refused: queue full", text.data());
    return false;
  }
  ESP_LOGD(TAG, "Command '%s' queued (%s)", text.data(), access_name(check.access));
  this->commands_[this->command_count_++] = {text, check.immediate_reply};
  return true;
}

bool P1P2MonitorComponent::request_write(ParameterWrite *write) {
  if (!this->allow_control_) {
    ESP_LOGW(TAG, "Write refused: allow_control is false");
    return false;
  }
  size_t pos = 0;
  while (pos < this->write_count_ && this->writes_[pos] != write)
    pos++;
  const bool queued = pos < this->write_count_;
  if (write->confirmed()) {
    // The read-back already shows the value (for example, the user changed the value back): nothing to send.
    if (queued) {
      for (size_t i = pos + 1; i < this->write_count_; i++)
        this->writes_[i - 1] = this->writes_[i];
      this->write_count_--;
    }
    ESP_LOGD(TAG, "Write not needed: the value is already set");
    return true;
  }
  if (!queued) {
    if (this->write_count_ >= WRITE_QUEUE_SIZE) {
      ESP_LOGW(TAG, "Write refused: queue full");
      return false;
    }
    this->writes_[this->write_count_++] = write;
  }
  // Start the debounce time again. The entity keeps the new value, so the queued write uses it.
  write->requested_ms_ = millis();
  return true;
}

void P1P2MonitorComponent::process_commands_(uint32_t now) {
  // Send one command at a time. Send the next one after the reply or after the timeout.
  if (this->waiting_reply_) {
    if (now - this->sent_ms_ < COMMAND_TIMEOUT_MS)
      return;
    ESP_LOGW(TAG, "No reply from the ATmega to '%s'", this->sent_command_.data());
    this->waiting_reply_ = false;
  }
  if (this->command_count_ == 0) {
    this->process_writes_(now);
    return;
  }
  const QueuedCommand cmd = this->commands_[0];
  for (size_t i = 1; i < this->command_count_; i++)
    this->commands_[i - 1] = this->commands_[i];
  this->command_count_--;
  this->transmit_(cmd.text.data(), now, cmd.wait_reply);
}

void P1P2MonitorComponent::process_writes_(uint32_t now) {
  // 1. One write at a time: wait until the read-back confirms the last write, or until the timeout.
  if (this->sent_write_ != nullptr) {
    if (this->sent_write_->confirmed()) {
      ESP_LOGI(TAG, "Write confirmed by the read-back after %u s", (unsigned) ((now - this->write_sent_ms_) / 1000));
      this->sent_write_ = nullptr;
    } else if (now - this->write_sent_ms_ >= WRITE_VERIFY_TIMEOUT_MS) {
      ESP_LOGW(TAG, "Write not confirmed by the read-back after %u s", (unsigned) (WRITE_VERIFY_TIMEOUT_MS / 1000));
      this->sent_write_ = nullptr;
    } else {
      return;
    }
  }
  // 2. Send the next write after the debounce time, and not sooner than the minimum interval.
  if (this->write_count_ == 0)
    return;
  ParameterWrite *write = this->writes_[0];
  if (now - write->requested_ms_ < WRITE_DEBOUNCE_MS)
    return;
  if (this->write_ever_sent_ && now - this->write_sent_ms_ < WRITE_MIN_INTERVAL_MS)
    return;
  for (size_t i = 1; i < this->write_count_; i++)
    this->writes_[i - 1] = this->writes_[i];
  this->write_count_--;
  if (write->confirmed()) {
    ESP_LOGD(TAG, "Write not needed any more: the value is already set");
    return;
  }
  if (!this->aux_control_active_(now)) {
    ESP_LOGW(TAG, "Write refused: auxiliary control (L1) is not active on the ATmega");
    return;
  }
  char cmd[COMMAND_SIZE];
  write->build_command(cmd, sizeof(cmd));
  // P1P2Monitor replies to a valid "E" command only when it writes the parameter on the bus ("* wr ..."),
  // which can be some seconds later. So do not wait for a reply. The read-back check confirms the write.
  this->transmit_(cmd, now, false);
  this->sent_write_ = write;
  this->write_sent_ms_ = now;
  this->write_ever_sent_ = true;
}

void P1P2MonitorComponent::transmit_(const char *cmd, uint32_t now, bool wait_reply) {
  strncpy(this->sent_command_.data(), cmd, COMMAND_SIZE - 1);
  ESP_LOGI(TAG, "Send to ATmega: %s%s", MAGIC, this->sent_command_.data());
  this->write_str(MAGIC);
  this->write_str(this->sent_command_.data());
  this->write_byte('\n');
  this->waiting_reply_ = wait_reply;
  this->sent_ms_ = now;
  this->transmit_seen_ = true;
}

bool P1P2MonitorComponent::aux_control_active_(uint32_t now) const {
  // The state is known only if a status packet came recently.
  return this->status_seen_ && this->aux_active_ && now - this->status_ms_ < STATUS_TIMEOUT_MS;
}

void P1P2MonitorComponent::handle_line_(const char *line) {
  // "* ...": message from P1P2Monitor, for example the reply to a command.
  // Lines shortly after a command are probably replies (also the later "* wr ..."), so log them at INFO.
  if (line[0] == '*') {
    this->waiting_reply_ = false;
    if (this->transmit_seen_ && millis() - this->sent_ms_ < REPLY_LOG_MS) {
      ESP_LOGI(TAG, "ATmega: %s", line);
    } else {
      ESP_LOGD(TAG, "ATmega: %s", line);
    }
    return;
  }
  // Only "R" lines are packets without bus errors. This version ignores all other lines.
  if (line[0] != 'R' || line[1] != ' ')
    return;
  uint8_t packet[MAX_PACKET_SIZE];
  if (line[2] == 'P') {
    // "R P <hex>": pseudo packet made by P1P2Monitor itself (bridge status), not from the bus.
    // The hex data starts after "R P" (there is no ':'). Always check the CRC.
    const size_t len = parse_hex(line + 3, packet, sizeof(packet));
    if (len >= HEADER_SIZE + 1 && p1p2_crc(packet, len - 1) == packet[len - 1])
      this->handle_packet_(packet, len);
    return;
  }
  // "R T  0.045: <hex>": bus packet. The hex data starts after the ':'.
  const char *data = strchr(line, ':');
  if (data == nullptr)
    return;
  const size_t len = parse_hex(data + 1, packet, sizeof(packet));
  if (len < HEADER_SIZE + 1) {
    ESP_LOGV(TAG, "Short line: %s", line);
    return;
  }
  if (this->crc_check_ && p1p2_crc(packet, len - 1) != packet[len - 1]) {
    ESP_LOGW(TAG, "CRC error: %s", line);
    return;
  }
  this->handle_packet_(packet, len);
}

void P1P2MonitorComponent::handle_packet_(const uint8_t *packet, size_t len) {
  // Remove the header and the CRC byte.
  const uint8_t *payload = packet + HEADER_SIZE;
  const size_t payload_len = len - HEADER_SIZE - 1;
  if (fields::aux_control_active::matches(packet[0], packet[1], packet[2], payload, payload_len)) {
    this->aux_active_ = fields::aux_control_active::decode(payload) != 0;
    this->status_ms_ = App.get_loop_component_start_time();
    this->status_seen_ = true;
  }
  this->publish_sensors_(packet[0], packet[1], packet[2], payload, payload_len);
  this->packet_callbacks_.call(packet[0], packet[1], packet[2], payload, payload_len);
}

void P1P2MonitorComponent::publish_sensors_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t payload_len) {
#define P1P2MONITOR_PUBLISH_SENSOR(s) \
  if (this->s_##s##_ != nullptr && fields::s::matches(src, dst, type, payload, payload_len)) \
    this->s_##s##_->publish_state(fields::s::decode(payload));
  P1P2MONITOR_SENSOR_LIST(P1P2MONITOR_PUBLISH_SENSOR, )
}

}  // namespace esphome::p1p2monitor
