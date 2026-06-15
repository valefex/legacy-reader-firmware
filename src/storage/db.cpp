// storage/db.cpp
#include "storage/db.h"

#include <Arduino.h>
#include "util/log.h"

namespace asys {

Db::~Db() {
  if (db_) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
}

bool Db::InitFs(bool format_on_fail) {
  // Mount LittleFS under a valid VFS base path ("/littlefs").
  // Keep partition label in sync with partitions.csv and platformio.ini.
  constexpr const char* kBasePath  = "/littlefs";
  constexpr const char* kPartLabel = "littlefs";
  constexpr int         kMaxOpen   = 8;

  if (!LittleFS.begin(format_on_fail, kBasePath, kMaxOpen, kPartLabel)) {
    LOGE("LittleFS mount failed (format=%d, base=%s, label=%s)",
         format_on_fail, kBasePath, kPartLabel);
    return false;
  }
  LOGI("LittleFS mounted (base=%s, label=%s)", kBasePath, kPartLabel);

#if LOG_LEVEL >= 5
  // FS API paths are WITHOUT the base path prefix.
  LOGI("exists(/resources/db/migrations_v1.sql)=%d",
       LittleFS.exists("/resources/db/migrations_v1.sql"));
  LOGI("exists(/device.db)=%d", LittleFS.exists("/device.db"));

  // Optional: list root for diagnostics.
  File dir = LittleFS.open("/");
  if (!dir) {
    LOGW("open('/') failed; skipping list.");
  } else {
    LOGI("List / :");
    while (true) {
      File f = dir.openNextFile();
      if (!f) break;
      LOGI(" - %s (%u)", f.name(), static_cast<unsigned>(f.size()));
    }
  }
#endif

  return true;
}

DbStatus Db::Open(const char* db_path) {
  // POSIX/SQLite paths MUST include the base path.
  db_path_ = db_path ? db_path : "/littlefs/device.db";

  int rc = sqlite3_open(db_path_.c_str(), &db_);
  if (rc != SQLITE_OK || !db_) {
    const char* em = sqlite3_errmsg(db_);
    LOGE("[DB] sqlite3_open('%s') failed: %s",
         db_path_.c_str(), em ? em : "(null)");
    return DbStatus::kOpenFailed;
  }

  // Reasonable defaults for embedded concurrency.
  sqlite3_busy_timeout(db_, 1500);
  sqlite3_busy_handler(db_, &Db::BusyHandler_, nullptr);
  return DbStatus::kOk;
}

DbStatus Db::Configure() {
  // WAL is not reliable on LittleFS; use TRUNCATE/DELETE journaling.
  // NORMAL reduces sync cost & wear; enable foreign_keys for integrity.
  const char* pragmas[] = {
      "PRAGMA journal_mode=TRUNCATE;",
      "PRAGMA synchronous=NORMAL;",
      "PRAGMA temp_store=MEMORY;",
      "PRAGMA foreign_keys=ON;",
      nullptr
  };

  for (const char** p = pragmas; *p; ++p) {
    char* err = nullptr;
    int rc = sqlite3_exec(db_, *p, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
      LOGE("[DB] PRAGMA failed: %s (%s)", *p, err ? err : "(null)");
      if (err) sqlite3_free(err);
      return DbStatus::kPragmaFailed;
    }
  }
  return DbStatus::kOk;
}

DbStatus Db::Exec(const char* sql) {
  char* err = nullptr;
  int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    LOGE("[DB] Exec error: %s\nSQL: %s",
         err ? err : "(null)", sql ? sql : "(null)");
    if (err) sqlite3_free(err);
    return DbStatus::kExecFailed;
  }
  return DbStatus::kOk;
}

