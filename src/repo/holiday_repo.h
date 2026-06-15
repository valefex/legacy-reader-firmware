#ifndef ACCESS_SYSTEM_REPO_HOLIDAY_REPO_H_
#define ACCESS_SYSTEM_REPO_HOLIDAY_REPO_H_

#include <cstdint>
#include <string>
#include <vector>

namespace asys {

struct HolidayRow {
  int64_t holiday_id = 0;
  int64_t from_ts = 0;
  int64_t until_ts = 0;
  std::string description;
};

class Db;

class HolidayRepo {
 public:
  explicit HolidayRepo(Db& db) : db_(db) {}

  bool Upsert(const HolidayRow& h);
  bool Remove(int64_t holiday_id);
  bool DeleteAll();
  // Check if `ts` is within any holiday range.
  bool IsHoliday(int64_t ts);
  std::vector<HolidayRow> ListRange(int64_t from_ts, int64_t until_ts);

 private:
  Db& db_;
};

}  // namespace asys

#endif  // ACCESS_SYSTEM_REPO_HOLIDAY_REPO_H_
