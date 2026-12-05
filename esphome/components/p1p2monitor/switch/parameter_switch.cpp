#include "parameter_switch.h"

namespace esphome::p1p2monitor {

void ParameterSwitch::set_hub(P1P2MonitorComponent *hub) {
  this->hub_ = hub;
  hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
    if (this->handle_packet(src, dst, type, payload, len))
      this->publish_state(this->value() != 0);
  });
}

void ParameterSwitch::write_state(bool state) {
  this->set_requested(state ? 1 : 0);
  this->hub_->request_write(this);
}

}  // namespace esphome::p1p2monitor