DbStatus Db::ExecFile(const char* fs_path) {
  // FS path WITHOUT base path prefix.
  if (!LittleFS.exists(fs_path)) {
    LOGE("[DB] Migration file not found: %s", fs_path);
    return DbStatus::kMissingMigrations;
  }
  File f = LittleFS.open(fs_path, "r");
  if (!f) {
    LOGE("[DB] Failed to open migration file: %s", fs_path);
    return DbStatus::kMissingMigrations;
  }

  // Read entire SQL file into memory.
  String sql;
  sql.reserve(f.size() + 64);
  while (f.available()) {
    sql += f.readStringUntil('\n');
    sql += '\n';
  }
  f.close();

    // Strip UTF-8 BOM
  if (sql.length() >= 3 &&
      (uint8_t)sql[0] == 0xEF && (uint8_t)sql[1] == 0xBB && (uint8_t)sql[2] == 0xBF) {
    sql.remove(0, 3);
  }

  // Sanitize control chars except \r \n \t (defensive)
  for (size_t i = 0; i < sql.length(); ++i) {
    char c = sql[i];
    if ((uint8_t)c < 0x20 && c != '\r' && c != '\n' && c != '\t') {
      sql.setCharAt(i, ' ');
    }
  }
  
  // Execute inside a transaction for atomicity.
  if (Exec("BEGIN;") != DbStatus::kOk) return DbStatus::kExecFailed;

  char* err = nullptr;
  int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    LOGE("[DB] ExecFile error: %s", err ? err : "(null)");
    if (err) sqlite3_free(err);
    Exec("ROLLBACK;");
    return DbStatus::kExecFailed;
  }

  if (Exec("COMMIT;") != DbStatus::kOk) {
    Exec("ROLLBACK;");
    return DbStatus::kExecFailed;
  }
  return DbStatus::kOk;
}

DbStatus Db::Query(const char* sql,
                   std::function<void(int, char**, char**)> cb) {
  char* err = nullptr;
  auto thunk = [](void* u, int argc, char** argv, char** col) -> int {
    auto* fn = reinterpret_cast<std::function<void(int, char**, char**)>*>(u);
    (*fn)(argc, argv, col);
    return 0;
  };

  int rc = sqlite3_exec(db_, sql, thunk, &cb, &err);
  if (rc != SQLITE_OK) {
    LOGE("[DB] Query error: %s\nSQL: %s", err ? err : "(null)",
         sql ? sql : "(null)");
    if (err) sqlite3_free(err);
    return DbStatus::kExecFailed;
  }
  return DbStatus::kOk;
}

int Db::BusyHandler_(void*, int count) {
  // Simple backoff; return non-zero to retry.
  delay(2 + (count < 10 ? count : 10));
  return 1;
}

#ifndef SQLITE_TRANSIENT
#define SQLITE_TRANSIENT ((sqlite3_destructor_type)-1)
#endif

bool Db::PutSettingString_(const char* key, const char* value) {
  sqlite3_stmt* stmt = nullptr;

  // Avoids UPSERT syntax; compatible with all SQLite versions.
  const char* sql =
      "INSERT OR REPLACE INTO device_settings(key, value) VALUES(?1, ?2);";

  int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("[DB] prepare failed: %s", sqlite3_errmsg(db_));
    return false;
  }

  // TRANSIENT = SQLite copies the strings; safe against lifetime issues.
  sqlite3_bind_text(stmt, 1, key,   -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);

  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    LOGE("[DB] step failed: %s", sqlite3_errmsg(db_));
    sqlite3_finalize(stmt);
    return false;
  }
  sqlite3_finalize(stmt);
  return true;
}

bool Db::GetSettingString_(const char* key, std::string& out) {
  sqlite3_stmt* stmt = nullptr;
  const char* sql = "SELECT value FROM device_settings WHERE key=?1 LIMIT 1;";

  int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    LOGE("[DB] prepare failed: %s", sqlite3_errmsg(db_));
    return false;
  }
  sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);

  bool ok = false;
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const unsigned char* txt = sqlite3_column_text(stmt, 0);
    if (txt) {
      out.assign(reinterpret_cast<const char*>(txt));
      ok = true;
    }
  } else if (rc != SQLITE_DONE) {
    LOGE("[DB] step failed: %s", sqlite3_errmsg(db_));
  }
  sqlite3_finalize(stmt);
  return ok;
}

