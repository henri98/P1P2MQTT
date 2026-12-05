#pragma once

#include "esphome/components/button/button.h"
#include "esphome/components/p1p2monitor/p1p2monitor.h"

namespace esphome::p1p2monitor {

// Sends one fixed P1P2Monitor command (for example "E35003601" = force defrost). No read-back.
class CommandButton : public button::Button, public Parented<P1P2MonitorComponent> {
 public:
  void set_command(const char *command) { this->command_ = command; }

 protected:
  void press_action() override { this->parent_->send_command(this->command_); }

  const char *command_{""};
};

}  // namespace esphome::p1p2monitor
