#include "console/screens/change_password_screen.h"

#include "console/auth_password.h"

namespace asys::console {

void ChangePasswordScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Print("\nNew password: ");
}

ScreenAction ChangePasswordScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (phase_ == kFirst) {
    if (line.empty()) {
      io.Println("Password must not be empty.");
      return ScreenAction::Pop();
    }
    first_  = line;
    phase_  = kSecond;
    io.Print("Repeat new password: ");
    return ScreenAction::Stay();
  }

  if (line != first_) {
    io.Println("Passwords do not match.");
    return ScreenAction::Pop();
  }
  if (ctx.nvs == nullptr) {
    io.Println("[ERR] Storage unavailable.");
    return ScreenAction::Pop();
  }
  if (!auth::SetPassword(*ctx.nvs, first_)) {
    io.Println("[ERR] Failed to save password.");
    return ScreenAction::Pop();
  }
  io.Println("Password updated.");
  return ScreenAction::Pop();
}

}  // namespace asys::console
