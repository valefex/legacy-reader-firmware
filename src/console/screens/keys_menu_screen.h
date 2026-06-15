#pragma once

#include "console/screen.h"

namespace asys::console {

class KeysMenuScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;

 private:
  enum class Phase { kMenu, kWaitHex, kWaitConfirm, kWaitSignHex };
  Phase phase_ = Phase::kMenu;
  uint8_t pending_key_ = 0;
};

}  // namespace asys::console
