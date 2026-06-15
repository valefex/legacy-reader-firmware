#include "console/screens/other_menu_screen.h"

#include "console/screens/change_password_screen.h"
#include "console/screens/info_screen.h"
#include "console/screens/keys_menu_screen.h"
#include "console/screens/logs_screen.h"
#include "console/screens/nvs_reset_screen.h"
#include "console/screens/stats_screen.h"
#include "console/screens/time_screen.h"
#include "console/screens/wifi_setup_screen.h"

namespace asys::console {

namespace {

void RenderMenu(ConsoleIO& io) {
  io.Print(
      "\n== Other ==\n"
      "1) Change password\n"
      "2) Stats\n"
      "3) Info\n"
      "4) Factory Reset\n"
      "5) WiFi setup\n"
      "6) Keys\n"
      "7) Time\n"
      "8) Logs\n"
      "b) Back\n"
      "> ");
}

}  // namespace

void OtherMenuScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  RenderMenu(io);
}

ScreenAction OtherMenuScreen::OnLine(ConsoleIO& io, ConsoleContext&, const std::string& line) {
  if (line.empty()) { io.Print("> "); return ScreenAction::Stay(); }

  switch (line[0]) {
    case '1': return ScreenAction::Push(std::make_unique<ChangePasswordScreen>());
    case '2': return ScreenAction::Push(std::make_unique<StatsScreen>());
    case '3': return ScreenAction::Push(std::make_unique<InfoScreen>());
    case '4': return ScreenAction::Push(std::make_unique<NvsResetScreen>());
    case '5': return ScreenAction::Push(std::make_unique<WifiSetupScreen>());
    case '6': return ScreenAction::Push(std::make_unique<KeysMenuScreen>());
    case '7': return ScreenAction::Push(std::make_unique<TimeScreen>());
    case '8': return ScreenAction::Push(std::make_unique<LogsScreen>());
    case 'b': case 'B': return ScreenAction::Pop();
    default:
      io.Println("Unknown selection. Choose 1-8 or b.");
      io.Print("> ");
      return ScreenAction::Stay();
  }
}

}  // namespace asys::console
