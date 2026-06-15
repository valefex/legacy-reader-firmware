#define LOG_TAG "WIFISETUP"

#include "console/screens/wifi_setup_screen.h"

#include <Arduino.h>

#include "storage/nvs_storage.h"
#include "util/log.h"

namespace asys::console {

void WifiSetupScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Print("\nNew SSID: ");
}

ScreenAction WifiSetupScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (phase_ == kSsid) {
    if (line.empty()) {
      io.Println("SSID must not be empty.");
      return ScreenAction::Pop();
    }
    ssid_  = line;
    phase_ = kPw;
    io.Print("Password (empty = open network): ");
    return ScreenAction::Stay();
  }

  if (ctx.nvs == nullptr) {
    io.Println("[ERR] Storage unavailable.");
    return ScreenAction::Pop();
  }
  ctx.nvs->PutString(nvs::NS_NETWORK, "ssid",     ssid_);
  ctx.nvs->PutString(nvs::NS_NETWORK, "password", line);
  LOGI("WiFi credentials updated, restarting");
  io.Println("WiFi credentials saved. Rebooting in 1s...");
  delay(1000);
  ESP.restart();
  return ScreenAction::Pop();  // unreachable
}

}  // namespace asys::console
