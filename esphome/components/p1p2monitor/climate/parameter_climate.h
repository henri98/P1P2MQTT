#pragma once

#include "esphome/components/climate/climate.h"
#include "esphome/components/p1p2monitor/p1p2monitor.h"
#include "esphome/components/sensor/sensor.h"

namespace esphome::p1p2monitor {

// Common part of the thermostats: hub, current temperature sensor and default range.
// The state is the read-back from the bus, never the requested value.
class HubClimate : public climate::Climate {
 public:
  void set_hub(P1P2MonitorComponent *hub);
  // Optional sensor for the current temperature, for example the DHW tank temperature.
  void set_current_temperature_sensor(sensor::Sensor *sensor);
  void set_default_range(float min_temperature, float max_temperature, float step) {
    this->min_temperature_ = min_temperature;
    this->max_temperature_ = max_temperature;
    this->step_ = step;
  }

 protected:
  // Handle a valid packet. Returns true if the state changed.
  virtual bool handle_packet_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) = 0;
  climate::ClimateTraits base_traits_() const;
  int clamp_x10_(float temperature) const;

  P1P2MonitorComponent *hub_{nullptr};
  sensor::Sensor *current_temperature_sensor_{nullptr};
  float min_temperature_{0};
  float max_temperature_{0};
  float step_{1};
};

// Thermostat made of parameter controls (the same as the stock P1P2MQTT DHW climate entity):
//   - mode: off/heat, value 0 or 1 (DHW on/off),
//   - target: a 16-bit temperature parameter (type 36, value x 10), for example the DHW setpoint, and
//   - optional boost: presets NONE / BOOST, value 0 or 1 (DHW boost).
class ParameterClimate : public HubClimate {
 public:
  // The Python code sets the parameters and status positions of the controls.
  ParameterControl &mode_control() { return this->mode_; }
  ParameterControl &target_control() { return this->target_; }
  void enable_boost() { this->has_boost_ = true; }
  ParameterControl &boost_control() { return this->boost_; }

 protected:
  bool handle_packet_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) override;
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;

  ParameterControl mode_;
  ParameterControl target_;
  ParameterControl boost_;
  bool has_boost_{false};
};

// Room thermostat with modes OFF / HEAT / COOL / HEAT_COOL (auto) and two targets:
//   - on/off: space operation on/off, for heating and cooling (0 = OFF),
//   - operation mode: 0 heating, 1 cooling, 2 auto (sets HEAT, COOL or HEAT_COOL when space operation is on),
//   - low target: room heating setpoint, high target: room cooling setpoint.
class RoomClimate : public HubClimate {
 public:
  ParameterControl &on_control() { return this->on_; }
  ParameterControl &operation_mode_control() { return this->operation_mode_; }
  ParameterControl &heating_setpoint_control() { return this->heating_setpoint_; }
  ParameterControl &cooling_setpoint_control() { return this->cooling_setpoint_; }

 protected:
  bool handle_packet_(uint8_t src, uint8_t dst, uint8_t type, const uint8_t *payload, size_t len) override;
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;
  climate::ClimateMode read_mode_() const;

  ParameterControl on_;
  ParameterControl operation_mode_;
  ParameterControl heating_setpoint_;
  ParameterControl cooling_setpoint_;
};

}  // namespace esphome::p1p2monitor