DbStatus Db::EnsureSchema(const char* migrations_fs_path, int target_version) {
  // Try to read current schema version from device_settings.
  std::string ver;
  bool have_version = GetSettingString_("db_version", ver);

  if (!have_version) {
    // Fresh DB (or missing device_settings): run file-based migration first.
    DbStatus s = ExecFile(migrations_fs_path);
    if (s != DbStatus::kOk) return s;

    // Bootstrap device_settings in case the migration file was modified or missing that table.
    s = Exec(
        "CREATE TABLE IF NOT EXISTS device_settings ("
        "  key   TEXT PRIMARY KEY,"
        "  value BLOB NOT NULL"
        ");"
    );
    if (s != DbStatus::kOk) {
      LOGE("[DB] Failed to create device_settings (bootstrap).");
      return DbStatus::kExecFailed;
    }

    // Integrity check to catch half-written/corrupt schema early.
    {
      char* err = nullptr;
      int rc = sqlite3_exec(db_, "PRAGMA integrity_check;", nullptr, nullptr, &err);
      if (rc != SQLITE_OK) {
        LOGE("[DB] integrity_check failed after migration: %s", err ? err : "(null)");
        if (err) sqlite3_free(err);
        return DbStatus::kExecFailed;
      }
    }

    // Sanity probe: device_settings should now be queryable.
    if (Exec("SELECT 1 FROM device_settings LIMIT 1;") != DbStatus::kOk) {
      LOGE("[DB] 'device_settings' missing/not queryable after migration.");
      return DbStatus::kExecFailed;
    }

    // Persist db_version.
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", target_version);
    if (!PutSettingString_("db_version", buf)) {
      // Last-chance fix: create table and retry once if it somehow vanished.
      LOGW("[DB] PutSetting(db_version) failed; ensuring table and retrying.");
      if (Exec(
              "CREATE TABLE IF NOT EXISTS device_settings ("
              "  key   TEXT PRIMARY KEY,"
              "  value BLOB NOT NULL"
              ");") != DbStatus::kOk) {
        LOGE("[DB] device_settings ensure failed on retry.");
        return DbStatus::kExecFailed;
      }
      if (!PutSettingString_("db_version", buf)) {
        LOGE("[DB] Failed to set db_version (retry).");
        return DbStatus::kExecFailed;
      }
    }

    LOGI("[DB] Migration applied. db_version=%d", target_version);
    return DbStatus::kOk;
  }

  // Existing version found.
  int current = atoi(ver.c_str());
  if (current == target_version) {
    // Optional: light sanity check in case device_settings was dropped later.
    if (Exec("SELECT 1 FROM device_settings LIMIT 1;") != DbStatus::kOk) {
      LOGW("[DB] device_settings not queryable; recreating (idempotent).");
      if (Exec(
              "CREATE TABLE IF NOT EXISTS device_settings ("
              "  key   TEXT PRIMARY KEY,"
              "  value BLOB NOT NULL"
              ");") != DbStatus::kOk) {
        LOGE("[DB] Failed to recreate device_settings.");
        return DbStatus::kExecFailed;
      }
    }
    LOGI("[DB] Schema up-to-date (v%d)", current);
    return DbStatus::kOk;
  }

  // Placeholder for future stepwise migrations (vN -> vN+1 ...).
  LOGW("[DB] Schema version %d != target %d (no migrator implemented)",
       current, target_version);
  return DbStatus::kOk;  // Do not fail hard for now.
}

bool Db::BeginTransaction() {
  if (in_transaction_) return true;  // Already in transaction

  char* err = nullptr;
  int rc = sqlite3_exec(db_, "BEGIN TRANSACTION", nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    LOGE("BEGIN failed: %s", err ? err : "unknown");
    if (err) sqlite3_free(err);
    return false;
  }

  in_transaction_ = true;
  return true;
}

bool Db::Commit() {
  if (!in_transaction_) return true;  // Not in transaction

  char* err = nullptr;
  int rc = sqlite3_exec(db_, "COMMIT", nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    LOGE("COMMIT failed: %s", err ? err : "unknown");
    if (err) sqlite3_free(err);
    return false;
  }

  in_transaction_ = false;
  return true;
}

bool Db::Rollback() {
  if (!in_transaction_) return true;  // Not in transaction

  char* err = nullptr;
  int rc = sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    LOGE("ROLLBACK failed: %s", err ? err : "unknown");
    if (err) sqlite3_free(err);
  }

  in_transaction_ = false;
  return true;
}

}