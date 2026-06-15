#include "repo/card_repo.h"
#include "storage/db.h"
#include "util/log.h"
#include <sqlite3.h>

#undef LOG_TAG
#define LOG_TAG "CARD_REPO"

namespace asys {

bool CardRepo::Upsert(const CardRow& c) {
  const char* sql =
    "INSERT OR REPLACE INTO device_cards"
    " (card_uid, card_type, format_ver, key_a_enc, key_b_enc, card_hash)"
    " VALUES (?, ?, ?, ?, ?, ?)";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  // Bind parameters
  sqlite3_bind_blob(stmt, 1, c.uid.data(), static_cast<int>(c.uid.size()), SQLITE_STATIC);
  sqlite3_bind_int(stmt, 2, static_cast<int>(c.type));
  sqlite3_bind_int(stmt, 3, static_cast<int>(c.format_ver));

  if (c.key_a_enc.empty()) {
    sqlite3_bind_null(stmt, 4);
  } else {
    sqlite3_bind_blob(stmt, 4, c.key_a_enc.data(), static_cast<int>(c.key_a_enc.size()), SQLITE_STATIC);
  }

  if (c.key_b_enc.empty()) {
    sqlite3_bind_null(stmt, 5);
  } else {
    sqlite3_bind_blob(stmt, 5, c.key_b_enc.data(), static_cast<int>(c.key_b_enc.size()), SQLITE_STATIC);
  }

  if (c.card_hash.empty()) {
    sqlite3_bind_null(stmt, 6);
  } else {
    sqlite3_bind_blob(stmt, 6, c.card_hash.data(), static_cast<int>(c.card_hash.size()), SQLITE_STATIC);
  }

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    LOGE("step failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  return true;
}

bool CardRepo::GetByUid(const uint8_t* uid, size_t len, CardRow& out) {
  const char* sql =
    "SELECT card_uid, card_type, format_ver, key_a_enc, key_b_enc, card_hash"
    " FROM device_cards WHERE card_uid = ?";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);

  rc = sqlite3_step(stmt);
  if (rc != SQLITE_ROW) {
    sqlite3_finalize(stmt);
    return false;
  }

  CardRow row;

  // card_uid
  const void* blob = sqlite3_column_blob(stmt, 0);
  int blob_len = sqlite3_column_bytes(stmt, 0);
  if (blob && blob_len > 0) {
    row.uid.assign(static_cast<const uint8_t*>(blob),
                   static_cast<const uint8_t*>(blob) + blob_len);
  }

  // card_type
  row.type = static_cast<CardType>(sqlite3_column_int(stmt, 1));

  // format_ver
  row.format_ver = static_cast<uint32_t>(sqlite3_column_int(stmt, 2));

  // key_a_enc
  blob = sqlite3_column_blob(stmt, 3);
  blob_len = sqlite3_column_bytes(stmt, 3);
  if (blob && blob_len > 0) {
    row.key_a_enc.assign(static_cast<const uint8_t*>(blob),
                         static_cast<const uint8_t*>(blob) + blob_len);
  }

  // key_b_enc
  blob = sqlite3_column_blob(stmt, 4);
  blob_len = sqlite3_column_bytes(stmt, 4);
  if (blob && blob_len > 0) {
    row.key_b_enc.assign(static_cast<const uint8_t*>(blob),
                         static_cast<const uint8_t*>(blob) + blob_len);
  }

  // card_hash
  blob = sqlite3_column_blob(stmt, 5);
  blob_len = sqlite3_column_bytes(stmt, 5);
  if (blob && blob_len > 0) {
    row.card_hash.assign(static_cast<const uint8_t*>(blob),
                         static_cast<const uint8_t*>(blob) + blob_len);
  }

  sqlite3_finalize(stmt);
  out = row;
  return true;
}

bool CardRepo::Exists(const uint8_t* uid, size_t len) {
  const char* sql = "SELECT 1 FROM device_cards WHERE card_uid = ? LIMIT 1";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  return (rc == SQLITE_ROW);
}

bool CardRepo::Remove(const uint8_t* uid, size_t len) {
  const char* sql = "DELETE FROM device_cards WHERE card_uid = ?";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  sqlite3_bind_blob(stmt, 1, uid, static_cast<int>(len), SQLITE_STATIC);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    LOGE("step failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }

  return true;
}

std::vector<CardListEntry> CardRepo::GetAllMinimal() {
  std::vector<CardListEntry> result;

  const char* sql = "SELECT card_uid, card_type FROM device_cards";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return result;
  }

  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    CardListEntry entry;

    // card_uid
    const void* blob = sqlite3_column_blob(stmt, 0);
    int blob_len = sqlite3_column_bytes(stmt, 0);
    if (blob && blob_len > 0) {
      entry.uid.assign(static_cast<const uint8_t*>(blob),
                       static_cast<const uint8_t*>(blob) + blob_len);
    }

    // card_type
    entry.type = static_cast<CardType>(sqlite3_column_int(stmt, 1));

    result.push_back(std::move(entry));
  }

  sqlite3_finalize(stmt);
  return result;
}

int CardRepo::Count() {
  const char* sql = "SELECT COUNT(*) FROM device_cards";

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db_.raw(), sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("prepare failed: %s", sqlite3_errmsg(db_.raw()));
    return 0;
  }

  int count = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    count = sqlite3_column_int(stmt, 0);
  }

  sqlite3_finalize(stmt);
  return count;
}

bool CardRepo::DeleteAll() {
  int rc = sqlite3_exec(db_.raw(),
    "DELETE FROM device_cards",  // CASCADE removes device_permissions too
    nullptr, nullptr, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("DeleteAll failed: %s", sqlite3_errmsg(db_.raw()));
    return false;
  }
  return true;
}

} // namespace asys
