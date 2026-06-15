#pragma once

#include <string>

#include "console/screen.h"

namespace asys::console {

class ChangePasswordScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
  bool MasksInput() const override { return true; }

 private:
  enum Phase { kFirst, kSecond } phase_ = kFirst;
  std::string first_;
};

}  // namespace asys::console
