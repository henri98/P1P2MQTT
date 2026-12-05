#include "parameter_select.h"

#include "esphome/core/log.h"

namespace esphome::p1p2monitor {

static constexpr auto &TAG = "p1p2monitor.select";

void ParameterSelect::set_hub(P1P2MonitorComponent *hub) {
  this->hub_ = hub;
  hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
    if (!this->handle_packet(src, dst, type, payload, len))
      return;
    if (this->value() >= 0 && (size_t) this->value() < this->size()) {
      this->publish_state((size_t) this->value());
    } else {
      ESP_LOGW(TAG, "'%s': unknown value %d on the bus", LOG_STR_ARG(this->get_log_name()), this->value());
    }
  });
}

void ParameterSelect::control(size_t index) {
  this->set_requested((int) index);
  this->hub_->request_write(this);
}

}  // namespace esphome::p1p2monitor
