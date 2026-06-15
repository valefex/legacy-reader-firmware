#pragma once

#include "console/screen.h"

namespace asys::console {

class OtherMenuScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
};

}  // namespace asys::console
