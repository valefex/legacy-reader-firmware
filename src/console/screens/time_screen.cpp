#include "console/screens/time_screen.h"

#include <time.h>

#include "services/clock.h"

namespace asys::console {

namespace {

void FormatTime(time_t ts, char* buf, size_t buflen) {
  if (ts <= 0) { snprintf(buf, buflen, "[no-time]"); return; }
  struct tm t;
  localtime_r(&ts, &t);
  strftime(buf, buflen, "%Y-%m-%d %H:%M:%S", &t);
}

const char* StatusFor(const asys::Clock* clock) {
  if (!clock) return "no-clock";
  if (clock->IsManuallySet()) return "manually set";
  if (clock->IsSynced())      return "NTP synced";
  return "unsynced";
}

}  // namespace

void TimeScreen::RenderDisplay_(ConsoleIO& io, ConsoleContext& ctx) {
  io.Println("\n== Time ==");
  if (!ctx.clock) {
    io.Println("  [ERR] Clock unavailable");
    io.Println("(b=back)");
    return;
  }
  time_t now = ctx.clock->GetUnixTime();
  char buf[32];
  FormatTime(now, buf, sizeof(buf));
  io.Printf("  Local:   %s\n", buf);
  io.Printf("  Unix:    %ld\n", (long)now);
  io.Printf("  Status:  %s\n", StatusFor(ctx.clock));
  io.Println("\n(s=set, b=back)");
  io.Print("> ");
}

void TimeScreen::OnEnter(ConsoleIO& io, ConsoleContext& ctx) {
  phase_ = Phase::kDisplay;
  RenderDisplay_(io, ctx);
}

ScreenAction TimeScreen::OnLine(ConsoleIO& io, ConsoleContext& ctx, const std::string& line) {
  if (phase_ == Phase::kDisplay) {
    if (line.empty()) { io.Print("> "); return ScreenAction::Stay(); }
    if (line == "b" || line == "B") return ScreenAction::Pop();
    if (line == "s" || line == "S") {
      phase_ = Phase::kAwaitInput;
      io.Print("Enter time as YYYY-MM-DD HH:MM:SS:\n> ");
      return ScreenAction::Stay();
    }
    io.Println("Unknown selection.");
    io.Print("> ");
    return ScreenAction::Stay();
  }

  // kAwaitInput
  if (line == "b" || line == "B") {
    phase_ = Phase::kDisplay;
    RenderDisplay_(io, ctx);
    return ScreenAction::Stay();
  }

  int y, mo, d, h, mi, s;
  if (sscanf(line.c_str(), "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) {
    io.Println("[ERR] Format: YYYY-MM-DD HH:MM:SS (or 'b' to cancel)");
    io.Print("> ");
    return ScreenAction::Stay();
  }
  struct tm t = {};
  t.tm_year = y - 1900;
  t.tm_mon  = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min  = mi;
  t.tm_sec  = s;
  t.tm_isdst = -1;  // let mktime figure out DST
  time_t ts = mktime(&t);
  if (ts <= 0) {
    io.Println("[ERR] Invalid date/time");
    io.Print("> ");
    return ScreenAction::Stay();
  }
  if (!ctx.clock || !ctx.clock->SetUnixTime(ts)) {
    io.Println("[ERR] Clock set failed");
    io.Print("> ");
    return ScreenAction::Stay();
  }
  io.Println("[OK] Time set.");
  phase_ = Phase::kDisplay;
  RenderDisplay_(io, ctx);
  return ScreenAction::Stay();
}

}  // namespace asys::console
