#pragma once

#include "esphome/components/number/number.h"
#include "esphome/components/p1p2monitor/p1p2monitor.h"

namespace esphome::p1p2monitor {

// Control of a 16-bit temperature parameter (type 36, value x 10), for example an LWT setpoint or deviation.
// The state is the read-back from the bus, never the requested value.
class ParameterNumber : public number::Number, public ParameterControl {
 public:
  void set_hub(P1P2MonitorComponent *hub);

 protected:
  void control(float value) override;

  P1P2MonitorComponent *hub_{nullptr};
};

}  // namespace esphome::p1p2monitor
