#pragma once

#include <cstdio>

#include "esphome/components/p1p2monitor/p1p2monitor.h"
#include "esphome/components/text_sensor/text_sensor.h"

namespace esphome::p1p2monitor {

// Text sensor for values from the bus that seldom change (model name, micon IDs). Publishes only on a change.
class PacketTextSensor : public text_sensor::TextSensor {
 public:
  enum class Kind : uint8_t {
    INDOOR_UNIT_MODEL,  // 40 00 B1: ASCII from payload byte 1. Sent now and then.
    INDOOR_MICON_ID,    // 40 00 13: payload bytes 10-11 as hex.
    OUTDOOR_MICON_ID,   // 40 00 13: payload bytes 12-13 as hex. FFFF = not reported (ignored).
  };

  void set_kind(Kind kind) { this->kind_ = kind; }

  void set_hub(P1P2MonitorComponent *hub) {
    hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
      char buf[TEXT_SIZE];
      if (src == 0x40 && dst == 0x00 && this->decode_(type, payload, len, buf))
        this->update_(buf);
    });
  }

 protected:
  static constexpr size_t TEXT_SIZE = 32;

  bool decode_(uint8_t type, const uint8_t *payload, size_t len, char *out) const {
    switch (this->kind_) {
      case Kind::INDOOR_UNIT_MODEL: {
        if (type != 0xB1 || len < 2)
          return false;
        size_t n = 0;
        for (size_t i = 1; i < len && n + 1 < TEXT_SIZE; i++) {
          if (payload[i] < 0x20 || payload[i] > 0x7E)
            break;
          out[n++] = (char) payload[i];
        }
        while (n > 0 && out[n - 1] == ' ')
          n--;
        out[n] = '\0';
        return n > 0;
      }
      case Kind::INDOOR_MICON_ID:
        if (type != 0x13 || len <= 11)
          return false;
        snprintf(out, TEXT_SIZE, "%02X%02X", payload[10], payload[11]);
        return true;
      case Kind::OUTDOOR_MICON_ID:
        if (type != 0x13 || len <= 13 || (payload[12] == 0xFF && payload[13] == 0xFF))
          return false;
        snprintf(out, TEXT_SIZE, "%02X%02X", payload[12], payload[13]);
        return true;
    }
    return false;
  }

  void update_(const char *text) {
    if (!this->has_state() || this->state != text)
      this->publish_state(text);
  }

  Kind kind_{Kind::INDOOR_UNIT_MODEL};
};

}  // namespace esphome::p1p2monitor
