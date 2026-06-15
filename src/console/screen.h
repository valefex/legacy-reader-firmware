#pragma once

#include <memory>
#include <string>

#include "console/console_context.h"
#include "console/console_io.h"

struct TagInfo;  // from lib/PN532

namespace asys::console {

class Screen;

struct ScreenAction {
  enum Kind { kStay, kPush, kPop, kPopToRoot, kReplace };
  Kind kind = kStay;
  std::unique_ptr<Screen> next;  // populated for kPush / kReplace

  static ScreenAction Stay()      { return {}; }
  static ScreenAction Pop()       { ScreenAction a; a.kind = kPop;       return a; }
  static ScreenAction PopToRoot() { ScreenAction a; a.kind = kPopToRoot; return a; }
  static ScreenAction Push(std::unique_ptr<Screen> s) {
    ScreenAction a; a.kind = kPush;    a.next = std::move(s); return a;
  }
  static ScreenAction Replace(std::unique_ptr<Screen> s) {
    ScreenAction a; a.kind = kReplace; a.next = std::move(s); return a;
  }
};

class Screen {
 public:
  virtual ~Screen() = default;

  virtual void OnEnter(ConsoleIO& io, ConsoleContext& ctx) {}

  virtual ScreenAction OnLine(ConsoleIO& io, ConsoleContext& ctx,
                              const std::string& line) = 0;

  virtual ScreenAction OnCard(ConsoleIO& io, ConsoleContext& ctx,
                              const TagInfo& info) {
    return ScreenAction::Stay();
  }

  virtual bool WantsExclusiveNfc() const { return false; }

  virtual bool MasksInput() const { return false; }

  virtual bool ConsumeStrayNewlineOnEnter() const { return false; }
};

}  // namespace asys::console
