#pragma once

#include "esphome/components/p1p2monitor/p1p2monitor.h"
#include "esphome/components/switch/switch.h"

namespace esphome::p1p2monitor {

// ON sends C2: the ATmega requests the energy counters each minute (kept in its EEPROM). OFF sends C0.
// The state comes from the ATmega status packet (00 00 0F byte 12), so a refused C2 shows as OFF.
class CounterRequestsSwitch : public switch_::Switch {
 public:
  void set_hub(P1P2MonitorComponent *hub);

 protected:
  void write_state(bool state) override;

  P1P2MonitorComponent *hub_{nullptr};
};

}  // namespace esphome::p1p2monitor
