#pragma once

#ifdef ENABLE_DEV_MENU

#include "console/screen.h"

namespace asys::console {

class DevMenuScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
  ScreenAction OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) override;
  bool WantsExclusiveNfc() const override { return true; }

 private:
  bool waiting_for_card_ = false;
  bool dump_mode_        = false;
};

}  // namespace asys::console

#endif
