#pragma once

#include <functional>
#include <string>

#include <sqlite3.h>
#include <LittleFS.h>

namespace asys {

enum class DbStatus {
  kOk = 0,
  kFsMountFailed,
  kOpenFailed,
  kPragmaFailed,
  kExecFailed,
  kMissingMigrations,
};

class Db {
 public:
  Db() = default;
  ~Db();

  Db(const Db&) = delete;
  Db& operator=(const Db&) = delete;

  // Mount LittleFS (format_on_fail: true = format if mount fails; usually false in production)
  bool InitFs(bool format_on_fail);

  // Open DB file (e.g., "/littlefs/device.db" or "/device.db")
  DbStatus Open(const char* db_path);

  // Set PRAGMAs (journal mode, sync, foreign keys, etc.)
  DbStatus Configure();

  // Ensure schema is at target version; reads device_settings.db_version
  DbStatus EnsureSchema(const char* migrations_fs_path, int target_version = 1);

  // Execute SQL without resultset
  DbStatus Exec(const char* sql);

  // Execute SQL from filesystem file (multiple statements)
  DbStatus ExecFile(const char* fs_path);

  // Simple query with callback per row
  DbStatus Query(const char* sql,
                 std::function<void(int, char**, char**)> cb);

  // Transaction support
  bool BeginTransaction();
  bool Commit();
  bool Rollback();

  sqlite3* raw() { return db_; }

  static bool FsExists(const char* path) { return LittleFS.exists(path); }

 private:
  static int BusyHandler_(void*, int count);

  bool PutSettingString_(const char* key, const char* value);
  bool GetSettingString_(const char* key, std::string& out);

  sqlite3*   db_ = nullptr;
  std::string db_path_;
  bool in_transaction_ = false;
};

}  // namespace asys
