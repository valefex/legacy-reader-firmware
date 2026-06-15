#undef LOG_TAG
#define LOG_TAG "CLOCK"
#include "services/clock.h"
#include "util/log.h"
#include <Arduino.h>
#include <sys/time.h>

namespace asys {

void Clock::Update() {
  if (synced_logged_ || !IsSynced()) return;
  synced_logged_ = true;

  time_t now = GetUnixTime();
  struct tm t;
  localtime_r(&now, &t);
  char buf[32];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  LOGI("NTP synced – current time: %s (UTC+%d)", buf, (int)(kGmtOffsetSec / 3600));
}

void Clock::Begin(const char* ntp1, const char* ntp2) {
  configTime(kGmtOffsetSec, kDstOffsetSec, ntp1, ntp2);
  LOGI("NTP configured: %s / %s (UTC+%d)", ntp1, ntp2, (int)(kGmtOffsetSec / 3600));
}

bool Clock::IsSynced() const {
  return time(nullptr) > kMinValidTs;
}

time_t Clock::GetUnixTime() const {
  return time(nullptr);
}

int Clock::GetWeekday() const {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return t.tm_wday;  // 0=Sun, 1=Mon … 6=Sat
}

int Clock::GetDayMinutes() const {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return t.tm_hour * 60 + t.tm_min;
}

bool Clock::SetUnixTime(time_t ts) {
  if (ts < kMinValidTs) return false;
  struct timeval tv = { .tv_sec = ts, .tv_usec = 0 };
  if (settimeofday(&tv, nullptr) != 0) return false;
  manually_set_ = true;
  synced_logged_ = false;  // re-arm one-shot log
  LOGI("Clock manually set to %ld", (long)ts);
  return true;
}

} // namespace asys
