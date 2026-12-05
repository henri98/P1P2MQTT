#include "parameter_number.h"

#include <cmath>

namespace esphome::p1p2monitor {

void ParameterNumber::set_hub(P1P2MonitorComponent *hub) {
  this->hub_ = hub;
  hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
    if (this->handle_packet(src, dst, type, payload, len))
      this->publish_state(this->value() / 10.0f);
  });
}

void ParameterNumber::control(float value) {
  this->set_requested((int) lroundf(value * 10.0f));
  this->hub_->request_write(this);
}

}  // namespace esphome::p1p2monitor
