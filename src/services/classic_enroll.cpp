#define LOG_TAG "ENROLL"

#include "services/classic_enroll.h"

#include <cstring>

#include "hal/pn532_wrapper.h"
#include "services/card_params.h"
#include "util/card_crypto.h"
#include "util/crypto.h"
#include "util/key_store.h"
#include "util/log.h"

namespace asys {

namespace {

constexpr uint8_t kFactoryKey[6]        = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
constexpr uint8_t kEnrolledAccessBits[4]= { 0x78, 0x77, 0x88, 0x69 };  // data: read A|B / write B; trailer: write with B
constexpr uint8_t kFactoryAccessBits[4] = { 0xFF, 0x07, 0x80, 0x69 };  // factory transport configuration
constexpr uint8_t kZeroBlock[16]        = {};

inline uint8_t TrailerBlock(uint8_t sector) { return static_cast<uint8_t>(sector * 4 + 3); }
inline uint8_t DataBlock(uint8_t sector, uint8_t rel) { return static_cast<uint8_t>(sector * 4 + rel); }

bool DeriveSectorKeys(const uint8_t div_key[16], const uint8_t* uid, uint8_t uid_len,
                      uint8_t sector, uint8_t out_key_a[6], uint8_t out_key_b[6]) {
  return card_crypto::DiversifyClassic(div_key, uid, uid_len, sector, 0, out_key_a) &&
         card_crypto::DiversifyClassic(div_key, uid, uid_len, sector, 1, out_key_b);
}

// Write one 16-byte block authenticated with diversified Key B.
static bool WriteBlock(Classic& cls, const uint8_t* div_key,
                       const uint8_t* uid, uint8_t uid_len,
                       uint8_t sector, uint8_t rel, const uint8_t data[16]) {
  uint8_t ka[6], kb[6];
  if (!DeriveSectorKeys(div_key, uid, uid_len, sector, ka, kb)) return false;
  uint8_t block = DataBlock(sector, rel);
  if (!cls.AuthenticateDataBlock(block, 'B', kb, uid, uid_len)) {
    LOGE("WriteBlock: auth(B) failed s%u b%u  kb=%02X%02X%02X%02X%02X%02X",
         sector, rel, kb[0], kb[1], kb[2], kb[3], kb[4], kb[5]);
    return false;
  }
  uint8_t buf[16];
  memcpy(buf, data, 16);
  if (!cls.WriteDataBlock(block, buf)) {
    LOGE("WriteBlock: write failed s%u b%u", sector, rel);
    return false;
  }
  return true;
}

// Read one 16-byte block authenticated with diversified Key A.
static bool ReadBlock(Classic& cls, const uint8_t* div_key,
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t sector, uint8_t rel, uint8_t out[16]) {
  uint8_t ka[6], kb[6];
  if (!DeriveSectorKeys(div_key, uid, uid_len, sector, ka, kb)) return false;
  uint8_t block = DataBlock(sector, rel);
  if (!cls.AuthenticateDataBlock(block, 'A', ka, uid, uid_len)) {
    LOGE("ReadBlock: auth(A) failed s%u b%u  ka=%02X%02X%02X%02X%02X%02X",
         sector, rel, ka[0], ka[1], ka[2], ka[3], ka[4], ka[5]);
    return false;
  }
  if (!cls.ReadDataBlock(block, out)) {
    LOGE("ReadBlock: read failed s%u b%u", sector, rel);
    return false;
  }
  return true;
}

// Overwrite one block with zeros, authenticated with diversified Key B. Best-effort.
// If auth fails (e.g. card is already factory), reselect to clear PN532 state
// so the next operation isn't stuck.
static void ZeroBlock(Classic& cls, const uint8_t* div_key,
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t sector, uint8_t rel) {
  uint8_t ka[6], kb[6];
  if (!DeriveSectorKeys(div_key, uid, uid_len, sector, ka, kb)) return;
  uint8_t block = DataBlock(sector, rel);
  if (!cls.AuthenticateDataBlock(block, 'B', kb, uid, uid_len)) {
    cls.DeselectCard();
    cls.SelectCard();
    return;
  }
  uint8_t zeros[16] = {};
  cls.WriteDataBlock(block, zeros);
}

// Reset the PN532 auth state after a failed authenticate. Without this, all
// further auth attempts on the same card will fail — even with correct keys.
// See PN532.cpp DeselectCard() comment.
static bool Reselect(Classic& cls) {
  cls.DeselectCard();
  return cls.SelectCard();
}

void BuildTrailer(const uint8_t key_a[6], const uint8_t access_bits[4], const uint8_t key_b[6], uint8_t out[16]) {
  // MIFARE Classic trailer layout (16 bytes):
  //   [0..5]  KeyA
  //   [6..9]  Access bits + GPB
  //   [10..15] KeyB
  std::memcpy(out,      key_a,       6);
  std::memcpy(out + 6,  access_bits, 4);
  std::memcpy(out + 10, key_b,       6);
}

// Three-way per-sector classification driven by Key A auth on the trailer.
// Used as Phase A of Enroll() to decide which sectors need a write and which
// can be skipped — analogous to DESFire's GetKeyVersion/GetApplicationIDs
// state read, just emulated via cheap auth probes because Classic offers no
// "what state am I in?" query.
enum class SectorState { kPersonalized, kFactory, kUnknown };

SectorState ClassifySector(Classic& cls, const uint8_t* div_key,
                           const uint8_t* uid, uint8_t uid_len,
                           uint8_t sector) {
  uint8_t ka[6];
  if (!card_crypto::DiversifyClassic(div_key, uid, uid_len, sector, 0, ka))
    return SectorState::kUnknown;
  const uint8_t trailer = TrailerBlock(sector);

  if (cls.AuthenticateDataBlock(trailer, 'A', ka, uid, uid_len))
    return SectorState::kPersonalized;
  if (!Reselect(cls)) return SectorState::kUnknown;

  if (cls.AuthenticateDataBlock(trailer, 'A', kFactoryKey, uid, uid_len))
    return SectorState::kFactory;
  Reselect(cls);
  return SectorState::kUnknown;
}

// Build bitmasks of which sectors are already personalized vs still factory.
// Sectors that match neither key are left as "unknown" (bits cleared in both
// masks) — caller treats them as foreign and refuses to write.
void ClassifySectors(Classic& cls, const uint8_t* div_key,
                     const uint8_t* uid, uint8_t uid_len,
                     uint16_t& personalized_mask, uint16_t& factory_mask) {
  personalized_mask = 0;
  factory_mask = 0;
  for (uint8_t s = 0; s < CLASSIC_SECTOR_COUNT; ++s) {
    switch (ClassifySector(cls, div_key, uid, uid_len, s)) {
      case SectorState::kPersonalized: personalized_mask |= (1u << s); break;
      case SectorState::kFactory:      factory_mask      |= (1u << s); break;
      case SectorState::kUnknown:      /* leave bits clear */          break;
    }
  }
}

// Write the 32-byte secp128r1 signature into sector 1 block 0 + block 1
// using diversified Key B (write-perm per our access bits). Auth state must
// be clean (caller usually Deselect+SelectCard'd just before). Returns false
// on any auth or write error.
bool WriteSignatureBlocks(Classic& cls, const uint8_t* div_key,
                          const uint8_t* uid, uint8_t uid_len,
                          const uint8_t sig[CLASSIC_SIG_LEN]) {
  for (uint8_t i = 0; i < 2; ++i) {
    if (!WriteBlock(cls, div_key, uid, uid_len,
                    CLASSIC_SIG_SECTOR, CLASSIC_SIG_BLOCK_REL + i,
                    sig + i * 16)) return false;
  }
  return true;
}

}  // namespace

const char* EnrollStateToString(EnrollState s) {
  switch (s) {
    case EnrollState::kFreshEnrolled:         return "FreshEnrolled";
    case EnrollState::kAlreadyEnrolled:       return "AlreadyEnrolled";
    case EnrollState::kAlreadyEnrolledBadSig: return "AlreadyEnrolledBadSignature";
    case EnrollState::kRecoveredPartial:      return "RecoveredPartial";
    case EnrollState::kAuthFailed:            return "AuthFailed";
    case EnrollState::kPN532Error:            return "PN532Error";
    case EnrollState::kKeyStoreUnavailable:   return "KeyStoreUnavailable";
  }
  return "Unknown";
}

ClassicEnroller::ClassicEnroller(Pn532Wrapper& nfc, KeyStore& key_store)
    : nfc_(nfc), key_store_(key_store) {}

// Idempotent Classic enrollment.
//
// Why this is structured in phases A→B→C→D: Classic offers no atomic
// multi-block transactions (no CommitTransaction like DESFire). The best we
// can do is make each step idempotent and detect-on-re-entry, so a card-pull
// mid-enrollment recovers cleanly on the next Enroll() call instead of
// requiring an explicit FactoryReset.
//
// Phase A: classify every sector as personalized / factory / unknown via
//          cheap auth probes. Defines what (if anything) needs to be written.
// Phase B: write trailers for sectors still on factory keys. Each WriteDataBlock
//          is atomic per NXP spec — a pull mid-write either leaves the trailer
//          fully old or fully new.
// Phase C: signature file — verify what's on the card, write+re-verify only
//          if invalid (with one retry). Classic has no atomic 2-block write,
//          so verify-after is the closest approximation.
// Phase D: pick result code based on what we found at start.
EnrollState ClassicEnroller::Enroll(const uint8_t* uid, uint8_t uid_len) {
  uint8_t div_key[16];
  if (!key_store_.GetClassicDivKey(div_key)) {
    LOGW("Enroll: no Classic div key in KeyStore");
    return EnrollState::kKeyStoreUnavailable;
  }
  uint8_t priv[16];
  if (!key_store_.GetClassicSignPriv(priv)) {
    LOGW("Enroll: no Classic signing priv key in KeyStore");
    return EnrollState::kKeyStoreUnavailable;
  }

  Classic& cls = nfc_.classic();

  // =========== Phase A: per-sector state detection ===========
  uint16_t personalized_mask = 0, factory_mask = 0;
  ClassifySectors(cls, div_key, uid, uid_len, personalized_mask, factory_mask);
  const uint16_t all_sectors  = (1u << CLASSIC_SECTOR_COUNT) - 1;
  const uint16_t unknown_mask = ~(personalized_mask | factory_mask) & all_sectors;
  const uint8_t  pers_count = __builtin_popcount(personalized_mask);
  const uint8_t  fact_count = __builtin_popcount(factory_mask);
  const uint8_t  unkn_count = __builtin_popcount(unknown_mask);
  LOGI("Enroll classify: %u personalized, %u factory, %u unknown",
       pers_count, fact_count, unkn_count);

  if (unkn_count > 0) {
    LOGW("Enroll: %u sectors unknown — foreign / faulty card, no writes done",
         unkn_count);
    return EnrollState::kAuthFailed;
  }

  const bool started_all_factory      = (fact_count == CLASSIC_SECTOR_COUNT);
  const bool started_all_personalized = (pers_count == CLASSIC_SECTOR_COUNT);

  // =========== Phase B: trailer personalization (idempotent per-sector) ===========
  bool any_trailer_written = false;
  for (uint8_t s = 0; s < CLASSIC_SECTOR_COUNT; ++s) {
    if (personalized_mask & (1u << s)) continue;  // already done — skip

    uint8_t key_a[6], key_b[6];
    if (!DeriveSectorKeys(div_key, uid, uid_len, s, key_a, key_b)) {
      LOGE("Enroll: key derive failed s=%u", s);
      return EnrollState::kPN532Error;
    }

    const uint8_t trailer = TrailerBlock(s);
    if (!cls.AuthenticateDataBlock(trailer, 'A', kFactoryKey, uid, uid_len)) {
      // Race: ClassifySectors said factory but auth fails now. Reselect and
      // bail — re-running Enroll re-classifies and will recover.
      LOGE("Enroll: factory re-auth failed s=%u (state changed mid-flight?)", s);
      Reselect(cls);
      return EnrollState::kPN532Error;
    }

    uint8_t trailer_buf[16];
    BuildTrailer(key_a, kEnrolledAccessBits, key_b, trailer_buf);
    if (!cls.WriteDataBlock(trailer, trailer_buf)) {
      LOGE("Enroll: trailer write failed s=%u", s);
      return EnrollState::kPN532Error;
    }
    LOGI("Enroll: s=%u factory->div  ka=%02X%02X%02X%02X%02X%02X",
         s, key_a[0], key_a[1], key_a[2], key_a[3], key_a[4], key_a[5]);
    any_trailer_written = true;
  }

  // After multi-sector writes the PN532 chip often gets stuck in a state where
  // the next auth fails even with correct keys. The deselect+select dance
  // clears it. Only needed if we actually did writes.
  if (any_trailer_written) {
    cls.DeselectCard();
    if (!cls.SelectCard()) {
      LOGE("Enroll: reselect after personalization failed");
      return EnrollState::kPN532Error;
    }
  }

  // =========== Phase C: signature (verify-then-write, one retry) ===========
  bool sig_was_rewritten = false;
  bool sig_ok = VerifySignature(uid, uid_len);
  if (sig_ok) {
    LOGI("Enroll: signature present and valid (skipped)");
  } else {
    uint8_t sig_hash[32];
    card_crypto::ClassicSigHash(uid, uid_len, sig_hash);
    uint8_t sig[CLASSIC_SIG_LEN];
    if (!crypto::Secp128r1Sign(priv, sig_hash, sig)) {
      LOGE("Enroll: secp128r1 sign failed");
      return EnrollState::kPN532Error;
    }

    LOGI("Enroll: signature invalid, rewriting...");
    if (!WriteSignatureBlocks(cls, div_key, uid, uid_len, sig)) {
      LOGE("Enroll: signature write failed");
      return EnrollState::kPN532Error;
    }
    sig_ok = VerifySignature(uid, uid_len);
    if (!sig_ok) {
      LOGW("Enroll: signature verify failed after write — retrying once");
      if (!WriteSignatureBlocks(cls, div_key, uid, uid_len, sig)) {
        LOGE("Enroll: signature write retry failed");
        return EnrollState::kPN532Error;
      }
      sig_ok = VerifySignature(uid, uid_len);
    }
    if (!sig_ok) {
      // Two write attempts failed verify — card likely has a hardware fault or
      // crypto rng issue. Caller should run FactoryReset to recover.
      LOGE("Enroll: signature still invalid after retry — card may be faulty");
      return EnrollState::kAlreadyEnrolledBadSig;
    }
    LOGI("Enroll: signature rewritten and verified");
    sig_was_rewritten = true;
  }

  // Counter block (sector 1 block 2): single-block atomic, harmless to re-write.
  // Non-fatal if it fails — block is reserved for future use anyway.
  if (!WriteBlock(cls, div_key, uid, uid_len,
                  CLASSIC_SIG_SECTOR, 2, kZeroBlock)) {
    LOGW("Enroll: counter block zero failed (non-fatal)");
  }

  // =========== Phase D: result code ===========
  if (started_all_factory) {
    LOGI("Enroll result: FreshEnrolled");
    return EnrollState::kFreshEnrolled;
  }
  if (started_all_personalized && !sig_was_rewritten) {
    LOGI("Enroll result: AlreadyEnrolled");
    return EnrollState::kAlreadyEnrolled;
  }
  // Mixed sectors at start, or sig had to be rewritten — recovery happened.
  LOGI("Enroll result: RecoveredPartial");
  return EnrollState::kRecoveredPartial;
}

bool ClassicEnroller::ReadSignature(const uint8_t* uid, uint8_t uid_len, uint8_t out_sig[32]) {
  uint8_t div_key[16];
  if (!key_store_.GetClassicDivKey(div_key)) return false;

  Classic& cls = nfc_.classic();

  for (uint8_t i = 0; i < 2; ++i) {
    if (!ReadBlock(cls, div_key, uid, uid_len,
                   CLASSIC_SIG_SECTOR, CLASSIC_SIG_BLOCK_REL + i,
                   out_sig + i * 16)) return false;
  }
  return true;
}

bool ClassicEnroller::VerifySignature(const uint8_t* uid, uint8_t uid_len) {
  uint8_t pub[32];
  if (!key_store_.GetClassicSignPub(pub)) {
    LOGW("VerifySignature: no Classic signing pub key");
    return false;
  }
  uint8_t sig[CLASSIC_SIG_LEN];
  if (!ReadSignature(uid, uid_len, sig)) return false;
  uint8_t hash[32];
  card_crypto::ClassicSigHash(uid, uid_len, hash);
  return crypto::Secp128r1Verify(pub, hash, sig);
}

ClassicEnroller::ResetResult ClassicEnroller::FactoryReset(const uint8_t* uid, uint8_t uid_len) {
  uint8_t div_key[16];
  if (!key_store_.GetClassicDivKey(div_key)) {
    LOGW("FactoryReset: no Classic div key");
    return ResetResult::kPartial;
  }

  Classic& cls = nfc_.classic();
  bool all_clean = true;
  uint8_t consecutive_fail = 0;

  // Wipe sig + counter blocks in sector 1 — best-effort.
  for (uint8_t i = 0; i < 3; ++i) {
    ZeroBlock(cls, div_key, uid, uid_len, CLASSIC_SIG_SECTOR, i);
  }

  // Reset every sector trailer back to factory.
  uint8_t factory_trailer[16];
  BuildTrailer(kFactoryKey, kFactoryAccessBits, kFactoryKey, factory_trailer);

  for (uint8_t s = 0; s < CLASSIC_SECTOR_COUNT; ++s) {
    const uint8_t trailer = TrailerBlock(s);
    uint8_t key_b[6];
    if (!card_crypto::DiversifyClassic(div_key, uid, uid_len, s, 1, key_b)) {
      all_clean = false;
      if (++consecutive_fail >= 2) {
        LOGW("FactoryReset: card likely removed (key derivation), aborting");
        return ResetResult::kCardRemoved;
      }
      continue;
    }

    bool authed = cls.AuthenticateDataBlock(trailer, 'B', key_b, uid, uid_len);
    if (!authed) {
      if (!Reselect(cls)) {
        all_clean = false;
        if (++consecutive_fail >= 2) {
          LOGW("FactoryReset: card likely removed (reselect failed), aborting");
          return ResetResult::kCardRemoved;
        }
        continue;
      }
      authed = cls.AuthenticateDataBlock(trailer, 'B', kFactoryKey, uid, uid_len);
      if (!authed) {
        LOGW("FactoryReset: cannot authenticate sector %u trailer", s);
        all_clean = false;
        Reselect(cls);
        if (++consecutive_fail >= 2) {
          LOGW("FactoryReset: card likely removed, aborting");
          return ResetResult::kCardRemoved;
        }
        continue;
      }
      // Sector was already factory — nothing to write.
      consecutive_fail = 0;
      continue;
    }

    consecutive_fail = 0;

    if (!cls.WriteDataBlock(trailer, factory_trailer)) {
      LOGW("FactoryReset: trailer write failed on sector %u", s);
      all_clean = false;
    }
  }

  if (all_clean) LOGI("FactoryReset: card returned to factory state");
  return all_clean ? ResetResult::kOk : ResetResult::kPartial;
}

}  // namespace asys
