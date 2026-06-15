#pragma once

#include <stdint.h>

#include "console/screen.h"

namespace asys::console {

class LoginScreen : public Screen {
 public:
  LoginScreen(uint8_t max_fails, uint32_t lock_for_ms);

  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;

  bool MasksInput() const override                 { return true; }
  bool ConsumeStrayNewlineOnEnter() const override { return true; }

 private:
  const uint8_t  max_fails_;
  const uint32_t lock_for_ms_;
  uint8_t  failed_attempts_ = 0;
  uint32_t lock_until_ms_   = 0;
};

}  // namespace asys::console
