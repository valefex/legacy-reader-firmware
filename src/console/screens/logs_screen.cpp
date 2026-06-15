#include "console/screens/logs_screen.h"

#include <sqlite3.h>
#include <time.h>

#include "hal/pn532_wrapper.h"
#include "storage/db.h"
#include "util/utils.h"

namespace asys::console {

namespace {

void FormatTime(time_t ts, char* buf, size_t buflen) {
  // 19 chars wide so both date format and the no-time placeholder line up.
  if (ts <= 0) { snprintf(buf, buflen, "no-time            "); return; }
  struct tm t;
  localtime_r(&ts, &t);
  strftime(buf, buflen, "%Y-%m-%d %H:%M:%S", &t);
}

}  // namespace

void LogsScreen::OnEnter(ConsoleIO& io, ConsoleContext& ctx) {
  io.Println("\n== Recent Access Logs (latest 20) ==");
  if (!ctx.db) {
    io.Println("  [ERR] DB unavailable");
    io.Println("\nPress Enter to return...");
    return;
  }

  const char* sql =
      "SELECT card_uid, card_type, result, event_time "
      "FROM device_log ORDER BY event_time DESC, log_id DESC LIMIT 20";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(ctx.db->raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    io.Println("  [ERR] Query prepare failed");
    io.Println("\nPress Enter to return...");
    return;
  }

  int rows = 0;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const uint8_t* uid_blob = (const uint8_t*)sqlite3_column_blob(stmt, 0);
    int uid_len = sqlite3_column_bytes(stmt, 0);
    int card_type = sqlite3_column_int(stmt, 1);
    int result = sqlite3_column_int(stmt, 2);
    int64_t ts = sqlite3_column_int64(stmt, 3);

    char time_buf[32];
    FormatTime((time_t)ts, time_buf, sizeof(time_buf));

    // 0xFF = manual door-release button (see AccessHandler::LogManualOpen).
    if (card_type == 0xFF) {
      io.Printf("  [%s] BUTTON open\n", time_buf);
    } else {
      const char* type_str = Pn532Wrapper::tagTypeToStr(static_cast<TagType>(card_type));
      const char* result_str = (result == 1) ? "GRANT" : "DENY";
      io.Printf("  [%s] UID=%s type=%s result=%s\n",
                time_buf,
                UidToHexString(uid_blob, (uint8_t)uid_len).c_str(),
                type_str,
                result_str);
    }
    rows++;
  }
  sqlite3_finalize(stmt);

  if (rows == 0) {
    io.Println("  (no log entries yet)");
  } else {
    io.Printf("\n  %d row%s\n", rows, rows == 1 ? "" : "s");
  }
  io.Println("\nPress Enter to return...");
}

ScreenAction LogsScreen::OnLine(ConsoleIO&, ConsoleContext&, const std::string&) {
  return ScreenAction::Pop();
}

}  // namespace asys::console
