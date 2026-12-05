#pragma once

#include "esphome/components/p1p2monitor/p1p2monitor.h"
#include "esphome/components/switch/switch.h"

namespace esphome::p1p2monitor {

// On/off control of one or more parameters (for example space operation, DHW, DHW boost).
// The state is the read-back from the bus, never the requested state.
class ParameterSwitch : public switch_::Switch, public ParameterControl {
 public:
  void set_hub(P1P2MonitorComponent *hub);

 protected:
  void write_state(bool state) override;

  P1P2MonitorComponent *hub_{nullptr};
};

}  // namespace esphome::p1p2monitor
