#define LOG_TAG "LOGIN"

#include "console/screens/login_screen.h"

#include <Arduino.h>

#include "console/auth_password.h"
#include "console/screens/main_menu_screen.h"
#include "util/log.h"

namespace asys::console {

LoginScreen::LoginScreen(uint8_t max_fails, uint32_t lock_for_ms)
    : max_fails_(max_fails), lock_for_ms_(lock_for_ms) {}

void LoginScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Print("\nPassword: ");
}

ScreenAction LoginScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (max_fails_ == 0 || ctx.nvs == nullptr) {
    io.Println("[Console unavailable]");
    io.Print("\nPassword: ");
    return ScreenAction::Stay();
  }

  if (lock_until_ms_ && millis() < lock_until_ms_) {
    const uint32_t left = (lock_until_ms_ - millis()) / 1000UL;
    io.Printf("Too many attempts. Try again in %us.\n", static_cast<unsigned>(left));
    io.Print("Password: ");
    return ScreenAction::Stay();
  }
  // Lock expired — start a fresh attempt window so the user isn't locked out
  // again on a single typo.
  if (lock_until_ms_) {
    lock_until_ms_   = 0;
    failed_attempts_ = 0;
  }

  if (auth::VerifyPassword(*ctx.nvs, line)) {
    failed_attempts_ = 0;
    lock_until_ms_   = 0;
    LOGI("Serial auth OK");
    return ScreenAction::Replace(std::make_unique<MainMenuScreen>());
  }

  LOGW("Serial auth failed");
  io.Println("[ERR] Wrong password.");
  if (++failed_attempts_ >= max_fails_) {
    lock_until_ms_ = millis() + lock_for_ms_;
    io.Printf("Too many attempts. Wait %lu s.\n",
              static_cast<unsigned long>(lock_for_ms_ / 1000UL));
  }
  io.Print("Password: ");
  return ScreenAction::Stay();
}

}  // namespace asys::console
