#include "parameter_climate.h"

#include <cmath>

namespace esphome::p1p2monitor {

// HubClimate

void HubClimate::set_hub(P1P2MonitorComponent *hub) {
  this->hub_ = hub;
  hub->add_on_packet_callback([this](uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
    if (this->handle_packet_(src, dst, type, payload, len))
      this->publish_state();
  });
}

void HubClimate::set_current_temperature_sensor(sensor::Sensor *sensor) {
  this->current_temperature_sensor_ = sensor;
  sensor->add_on_state_callback([this](float state) {
    // The sensor publishes each packet (about every 2 s). Publish the climate state only on a change.
    if (state == this->current_temperature || (std::isnan(state) && std::isnan(this->current_temperature)))
      return;
    this->current_temperature = state;
    this->publish_state();
  });
}

climate::ClimateTraits HubClimate::base_traits_() const {
  climate::ClimateTraits traits;
  if (this->current_temperature_sensor_ != nullptr)
    traits.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
  traits.set_visual_min_temperature(this->min_temperature_);
  traits.set_visual_max_temperature(this->max_temperature_);
  traits.set_visual_target_temperature_step(this->step_);
  traits.set_visual_current_temperature_step(0.1f);
  return traits;
}

int HubClimate::clamp_x10_(float temperature) const {
  const float t = std::fmin(std::fmax(temperature, this->min_temperature_), this->max_temperature_);
  return (int) lroundf(t * 10.0f);
}

// ParameterClimate (DHW)

bool ParameterClimate::handle_packet_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
  bool changed = false;
  if (this->mode_.handle_packet(src, dst, type, payload, len)) {
    this->mode = this->mode_.value() != 0 ? climate::CLIMATE_MODE_HEAT : climate::CLIMATE_MODE_OFF;
    changed = true;
  }
  if (this->target_.handle_packet(src, dst, type, payload, len)) {
    this->target_temperature = this->target_.value() / 10.0f;
    changed = true;
  }
  if (this->has_boost_ && this->boost_.handle_packet(src, dst, type, payload, len)) {
    this->preset = this->boost_.value() != 0 ? climate::CLIMATE_PRESET_BOOST : climate::CLIMATE_PRESET_NONE;
    changed = true;
  }
  return changed;
}

climate::ClimateTraits ParameterClimate::traits() {
  climate::ClimateTraits traits = this->base_traits_();
  traits.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_HEAT});
  if (this->has_boost_)
    traits.set_supported_presets({climate::CLIMATE_PRESET_NONE, climate::CLIMATE_PRESET_BOOST});
  return traits;
}

void ParameterClimate::control(const climate::ClimateCall &call) {
  // Only queue the writes. The state changes when the read-back from the bus shows the new value.
  if (call.get_mode().has_value()) {
    const climate::ClimateMode mode = *call.get_mode();
    if (mode == climate::CLIMATE_MODE_OFF || mode == climate::CLIMATE_MODE_HEAT) {
      this->mode_.set_requested(mode == climate::CLIMATE_MODE_HEAT ? 1 : 0);
      this->hub_->request_write(&this->mode_);
    }
  }
  if (call.get_target_temperature().has_value()) {
    this->target_.set_requested(this->clamp_x10_(*call.get_target_temperature()));
    this->hub_->request_write(&this->target_);
  }
  if (this->has_boost_ && call.get_preset().has_value()) {
    const climate::ClimatePreset preset = *call.get_preset();
    if (preset == climate::CLIMATE_PRESET_NONE || preset == climate::CLIMATE_PRESET_BOOST) {
      this->boost_.set_requested(preset == climate::CLIMATE_PRESET_BOOST ? 1 : 0);
      this->hub_->request_write(&this->boost_);
    }
  }
}

// RoomClimate

climate::ClimateMode RoomClimate::read_mode_() const {
  // Until the on/off state is known, show OFF (a climate entity has no "unknown" mode).
  if (!this->on_.has_value() || this->on_.value() == 0)
    return climate::CLIMATE_MODE_OFF;
  if (!this->operation_mode_.has_value())
    return climate::CLIMATE_MODE_HEAT;
  switch (this->operation_mode_.value()) {
    case 1:
      return climate::CLIMATE_MODE_COOL;
    case 2:
      return climate::CLIMATE_MODE_HEAT_COOL;
    default:
      return climate::CLIMATE_MODE_HEAT;
  }
}

bool RoomClimate::handle_packet_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) {
  bool changed = false;
  // Call each control: one packet can carry more than one value.
  changed |= this->on_.handle_packet(src, dst, type, payload, len);
  changed |= this->operation_mode_.handle_packet(src, dst, type, payload, len);
  if (this->heating_setpoint_.handle_packet(src, dst, type, payload, len)) {
    this->target_temperature_low = this->heating_setpoint_.value() / 10.0f;
    changed = true;
  }
  if (this->cooling_setpoint_.handle_packet(src, dst, type, payload, len)) {
    this->target_temperature_high = this->cooling_setpoint_.value() / 10.0f;
    changed = true;
  }
  const climate::ClimateMode mode = this->read_mode_();
  if (mode != this->mode) {
    this->mode = mode;
    changed = true;
  }
  return changed;
}

climate::ClimateTraits RoomClimate::traits() {
  climate::ClimateTraits traits = this->base_traits_();
  traits.add_feature_flags(climate::CLIMATE_SUPPORTS_TWO_POINT_TARGET_TEMPERATURE |
                           climate::CLIMATE_REQUIRES_TWO_POINT_TARGET_TEMPERATURE);
  traits.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_HEAT, climate::CLIMATE_MODE_COOL,
                              climate::CLIMATE_MODE_HEAT_COOL});
  return traits;
}

void RoomClimate::control(const climate::ClimateCall &call) {
  // Only queue the writes. The state changes when the read-back from the bus shows the new value.
  // The hub sends nothing for a write that the read-back already shows.
  if (call.get_mode().has_value()) {
    int operation_mode = -1;
    switch (*call.get_mode()) {
      case climate::CLIMATE_MODE_HEAT:
        operation_mode = 0;
        break;
      case climate::CLIMATE_MODE_COOL:
        operation_mode = 1;
        break;
      case climate::CLIMATE_MODE_HEAT_COOL:
        operation_mode = 2;
        break;
      default:
        break;
    }
    if (*call.get_mode() == climate::CLIMATE_MODE_OFF) {
      this->on_.set_requested(0);
      this->hub_->request_write(&this->on_);
    } else if (operation_mode >= 0) {
      // First the operation mode, then space operation on: the queue sends the writes in this order.
      this->operation_mode_.set_requested(operation_mode);
      this->hub_->request_write(&this->operation_mode_);
      this->on_.set_requested(1);
      this->hub_->request_write(&this->on_);
    }
  }
  if (call.get_target_temperature_low().has_value()) {
    this->heating_setpoint_.set_requested(this->clamp_x10_(*call.get_target_temperature_low()));
    this->hub_->request_write(&this->heating_setpoint_);
  }
  if (call.get_target_temperature_high().has_value()) {
    this->cooling_setpoint_.set_requested(this->clamp_x10_(*call.get_target_temperature_high()));
    this->hub_->request_write(&this->cooling_setpoint_);
  }
}

}  // namespace esphome::p1p2monitor
