#pragma once
#include <stdint.h>
#include "hal/io_handler.h"
#include "hal/pn532_wrapper.h"
#include "services/card_events.h"
#include "services/clock.h"

// Forward declarations
namespace asys {
  class CardRepo;
  class PermissionRepo;
  class HolidayRepo;
  class Db;
}

class AccessHandler : public ICardListener {
 public:
  explicit AccessHandler(IoHandler& io, asys::CardRepo& card_repo,
                         asys::PermissionRepo& perm_repo, asys::Clock& clock,
                         asys::HolidayRepo& holiday_repo, asys::Db* db = nullptr)
    : io_(io), card_repo_(card_repo), perm_repo_(perm_repo),
      clock_(clock), holiday_repo_(holiday_repo), db_(db) {}

  void SetDb(asys::Db* db) { db_ = db; }

  // ICardListener
  void OnCardPresent(const TagInfo& info) override;
  void OnCardRemoved() override;

  // Log a manual door-release (button) event. card_type=0xFF sentinel,
  // empty UID, result=1 (granted). Used so the access log captures both
  // card-driven and physical-button opens.
  void LogManualOpen();

 private:
  void LogEvent_(const TagInfo& info, bool granted);

  IoHandler& io_;
  asys::CardRepo& card_repo_;
  asys::PermissionRepo& perm_repo_;
  asys::Clock& clock_;
  asys::HolidayRepo& holiday_repo_;
  asys::Db* db_;
};
