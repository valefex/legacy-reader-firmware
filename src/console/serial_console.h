#pragma once

#include <Arduino.h>
#include <memory>
#include <string>
#include <vector>

#include "console/console_context.h"
#include "console/console_io.h"
#include "console/screen.h"
#include "services/card_events.h"
#include "storage/nvs_storage.h"

namespace asys {

class Db;
class CardRepo;
class PermissionRepo;
class KeyStore;
class ClassicEnroller;
class DesfireEnroller;
class Clock;

class SerialConsole : public ICardListener {
 public:
  SerialConsole();
  ~SerialConsole();

  void Begin(unsigned long baud);
  void Update();

  void SetNvsStorage(NvsStorage* nvs);
  void RefreshSettings();
  void SetRepositories(Db* db, CardRepo* card_repo, PermissionRepo* perm_repo);
  void SetKeyStore(KeyStore* key_store);
  void SetEnroller(ClassicEnroller* enroller);
  void SetDesfireEnroller(DesfireEnroller* df_enroller);
  void SetCardHandler(CardHandler* ch);
  void SetNfc(::Pn532Wrapper* nfc);
  void SetClock(Clock* clock);

  void OnCardPresent(const TagInfo& info) override;
  void OnCardRemoved() override {}

 private:
  void OnChar_(char c);
  void SubmitLine_();
  void Apply_(console::ScreenAction action);
  console::Screen* Top_() { return stack_.empty() ? nullptr : stack_.back().get(); }
  void EnterTopScreen_();

  static const size_t kMaxLineLen = 256;

  console::ConsoleIO io_;
  console::ConsoleContext ctx_;
  std::vector<std::unique_ptr<console::Screen>> stack_;

  std::string line_;
  bool console_enabled_         = false;
  bool cr_pending_              = false;
  bool disabled_notified_       = false;
  bool pending_swallow_newline_ = false;
  bool nfc_exclusive_           = false;
};

}  // namespace asys
