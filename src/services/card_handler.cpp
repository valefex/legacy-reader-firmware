#undef LOG_TAG
#define LOG_TAG "CARD"
#include "card_handler.h"
#include <algorithm>

#include "services/card_params.h"
#include "util/card_crypto.h"
#include "util/crypto.h"
#include "util/key_store.h"

// Register listener to receive card detection events
void CardHandler::AddListener(ICardListener* l) {
  if (l && std::find(listeners_.begin(), listeners_.end(), l) == listeners_.end()) {
    listeners_.push_back(l);
  }
}

// Unregister listener from card detection events
void CardHandler::RemoveListener(ICardListener* l) {
  listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), l), listeners_.end());
}

// Convert UID bytes to hex string (e.g., "04 A2 B3 C4")
static void uidToStr_(const TagInfo& info, char* out, size_t out_len) {
  if (!out || out_len == 0) return;
  out[0] = '\0';
  size_t used = 0;
  for (uint8_t i = 0; i < info.uid_len; ++i) {
    int n = snprintf(out + used, (used < out_len ? out_len - used : 0),
                     (i + 1 == info.uid_len) ? "%02X" : "%02X ", info.uid[i]);
    if (n < 0) break;
    used += static_cast<size_t>(n);
    if (used + 1 >= out_len) break;  // Keep room for null terminator
  }
}

bool CardHandler::sameUid_(const TagInfo& a, const TagInfo& b) const {
  if (a.uid_len != b.uid_len) return false;
  for (uint8_t i = 0; i < a.uid_len; ++i) {
    if (a.uid[i] != b.uid[i]) return false;
  }
  return true;
}

// Verify secp128r1 signature on Classic cards. Returns true if sig is valid
// or if verification is skipped (no keys provisioned / non-Classic card).
// Prevents UID-spoofed magic cards from passing as enrolled cards.
bool CardHandler::VerifyClassicSig_(const TagInfo& info) {
  using namespace asys;

  uint8_t div_key[16], pub[32];
  if (!key_store_.GetClassicDivKey(div_key)) return true;
  if (!key_store_.GetClassicSignPub(pub)) return true;

  Classic& cls = nfc_.classic();
  uint8_t ka[6];
  if (!card_crypto::DiversifyClassic(div_key, info.uid, info.uid_len,
                                     CLASSIC_SIG_SECTOR, 0, ka))
    return false;

  uint8_t block = asys::CLASSIC_SIG_SECTOR * 4 + asys::CLASSIC_SIG_BLOCK_REL;
  if (!cls.AuthenticateDataBlock(block, 'A', ka, info.uid, info.uid_len))
    return false;

  uint8_t sig[32];
  if (!cls.ReadDataBlock(block, sig)) return false;
  if (!cls.ReadDataBlock(block + 1, sig + 16)) return false;

  uint8_t hash[32];
  card_crypto::ClassicSigHash(info.uid, info.uid_len, hash);
  return crypto::Secp128r1Verify(pub, hash, sig);
}

// Verify P-256 ECDSA signature on DESFire cards. Returns true if sig is valid
// or if verification is skipped (no keys provisioned). Auth as the diversified
// App Read Key (slot 1), read the full 64-byte File 0, verify against
// SHA256(uid || "DESFIRE"). Same role as VerifyClassicSig_: guards normal
// dispatch against UID-spoofed cards. DESFire uses sign_priv/sign_pub
// (P-256, dedicated slot) — Classic stays on cls_sign_priv/pub (secp128r1)
// because its 32-byte sig has to fit in 2 MIFARE blocks.
bool CardHandler::VerifyDesfireSig_(const TagInfo& info) {
  using namespace asys;

  uint8_t app_div[16], pub[65];
  if (!key_store_.GetDfAppDivKey(app_div)) return true;
  if (!key_store_.GetSigningPub(pub)) return true;

  uint8_t app_ver = 0;
  key_store_.GetDfAppKeyVersion(&app_ver);

  Desfire& df = nfc_.desfire();
  if (!df.SelectApplication(DESFIRE_APP_ID)) return false;

  // Derive Read Key (slot 1) and authenticate.
  uint8_t read_key_bytes[16];
  if (!card_crypto::DiversifyDESFire(app_div, info.uid, info.uid_len,
                                     /*slot=*/1, read_key_bytes))
    return false;
  AES read_key;
  if (!read_key.SetKeyData(read_key_bytes, 16, app_ver)) return false;
  if (!df.Authenticate(1, &read_key)) return false;

  uint8_t payload[DESFIRE_FILE_SIZE] = {0};
  if (!df.ReadFileData(DESFIRE_FILE_ID, 0, DESFIRE_FILE_SIZE, payload))
    return false;

  uint8_t hash[32];
  card_crypto::DesfireSigHash(info.uid, info.uid_len, hash);
  return crypto::EcdsaVerify(pub, hash, payload);
}

void CardHandler::tick() {
  TagInfo info{};
  bool seen = nfc_.readTag(info);
  uint32_t now = millis();

  if (seen) {
    last_seen_ms_ = now;

    bool first_or_changed = (state_ == CardState::kIdle) ||
                            !sameUid_(info, last_) ||
                            ((now - last_seen_ms_) >= kCardDeduplicationMs);

    if (first_or_changed) {
      last_ = info;
      last_seen_ms_ = now;

      char uidbuf[40] = {0};
      uidToStr_(info, uidbuf, sizeof(uidbuf));
      LOGI("Seen %s UID=[%s] ATQA=0x%04X SAK=0x%02X",
           Pn532Wrapper::tagTypeToStr(info.type), uidbuf, info.atqa, info.sak);

      if (exclusive_) {
        // Console path: raw detection, no verification
        exclusive_->OnCardPresent(info);
      } else {
        // Normal path: type-specific verification + dispatch to all
        if (info.is_classic()) {
          info.sig_verified = VerifyClassicSig_(info);
        } else if (info.is_desfire()) {
          info.sig_verified = VerifyDesfireSig_(info);
        }
        for (auto* listener : listeners_) {
          if (listener) listener->OnCardPresent(info);
        }
      }
      state_ = CardState::kPresent;
    } else {
      state_ = CardState::kHold;
    }
  } else {
    if (state_ != CardState::kIdle && (now - last_seen_ms_) > kCardRemovalTimeoutMs) {
      if (exclusive_) {
        exclusive_->OnCardRemoved();
      } else {
        for (auto* listener : listeners_) {
          if (listener) listener->OnCardRemoved();
        }
      }
      state_ = CardState::kIdle;
    }
  }
}
