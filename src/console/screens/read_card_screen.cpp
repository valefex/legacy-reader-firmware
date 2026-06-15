#include "console/screens/read_card_screen.h"

#include <Arduino.h>

#include "hal/pn532_wrapper.h"
#include "repo/card_repo.h"
#include "util/utils.h"

namespace asys::console {

void ReadCardScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Println("\n== Read Card ==");
  io.Println("Present a card to see its UID and type.");
  io.Println("(Press 'b' to cancel)");
  start_time_ = millis();
}

ScreenAction ReadCardScreen::OnLine(ConsoleIO& io, ConsoleContext&, const std::string& line) {
  if (line == "b" || line == "B") {
    io.Println("Cancelled.");
    return ScreenAction::Pop();
  }
  if (millis() - start_time_ > kCardWaitTimeoutMs) {
    io.Println("Timeout - no card detected.");
    return ScreenAction::Pop();
  }
  return ScreenAction::Stay();
}

ScreenAction ReadCardScreen::OnCard(ConsoleIO& io, ConsoleContext& ctx, const TagInfo& info) {
  io.Println();
  io.Println("Card detected:");
  io.Printf("  UID:  %s\n", UidToHexString(info.uid, info.uid_len).c_str());
  io.Printf("  Type: %s\n", Pn532Wrapper::tagTypeToStr(info.type));
  if (IsSupportedCardType(info.type)) {
    const bool exists = ctx.card_repo && ctx.card_repo->Exists(info.uid, info.uid_len);
    io.Printf("  DB:   %s\n", exists ? "known" : "unknown");
  }
  io.Println("\nPresent another card or press 'b' to cancel.");
  start_time_ = millis();
  return ScreenAction::Stay();
}

}  // namespace asys::console
