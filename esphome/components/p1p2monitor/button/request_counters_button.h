#pragma once

#include "esphome/components/button/button.h"
#include "esphome/components/p1p2monitor/p1p2monitor.h"

namespace esphome::p1p2monitor {

// Sends C3: one counter request cycle. The ATmega refuses it while C2 is active (C2 already requests them).
// C1 is not used, because C1 also stops an active C2.
class RequestCountersButton : public button::Button, public Parented<P1P2MonitorComponent> {
 protected:
  void press_action() override { this->parent_->send_command("C3"); }
};

}  // namespace esphome::p1p2monitor
