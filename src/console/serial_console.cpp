#define LOG_TAG "CONSOLE"

#include "console/serial_console.h"

#include <memory>

#include "console/auth_password.h"
#include "console/screens/login_screen.h"
#include "services/card_handler.h"
#include "util/log.h"

namespace asys {

SerialConsole::SerialConsole() = default;
SerialConsole::~SerialConsole() = default;

void SerialConsole::Begin(unsigned long baud) {
  if (!Serial) Serial.begin(baud);
  delay(10);
  line_.reserve(kMaxLineLen);

  stack_.clear();
  Apply_(console::ScreenAction::Push(
      std::make_unique<console::LoginScreen>(ctx_.max_fails, ctx_.lock_for_ms)));
}

void SerialConsole::SetNvsStorage(NvsStorage* nvs) {
  ctx_.nvs = nvs;
  RefreshSettings();
  if (ctx_.nvs) console::auth::EnsureDefaultPassword(*ctx_.nvs);
}

void SerialConsole::SetRepositories(Db* db, CardRepo* card_repo, PermissionRepo* perm_repo) {
  ctx_.db        = db;
  ctx_.card_repo = card_repo;
  ctx_.perm_repo = perm_repo;
}

void SerialConsole::SetKeyStore(KeyStore* key_store) {
  ctx_.key_store = key_store;
}

void SerialConsole::SetEnroller(ClassicEnroller* enroller) {
  ctx_.enroller = enroller;
}

void SerialConsole::SetDesfireEnroller(DesfireEnroller* df_enroller) {
  ctx_.df_enroller = df_enroller;
}

void SerialConsole::SetCardHandler(CardHandler* ch) {
  ctx_.card_handler = ch;
}

void SerialConsole::SetNfc(::Pn532Wrapper* nfc) {
  ctx_.nfc = nfc;
}

void SerialConsole::SetClock(Clock* clock) {
  ctx_.clock = clock;
}

void SerialConsole::RefreshSettings() {
#ifdef ENABLE_DEV_CONSOLE
  console_enabled_  = true;
  ctx_.max_fails    = 5;
  ctx_.lock_for_ms  = 30000;
  return;
#endif
  if (!ctx_.nvs) { console_enabled_ = false; return; }

  std::string val;
  console_enabled_ = ctx_.nvs->GetString(nvs::NS_CONSOLE, "enabled", &val) && val == "1";

  uint8_t mf = 5;
  ctx_.nvs->GetU8(nvs::NS_CONSOLE, "max_fails", &mf);
  ctx_.max_fails = mf;

  uint32_t ls = 30;
  ctx_.nvs->GetU32(nvs::NS_CONSOLE, "lock_for_s", &ls);
  ctx_.lock_for_ms = ls * 1000UL;
}

void SerialConsole::Update() {
  if (!console_enabled_) {
    if (!disabled_notified_) {
      Serial.println("\n[Console disabled]");
      disabled_notified_ = true;
    }
    while (Serial.available() > 0) (void)Serial.read();
    return;
  }

  while (Serial.available() > 0) {
    OnChar_(static_cast<char>(Serial.read()));
  }
}

void SerialConsole::OnChar_(char c) {
  if (pending_swallow_newline_) {
    if (c == '\r' || c == '\n') return;
    pending_swallow_newline_ = false;
  }

  if (c == '\r') { SubmitLine_(); cr_pending_ = true; return; }
  if (c == '\n') {
    if (cr_pending_) { cr_pending_ = false; return; }
    SubmitLine_();
    return;
  }
  cr_pending_ = false;

  if (c == 8 || c == 127) {
    if (!line_.empty()) { line_.pop_back(); Serial.print("\b \b"); }
    return;
  }
  if (static_cast<unsigned char>(c) < 32) return;

  if (line_.size() < kMaxLineLen) {
    const bool mask = Top_() && Top_()->MasksInput();
    line_.push_back(c);
    Serial.print(mask ? '*' : c);
  }
}

static std::string TrimBoth_(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  size_t b = s.size();
  while (b > a && (s[b-1] == ' ' || s[b-1] == '\t' || s[b-1] == '\r' || s[b-1] == '\n')) --b;
  return s.substr(a, b - a);
}

void SerialConsole::SubmitLine_() {
  const std::string trimmed = TrimBoth_(line_);
  line_.clear();
  Serial.println();

  if (auto* screen = Top_()) {
    Apply_(screen->OnLine(io_, ctx_, trimmed));
  }
}

void SerialConsole::OnCardPresent(const TagInfo& info) {
  if (!console_enabled_) return;
  if (auto* screen = Top_()) {
    Apply_(screen->OnCard(io_, ctx_, info));
  }
}

void SerialConsole::Apply_(console::ScreenAction action) {
  using K = console::ScreenAction;
  switch (action.kind) {
    case K::kStay:
      return;
    case K::kPush:
      stack_.push_back(std::move(action.next));
      break;
    case K::kReplace:
      if (stack_.empty()) stack_.push_back(std::move(action.next));
      else                stack_.back() = std::move(action.next);
      break;
    case K::kPop:
      if (!stack_.empty()) stack_.pop_back();
      if (stack_.empty()) return;
      break;
    case K::kPopToRoot:
      while (stack_.size() > 1) stack_.pop_back();
      break;
  }
  EnterTopScreen_();
}

void SerialConsole::EnterTopScreen_() {
  if (stack_.empty()) {
    if (nfc_exclusive_ && ctx_.card_handler) {
      ctx_.card_handler->ClearExclusiveListener();
      nfc_exclusive_ = false;
    }
    return;
  }

  bool wants_nfc = stack_.back()->WantsExclusiveNfc();
  if (wants_nfc && !nfc_exclusive_) {
    if (ctx_.card_handler) ctx_.card_handler->SetExclusiveListener(this);
    nfc_exclusive_ = true;
  } else if (!wants_nfc && nfc_exclusive_) {
    if (ctx_.card_handler) ctx_.card_handler->ClearExclusiveListener();
    nfc_exclusive_ = false;
  }

  line_.clear();
  cr_pending_ = false;
  pending_swallow_newline_ = stack_.back()->ConsumeStrayNewlineOnEnter();
  while (Serial.available() > 0) (void)Serial.read();
  stack_.back()->OnEnter(io_, ctx_);
}

}  // namespace asys
