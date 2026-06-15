#pragma once

#include <vector>

#include "console/screen.h"
#include "repo/card_repo.h"

namespace asys::console {

class ManageCardsScreen : public Screen {
 public:
  void OnEnter(ConsoleIO& io, ConsoleContext& ctx) override;
  ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) override;

 private:
  void RenderList_(ConsoleIO& io);
  std::vector<CardListEntry> cards_;
};

}  // namespace asys::console
