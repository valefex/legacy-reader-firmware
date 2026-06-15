#include "console/screens/manage_cards_screen.h"

#include <stdlib.h>

#include "util/utils.h"

namespace asys::console {

void ManageCardsScreen::OnEnter(ConsoleIO& io, ConsoleContext& ctx) {
  if (!ctx.card_repo) {
    io.Println("[ERR] No card repository available");
    return;
  }
  cards_ = ctx.card_repo->GetAllMinimal();
  RenderList_(io);
}

void ManageCardsScreen::RenderList_(ConsoleIO& io) {
  io.Printf("\n== Manage Cards (%d total) ==\n\n", static_cast<int>(cards_.size()));

  if (cards_.empty()) {
    io.Println("No cards in database.");
    io.Println("\nb) Back");
    io.Print("> ");
    return;
  }

  io.Println(" #  UID             Type");
  io.Println("-----------------------------------");
  for (size_t i = 0; i < cards_.size(); ++i) {
    const auto& card = cards_[i];
    const std::string uid_str = UidToHexString(card.uid.data(), card.uid.size());
    io.Printf("%2d  %-15s %s\n", static_cast<int>(i + 1), uid_str.c_str(), CardTypeToString(card.type));
  }
  io.Printf("\nEnter number to delete (1-%d)\n", static_cast<int>(cards_.size()));
  io.Println("b) Back");
  io.Print("> ");
}

ScreenAction ManageCardsScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (line == "b" || line == "B") {
    cards_.clear();
    return ScreenAction::Pop();
  }

  const int num = atoi(line.c_str());
  if (num < 1 || num > static_cast<int>(cards_.size())) {
    io.Println("Invalid number.");
    io.Print("> ");
    return ScreenAction::Stay();
  }

  const auto& card = cards_[num - 1];
  const std::string uid_str = UidToHexString(card.uid.data(), card.uid.size());

  if (!ctx.card_repo || !ctx.card_repo->Remove(card.uid.data(), card.uid.size())) {
    io.Println("[ERR] Database error - failed to delete card");
    io.Print("> ");
    return ScreenAction::Stay();
  }

  io.Printf("[OK] Card %s deleted\n", uid_str.c_str());
  io.Println("  (Permissions deleted automatically via CASCADE)");

  cards_ = ctx.card_repo ? ctx.card_repo->GetAllMinimal() : std::vector<CardListEntry>{};
  RenderList_(io);
  return ScreenAction::Stay();
}

}  // namespace asys::console
