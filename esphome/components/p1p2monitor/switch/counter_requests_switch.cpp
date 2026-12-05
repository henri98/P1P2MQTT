#include "counter_requests_switch.h"

namespace esphome::p1p2monitor {

void CounterRequestsSwitch::set_hub(P1P2MonitorComponent *hub) {
  this->hub_ = hub;
  hub->add_on_packet_callback(
      [this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t payload_len) {
        if (!fields::counter_requests_active::matches(src, dst, type, payload, payload_len))
          return;
        const bool on = fields::counter_requests_active::decode(payload) != 0;
        if (!this->has_state() || this->state != on)
          this->publish_state(on);
      });
}

void CounterRequestsSwitch::write_state(bool state) { this->hub_->send_command(state ? "C2" : "C0"); }

}  // namespace esphome::p1p2monitor
