#pragma once

#include "console/screen.h"

namespace asys::console {

// Read-only viewer over the device_log table. Shows the most recent 20
// access events (timestamp, UID, card type, GRANT/DENY). Single-shot:
// any input returns to the previous menu.
class LogsScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
};

}  // namespace asys::console
