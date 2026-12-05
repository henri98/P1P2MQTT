#pragma once

#include "esphome/components/p1p2monitor/p1p2monitor.h"
#include "esphome/components/select/select.h"

namespace esphome::p1p2monitor {

// Control of a parameter with a list of values. Option n has the parameter value n.
// The state is the read-back from the bus, never the requested option.
class ParameterSelect : public select::Select, public ParameterControl {
 public:
  void set_hub(P1P2MonitorComponent *hub);

 protected:
  void control(size_t index) override;

  P1P2MonitorComponent *hub_{nullptr};
};

}  // namespace esphome::p1p2monitor
