#include "repo/permission_repo.h"
#include "storage/db.h"
#include "util/log.h"
#include <sqlite3.h>
#include <time.h>

#undef LOG_TAG
#define LOG_TAG "PERM_REPO"

namespace asys {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Bind an int field: -1 → NULL, otherwise bind the integer value.
static void BindIntOrNull(sqlite3_stmt* s, int idx, int val) {
  if (val < 0) sqlite3_bind_null(s, idx);
  else         sqlite3_bind_int(s, idx, val);
}

static void BindInt64OrNull(sqlite3_stmt* s, int idx, int64_t val) {
  if (val < 0) sqlite3_bind_null(s, idx);
  else         sqlite3_bind_int64(s, idx, val);
}

// ---------------------------------------------------------------------------
// CreateDefaultPermission
// ---------------------------------------------------------------------------

bool PermissionRepo::CreateDefaultPermission(const uint8_t* uid, size_t len) {
  const char* sql =
    "INSERT INTO device_permissions"
    " (card_uid, weekday_start, weekday_end, daily_start_min, daily_end_min,"
    "  apply_in_holiday, expires_ts, updated_at_ts)"
    " VALUES (?, NULL, NULL, NULL, NULL, NULL, NULL, ?)";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    LOGE("CreateDefault prepare: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }
  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);
  sqlite3_bind_int64(stmt, 2, static_cast<int64_t>(millis() / 1000));
  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

// ---------------------------------------------------------------------------
// InsertPermission
// ---------------------------------------------------------------------------

bool PermissionRepo::InsertPermission(const uint8_t* uid, size_t len,
                                      const PermissionRow& row) {
  const char* sql =
    "INSERT OR IGNORE INTO device_permissions"
    " (card_uid, weekday_start, weekday_end, daily_start_min, daily_end_min,"
    "  apply_in_holiday, expires_ts, updated_at_ts)"
    " VALUES (?, ?, ?, ?, ?, ?, ?, ?)";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    LOGE("InsertPermission prepare: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);
  BindIntOrNull  (stmt, 2, row.weekday_start);
  BindIntOrNull  (stmt, 3, row.weekday_end);
  BindIntOrNull  (stmt, 4, row.daily_start_min);
  BindIntOrNull  (stmt, 5, row.daily_end_min);
  BindIntOrNull  (stmt, 6, row.apply_in_holiday);
  BindInt64OrNull(stmt, 7, row.expires_ts);
  sqlite3_bind_int64(stmt, 8, static_cast<int64_t>(millis() / 1000));

  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

// ---------------------------------------------------------------------------
// DeleteAll
// ---------------------------------------------------------------------------

bool PermissionRepo::DeleteAll() {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), "DELETE FROM device_permissions",
                         -1, &stmt, nullptr) != SQLITE_OK) return false;
  int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  return rc == SQLITE_DONE;
}

// ---------------------------------------------------------------------------
// CheckAccess
// ---------------------------------------------------------------------------

AccessResult PermissionRepo::CheckAccess(const uint8_t* uid, size_t len,
                                         uint32_t timestamp, bool is_holiday) {
  // Derive weekday + day-minute from timestamp once (if needed)
  int weekday = -1;
  int day_min = -1;
  if (timestamp > 0) {
    time_t ts = (time_t)timestamp;
    struct tm t;
    localtime_r(&ts, &t);
    weekday = t.tm_wday;                  // 0=Sun … 6=Sat
    day_min = t.tm_hour * 60 + t.tm_min;  // 0–1439
  }

  const char* sql =
    "SELECT weekday_start, weekday_end, daily_start_min, daily_end_min,"
    "       apply_in_holiday, expires_ts"
    " FROM device_permissions"
    " WHERE card_uid = ?";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    LOGE("CheckAccess prepare: %s", sqlite3_errmsg(db_.raw()));
    return AccessResult::kDeniedNoPermission;
  }
  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);

  bool found_row = false;
  AccessResult last_denial = AccessResult::kDeniedNoPermission;

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    found_row = true;

    // --- expires_ts ---
    if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) {
      int64_t exp = sqlite3_column_int64(stmt, 5);
      if ((int64_t)timestamp > exp) { last_denial = AccessResult::kDeniedExpired; continue; }
    }

    // --- weekday ---
    bool weekday_null = (sqlite3_column_type(stmt, 0) == SQLITE_NULL);
    if (!weekday_null) {
      if (timestamp == 0) {
        LOGW("time-restricted rule, NTP not synced – deny");
        last_denial = AccessResult::kDeniedNtpNotSynced;
        continue;
      }
      int ws = sqlite3_column_int(stmt, 0);
      int we = sqlite3_column_int(stmt, 1);
      if (weekday < ws || weekday > we) { last_denial = AccessResult::kDeniedTime; continue; }
    }

    // --- daily time window ---
    bool time_null = (sqlite3_column_type(stmt, 2) == SQLITE_NULL);
    if (!time_null) {
      if (timestamp == 0) { last_denial = AccessResult::kDeniedNtpNotSynced; continue; }
      int ds = sqlite3_column_int(stmt, 2);
      int de = sqlite3_column_int(stmt, 3);
      if (day_min < ds || day_min > de) { last_denial = AccessResult::kDeniedTime; continue; }
    }

    // --- apply_in_holiday ---
    if (sqlite3_column_type(stmt, 4) != SQLITE_NULL) {
      int apply = sqlite3_column_int(stmt, 4);
      if (apply == 0 && is_holiday)  { last_denial = AccessResult::kDeniedHoliday; continue; }
      if (apply == 1 && !is_holiday) { last_denial = AccessResult::kDeniedHoliday; continue; }
    }

    // All constraints of this row satisfied → grant
    sqlite3_finalize(stmt);
    return AccessResult::kGranted;
  }

  sqlite3_finalize(stmt);
  return found_row ? last_denial : AccessResult::kDeniedNoPermission;
}

// ---------------------------------------------------------------------------
// HasAccess
// ---------------------------------------------------------------------------

bool PermissionRepo::HasAccess(const uint8_t* uid, size_t len,
                                uint32_t timestamp, bool is_holiday) {
  return CheckAccess(uid, len, timestamp, is_holiday) == AccessResult::kGranted;
}

} // namespace asys
