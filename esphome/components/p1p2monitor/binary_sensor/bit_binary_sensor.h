#pragma once

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/p1p2monitor/p1p2monitor.h"

namespace esphome::p1p2monitor {

// One bit of a status packet: state = (payload[index] >> bit) & 1.
// Status packets go to the heat pump address (destination 00).
class BitBinarySensor : public binary_sensor::BinarySensor {
 public:
  void set_position(uint8_t src, uint8_t type, uint8_t index, uint8_t bit) {
    this->src_ = src;
    this->type_ = type;
    this->index_ = index;
    this->bit_ = bit;
  }

  void set_hub(P1P2MonitorComponent *hub) {
    hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
      if (src != this->src_ || dst != 0x00 || type != this->type_ || len <= this->index_)
        return;
      // BinarySensor publishes only when the state changes.
      this->publish_state((payload[this->index_] >> this->bit_) & 0x01);
    });
  }

 protected:
  uint8_t src_{0};
  uint8_t type_{0};
  uint8_t index_{0};
  uint8_t bit_{0};
};

}  // namespace esphome::p1p2monitor
