#pragma once

#include "console/screen.h"

namespace asys::console {

// Display + manually-set the system clock. Useful when running offline
// (no WiFi / no NTP) so log timestamps are meaningful.
class TimeScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;

 private:
  enum class Phase { kDisplay, kAwaitInput };
  Phase phase_ = Phase::kDisplay;

  void RenderDisplay_(ConsoleIO& io, ConsoleContext& ctx);
};

}  // namespace asys::console
