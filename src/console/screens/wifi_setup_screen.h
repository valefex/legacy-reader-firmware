#pragma once

#include <string>

#include "console/screen.h"

namespace asys::console {

class WifiSetupScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;
  bool MasksInput() const override { return phase_ == kPw; }

 private:
  enum Phase { kSsid, kPw } phase_ = kSsid;
  std::string ssid_;
};

}  // namespace asys::console
