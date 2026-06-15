#pragma once

#include <stdint.h>

#include "console/screen.h"

namespace asys::console {

class EnrollCardScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
  ScreenAction OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) override;
  bool WantsExclusiveNfc() const override { return true; }

 private:
  uint32_t start_time_ = 0;
};

}  // namespace asys::console
