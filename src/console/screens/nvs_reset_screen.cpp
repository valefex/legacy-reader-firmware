#define LOG_TAG "NVSRST"

#include "console/screens/nvs_reset_screen.h"

#include <Arduino.h>
#include <nvs_flash.h>

#include "util/log.h"

namespace asys::console {

void NvsResetScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Print("\nErase ALL data (incl. WiFi + console) and reboot?\n"
           "Type 'yes' to confirm: ");
}

ScreenAction NvsResetScreen::OnLine(ConsoleIO& io, ConsoleContext&, const std::string& line) {
  if (line != "yes") {
    io.Println("Cancelled.");
    return ScreenAction::Pop();
  }

  LOGI("NVS reset: full erase");
  io.Println("Erasing NVS partition...");
  nvs_flash_erase();
  io.Println("Rebooting in 1s...");
  delay(1000);
  ESP.restart();
  return ScreenAction::Pop();  // unreachable
}

}  // namespace asys::console
