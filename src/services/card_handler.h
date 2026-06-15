#pragma once
#include "util/log.h"
#include "hal/pn532_wrapper.h"
#include "hal/io_handler.h"
#include "util/bits.h"
#include "services/card_events.h"
#include <vector>

namespace asys { class KeyStore; }

enum class CardState { kIdle, kPresent, kHold };

class CardHandler {
public:
  CardHandler(Pn532Wrapper& nfc, IoHandler& io, asys::KeyStore& key_store)
      : nfc_(nfc), io_(io), key_store_(key_store) {}

  void begin() {}
  void tick();

  // Exclusive mode: skip verification, dispatch only to this listener
  void SetExclusiveListener(ICardListener* l) { exclusive_ = l; state_ = CardState::kIdle; }
  void ClearExclusiveListener()               { exclusive_ = nullptr; state_ = CardState::kIdle; }

  // Multi-listener support (normal mode)
  void AddListener(ICardListener* l);
  void RemoveListener(ICardListener* l);

private:
  static constexpr uint32_t kCardDeduplicationMs = 800;
  static constexpr uint32_t kCardRemovalTimeoutMs = 400;

  bool sameUid_(const TagInfo& a, const TagInfo& b) const;
  bool VerifyClassicSig_(const TagInfo& info);
  bool VerifyDesfireSig_(const TagInfo& info);

  Pn532Wrapper& nfc_;
  IoHandler&    io_;
  asys::KeyStore& key_store_;
  TagInfo       last_{};
  uint32_t      last_seen_ms_ = 0;

  std::vector<ICardListener*> listeners_;
  ICardListener* exclusive_ = nullptr;
  CardState      state_ = CardState::kIdle;
};
