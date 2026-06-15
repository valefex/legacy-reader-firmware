#undef LOG_TAG
#define LOG_TAG "ACCESS"
#include "services/access_handler.h"
#include "repo/card_repo.h"
#include "repo/permission_repo.h"
#include "repo/holiday_repo.h"
#include "storage/db.h"
#include "util/log.h"

void AccessHandler::OnCardPresent(const TagInfo& info) {
  // 1. Signature must have passed (rejects magic cards with spoofed UIDs)
  if (!info.sig_verified) {
    LOGW("Access denied: signature verification failed");
    io_.StartLedFlash(LedColor::RED, 100, 80, 3);
    LogEvent_(info, false);
    return;
  }

  // 2. Check if card exists in database
  if (!card_repo_.Exists(info.uid, info.uid_len)) {
    LOGW("Access denied: Card not registered");
    io_.StartLedFlash(LedColor::RED, 140, 120, 2);
    LogEvent_(info, false);
    return;
  }

  // 2. Check permission with real Unix timestamp (0 if NTP not yet synced)
  uint32_t now = clock_.IsSynced() ? (uint32_t)clock_.GetUnixTime() : 0;
  bool is_holiday = (now > 0) && holiday_repo_.IsHoliday((int64_t)now);

  if (!perm_repo_.HasAccess(info.uid, info.uid_len, now, is_holiday)) {
    LOGW("Access denied: No valid permission");
    io_.StartLedFlash(LedColor::RED, 140, 120, 2);
    LogEvent_(info, false);
    return;
  }

  // 3. Grant access
  LOGI("Access granted");
  io_.StartLedFlash(LedColor::GREEN, 200, 80, 1);
  io_.StartRelayPulseOpen(1500);
  LogEvent_(info, true);
}


void AccessHandler::OnCardRemoved() {
  LOGV("Card removed");
}

void AccessHandler::LogManualOpen() {
  // Door-release button: green confirmation flash + log row with the
  // 0xFF "manual" sentinel for card_type. card_uid stays an empty BLOB
  // (NOT NULL constraint allows zero-length blobs).
  LOGI("Manual open (button)");
  io_.StartLedFlash(LedColor::GREEN, 200, 80, 1);

  if (!db_) return;
  uint32_t ts = clock_.IsSynced() ? (uint32_t)clock_.GetUnixTime() : 0;

  const char* sql =
    "INSERT INTO device_log (card_uid, card_type, result, event_time, synced)"
    " VALUES (?, ?, ?, ?, 0)";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_->raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return;
  sqlite3_bind_blob(stmt, 1, "", 0, SQLITE_STATIC);
  sqlite3_bind_int (stmt, 2, 0xFF);
  sqlite3_bind_int (stmt, 3, 1);
  sqlite3_bind_int (stmt, 4, (int)ts);
  sqlite3_step(stmt);
  sqlite3_finalize(stmt);
}

void AccessHandler::LogEvent_(const TagInfo& info, bool granted) {
  if (!db_) return;
  uint32_t ts = clock_.IsSynced() ? (uint32_t)clock_.GetUnixTime() : 0;
  int card_type = static_cast<int>(info.type);

  const char* sql =
    "INSERT INTO device_log (card_uid, card_type, result, event_time, synced)"
    " VALUES (?, ?, ?, ?, 0)";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_->raw(), sql, -1, &stmt, nullptr) != SQLITE_OK) return;
  sqlite3_bind_blob(stmt, 1, info.uid, (int)info.uid_len, SQLITE_STATIC);
  sqlite3_bind_int (stmt, 2, card_type);
  sqlite3_bind_int (stmt, 3, granted ? 1 : 0);
  sqlite3_bind_int (stmt, 4, (int)ts);
  sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  LOGV("Log: %s ts=%lu", granted ? "GRANT" : "DENY", (unsigned long)ts);
}
