#pragma once
#include <time.h>

namespace asys {

// NTP-based wall clock.
// Begin() configures SNTP; IsSynced() becomes true once the first
// successful sync sets the system time (time_t > 0 sanity check).
// Timezone: CET/CEST (UTC+1 / UTC+2) — adjust GMT_OFFSET_SEC if needed.
class Clock {
 public:
  void Begin(const char* ntp1 = "pool.ntp.org",
             const char* ntp2 = "time.google.com");

  void   Update();               // call from main loop; logs time once on first sync
  bool   IsSynced()    const;
  bool   IsManuallySet() const { return manually_set_; }
  time_t GetUnixTime() const;
  int    GetWeekday()  const;    // 0=Sun … 6=Sat
  int    GetDayMinutes() const;  // minutes since midnight (0–1439)

  // Manually set the system wall clock to the given Unix timestamp.
  // Used when NTP isn't available (offline / no WiFi). Sets manually_set_
  // until reboot. Returns true on success.
  bool SetUnixTime(time_t ts);

 private:
  static constexpr long kGmtOffsetSec  = 3600;   // UTC+1 (CET)
  static constexpr int  kDstOffsetSec  = 3600;   // +1h DST (CEST)
  static constexpr time_t kMinValidTs  = 1700000000; // sanity: after Nov 2023

  bool synced_logged_ = false;
  bool manually_set_  = false;
};

} // namespace asys
