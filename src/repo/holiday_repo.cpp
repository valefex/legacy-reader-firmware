#include "repo/holiday_repo.h"
#include "storage/db.h"
#include "util/log.h"
#include <sqlite3.h>

#undef LOG_TAG
#define LOG_TAG "HOLIDAY_REPO"

namespace asys {

bool HolidayRepo::Upsert(const HolidayRow& h) {
  const char* sql =
    "INSERT OR REPLACE INTO device_holidays"
    " (holiday_id, date_from_ts, date_until_ts, description)"
    " VALUES (?, ?, ?, ?)";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    LOGE("Upsert prepare: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  sqlite3_bind_int64(stmt, 1, h.holiday_id);
  sqlite3_bind_int64(stmt, 2, h.from_ts);
  sqlite3_bind_int64(stmt, 3, h.until_ts);
  if (!h.description.empty())
    sqlite3_bind_text(stmt, 4, h.description.c_str(), -1, SQLITE_STATIC);
  else
    sqlite3_bind_null(stmt, 4);

  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool HolidayRepo::Remove(int64_t holiday_id) {
  const char* sql = "DELETE FROM device_holidays WHERE holiday_id = ?";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
  sqlite3_bind_int64(stmt, 1, holiday_id);
  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool HolidayRepo::DeleteAll() {
  const char* sql = "DELETE FROM device_holidays";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

bool HolidayRepo::IsHoliday(int64_t ts) {
  const char* sql =
    "SELECT 1 FROM device_holidays"
    " WHERE date_from_ts <= ? AND date_until_ts >= ? LIMIT 1";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
  sqlite3_bind_int64(stmt, 1, ts);
  sqlite3_bind_int64(stmt, 2, ts);
  bool result = (sqlite3_step(stmt) == SQLITE_ROW);
  sqlite3_finalize(stmt);
  return result;
}

std::vector<HolidayRow> HolidayRepo::ListRange(int64_t from_ts, int64_t until_ts) {
  const char* sql =
    "SELECT holiday_id, date_from_ts, date_until_ts, description"
    " FROM device_holidays"
    " WHERE date_from_ts <= ? AND date_until_ts >= ?";

  std::vector<HolidayRow> rows;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return rows;
  sqlite3_bind_int64(stmt, 1, until_ts);
  sqlite3_bind_int64(stmt, 2, from_ts);

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    HolidayRow r;
    r.holiday_id  = sqlite3_column_int64(stmt, 0);
    r.from_ts     = sqlite3_column_int64(stmt, 1);
    r.until_ts    = sqlite3_column_int64(stmt, 2);
    const char* d = (const char*)sqlite3_column_text(stmt, 3);
    if (d) r.description = d;
    rows.push_back(r);
  }
  sqlite3_finalize(stmt);
  return rows;
}

}  // namespace asys
