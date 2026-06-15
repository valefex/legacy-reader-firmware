#include "console/screens/main_menu_screen.h"

#include "console/screens/enroll_card_screen.h"
#include "console/screens/login_screen.h"
#include "console/screens/manage_cards_screen.h"
#include "console/screens/other_menu_screen.h"
#include "console/screens/read_card_screen.h"
#include "console/screens/remove_card_screen.h"
#ifdef ENABLE_DEV_MENU
#include "console/screens/dev_menu_screen.h"
#endif

namespace asys::console {

namespace {

void RenderMenu(ConsoleIO& io) {
  io.Print(
      "\n== Console Menu ==\n"
      "1) Read Card\n"
      "2) Enroll Card\n"
      "3) Manage Cards\n"
      "4) Remove Card\n"
      "5) Other\n"
#ifdef ENABLE_DEV_MENU
      "6) Dev\n"
#endif
      "q) Logout\n"
      "> ");
}

}  // namespace

void MainMenuScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  RenderMenu(io);
}

ScreenAction MainMenuScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (line.empty()) { io.Print("> "); return ScreenAction::Stay(); }

  switch (line[0]) {
    case '1': return ScreenAction::Push(std::make_unique<ReadCardScreen>());
    case '2': return ScreenAction::Push(std::make_unique<EnrollCardScreen>());
    case '3': return ScreenAction::Push(std::make_unique<ManageCardsScreen>());
    case '4': return ScreenAction::Push(std::make_unique<RemoveCardScreen>());
    case '5': return ScreenAction::Push(std::make_unique<OtherMenuScreen>());
#ifdef ENABLE_DEV_MENU
    case '6': return ScreenAction::Push(std::make_unique<DevMenuScreen>());
#endif
    case 'q': case 'Q':
      io.Println("Logging out.");
      return ScreenAction::Replace(std::make_unique<LoginScreen>(ctx.max_fails, ctx.lock_for_ms));
    default:
#ifdef ENABLE_DEV_MENU
      io.Println("Unknown selection. Choose 1-6 or q.");
#else
      io.Println("Unknown selection. Choose 1-5 or q.");
#endif
      io.Print("> ");
      return ScreenAction::Stay();
  }
}

}  // namespace asys::console
