#ifndef ACCESS_SYSTEM_REPO_PERMISSION_REPO_H_
#define ACCESS_SYSTEM_REPO_PERMISSION_REPO_H_

#include <cstdint>
#include <cstddef>

namespace asys {

class Db;  // forward

// Time-restriction rule for a single card.
// -1 in any field means no restriction (NULL in DB).
struct PermissionRow {
  int     weekday_start    = -1;  // 0=Sun … 6=Sat, -1 = NULL (all days)
  int     weekday_end      = -1;
  int     daily_start_min  = -1;  // 0–1439, -1 = NULL (whole day)
  int     daily_end_min    = -1;
  int     apply_in_holiday = -1;  // -1=NULL, 0=deny in holidays, 1=only in holidays
  int64_t expires_ts       = -1;  // Unix timestamp, -1 = NULL (never)
};

// Granular access denial reason codes.
enum class AccessResult : uint8_t {
  kGranted           = 0,
  kDeniedNoPermission,   // Card in DB but no permission row found
  kDeniedTime,           // Weekday or time window constraint not met
  kDeniedExpired,        // expires_ts has passed
  kDeniedHoliday,        // apply_in_holiday rule blocked access
  kDeniedNtpNotSynced,   // Time-restricted rule but NTP not yet synced
};

class PermissionRepo {
 public:
  explicit PermissionRepo(Db& db) : db_(db) {}

  // Creates default permission (all NULLs = 24/7 access, no expiry)
  bool CreateDefaultPermission(const uint8_t* uid, size_t len);

  // Inserts a permission row from a synced rule.
  // Uses INSERT OR IGNORE so FK violations (unknown uid) are silently skipped.
  bool InsertPermission(const uint8_t* uid, size_t len, const PermissionRow& row);

  // Removes all permission entries (called before a full permission sync).
  bool DeleteAll();

  // Returns the specific access decision reason for the card at the given
  // timestamp and holiday state. kGranted if any permission row is satisfied.
  AccessResult CheckAccess(const uint8_t* uid, size_t len, uint32_t timestamp,
                           bool is_holiday = false);

  // Convenience wrapper: returns true iff CheckAccess() == kGranted.
  bool HasAccess(const uint8_t* uid, size_t len, uint32_t timestamp,
                 bool is_holiday = false);

 private:
  Db& db_;
};

}  // namespace asys

#endif  // ACCESS_SYSTEM_REPO_PERMISSION_REPO_H_
