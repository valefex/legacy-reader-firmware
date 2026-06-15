#define LOG_TAG "DF_ENROLL"

#include "services/desfire_enroll.h"

#include <cstring>

#include "hal/pn532_wrapper.h"
#include "services/card_params.h"
#include "util/card_crypto.h"
#include "util/crypto.h"
#include "util/key_store.h"
#include "util/log.h"

namespace asys {

namespace {

// Production App layout — referenced everywhere below.
//   AID  0x000001
//   Key 0 = App Master (only Enrollment + admin ops touch this)
//   Key 1 = Read       (daily access flow auths as this)
//   Key 2 = Write      (only Enrollment writes the signature with this)
//   File 0 = BackupDataFile, 64 bytes
//            [0..63]  = P-256 ECDSA signature (r||s, 32+32 bytes)
//   Sig keypair: sign_priv/sign_pub (P-256). Separate from Classic's
//   cls_sign_priv/pub (secp128r1) — Classic's 32-byte sig has to fit in 2
//   MIFARE blocks, DESFire's 64-byte file lets us use a bigger curve.
// KS bits picked so each App key can be changed with its own auth
// (KS_CHANGE_KEY_WITH_TARGETED_KEY) — keeps enrollment simple: auth slot, change
// slot, repeat. KS_LISTING_WITHOUT_MK lets the dev menu inspect the app without
// auth. KS_CONFIGURATION_CHANGEABLE stays on so we are never permanently locked.
constexpr uint8_t kAppKS = KS_ALLOW_CHANGE_MK            // 0x01
                         | KS_LISTING_WITHOUT_MK         // 0x02
                         | KS_CONFIGURATION_CHANGEABLE   // 0x08
                         | KS_CHANGE_KEY_WITH_TARGETED_KEY; // 0xE0
constexpr uint8_t kAppKeyCount = 3;

// File 0 access: Read=Key1, Write=Key2, R/W=Key2, ChangeAR=Key0.
// CommMode=Enciphered would require the whole session to be in full
// secure messaging mode; we use Plain because the payload (ECDSA sig) is
// already integrity-protected by its own signature.
DESFireFilePermissions BuildFilePermissions() {
  DESFireFilePermissions p;
  p.e_ReadAccess         = AR_KEY1;
  p.e_WriteAccess        = AR_KEY2;
  p.e_ReadAndWriteAccess = AR_KEY2;
  p.e_ChangeAccess       = AR_KEY0;
  return p;
}

// Build an AES wrapper around 16 key bytes + version, ready to hand to the
// PN532 lib's Authenticate / ChangeKey methods.
bool MakeAesKey(const uint8_t bytes[16], uint8_t version, AES& out) {
  return out.SetKeyData(bytes, 16, version);
}

bool DeriveAppSlot(const uint8_t app_div_master[16],
                   const uint8_t* uid, uint8_t uid_len,
                   uint8_t slot, uint8_t version, AES& out) {
  uint8_t derived[16];
  if (!card_crypto::DiversifyDESFire(app_div_master, uid, uid_len, slot, derived))
    return false;
  return MakeAesKey(derived, version, out);
}

bool DerivePicc(const uint8_t picc_div_master[16],
                const uint8_t* uid, uint8_t uid_len,
                uint8_t version, AES& out) {
  uint8_t derived[16];
  // PICC MK uses slot byte 0x00 per the card_crypto convention.
  if (!card_crypto::DiversifyDESFire(picc_div_master, uid, uid_len, 0x00, derived))
    return false;
  return MakeAesKey(derived, version, out);
}

bool AppIsPresent(Desfire& df) {
  uint32_t aids[28] = {0};
  uint8_t count = 0;
  if (!df.GetApplicationIDs(aids, &count)) return false;
  for (uint8_t i = 0; i < count; ++i) {
    if (aids[i] == DESFIRE_APP_ID) return true;
  }
  return false;
}

bool FileIsPresent(Desfire& df, uint8_t file_id) {
  uint8_t file_ids[32] = {0};
  uint8_t count = 0;
  if (!df.GetFileIDs(file_ids, &count)) return false;
  for (uint8_t i = 0; i < count; ++i) {
    if (file_ids[i] == file_id) return true;
  }
  return false;
}

// State detection at PICC level: read the current PICC MK version and
// classify against KeyStore's current / prev. All ops here work without
// auth (KS_LISTING_WITHOUT_MK default on fresh PICC).
enum class PiccPhase { kFresh, kCurrent, kPrev, kForeign, kError };

PiccPhase ClassifyPicc(Desfire& df, KeyStore& ks) {
  if (!df.SelectApplication(0x000000)) return PiccPhase::kError;

  uint8_t card_ver = 0;
  if (!df.GetKeyVersion(0, &card_ver)) return PiccPhase::kError;

  uint8_t want_cur = 0, want_prev = 0;
  const bool has_cur  = ks.GetDfPiccKeyVersion(&want_cur);
  const bool has_prev = ks.HasDfPiccDivKeyPrev() && ks.GetDfPiccKeyVersion(&want_prev);

  // Fresh DESFire: PICC MK is 2TDEA all-zero, GetKeyVersion returns 0.
  // (Our `want_cur` should be != 0 by convention — set when KeyStore is
  // provisioned. If KeyStore is misconfigured at 0, callers will hit
  // kKeyStoreUnavailable elsewhere.)
  if (card_ver == 0) return PiccPhase::kFresh;
  if (has_cur  && card_ver == want_cur)  return PiccPhase::kCurrent;
  if (has_prev && card_ver == want_prev) return PiccPhase::kPrev;
  return PiccPhase::kForeign;
}

const char* PhaseName(PiccPhase p) {
  switch (p) {
    case PiccPhase::kFresh:   return "fresh";
    case PiccPhase::kCurrent: return "current";
    case PiccPhase::kPrev:    return "prev";
    case PiccPhase::kForeign: return "foreign";
    case PiccPhase::kError:   return "error";
  }
  return "?";
}

void LogKeyChange(const char* what, uint8_t old_ver, uint8_t new_ver, const uint8_t* prefix4) {
  LOGI("%s: v%u -> v%u  prefix=%02X%02X%02X%02X",
       what, old_ver, new_ver, prefix4[0], prefix4[1], prefix4[2], prefix4[3]);
}

}  // namespace

const char* DesfireEnrollStateToString(DesfireEnrollState s) {
  switch (s) {
    case DesfireEnrollState::kFreshEnrolled:         return "FreshEnrolled";
    case DesfireEnrollState::kAlreadyEnrolled:       return "AlreadyEnrolled";
    case DesfireEnrollState::kAlreadyEnrolledBadSig: return "AlreadyEnrolledBadSignature";
    case DesfireEnrollState::kMigratedFromPrev:      return "MigratedFromPrev";
    case DesfireEnrollState::kAuthFailed:            return "AuthFailed";
    case DesfireEnrollState::kPN532Error:            return "PN532Error";
    case DesfireEnrollState::kKeyStoreUnavailable:   return "KeyStoreUnavailable";
  }
  return "Unknown";
}

DesfireEnroller::DesfireEnroller(Pn532Wrapper& nfc, KeyStore& key_store)
    : nfc_(nfc), key_store_(key_store) {}

DesfireEnrollState DesfireEnroller::Enroll(const uint8_t* uid, uint8_t uid_len) {
  // ---- KeyStore pre-flight ----
  uint8_t app_div[16], picc_div[16], picc_div_prev[16];
  uint8_t sign_priv[32];   // P-256 priv (sign_priv slot, dedicated to DESFire)
  if (!key_store_.GetDfAppDivKey(app_div)) {
    LOGW("Enroll: no df_app_div_key");
    return DesfireEnrollState::kKeyStoreUnavailable;
  }
  if (!key_store_.GetDfPiccDivKey(picc_div)) {
    LOGW("Enroll: no df_picc_div_key");
    return DesfireEnrollState::kKeyStoreUnavailable;
  }
  if (!key_store_.GetSigningPriv(sign_priv)) {
    LOGW("Enroll: no DESFire signing private key (sign_priv / P-256)");
    return DesfireEnrollState::kKeyStoreUnavailable;
  }
  const bool has_prev = key_store_.HasDfPiccDivKeyPrev()
                        && key_store_.GetDfPiccDivKeyPrev(picc_div_prev);
  uint8_t app_ver = 0, picc_ver = 0, picc_ver_prev = 0;
  key_store_.GetDfAppKeyVersion(&app_ver);
  key_store_.GetDfPiccKeyVersion(&picc_ver);
  // (no separate slot for prev picc version; assume monotone +1 below if needed)
  if (has_prev && picc_ver > 0) picc_ver_prev = picc_ver - 1;

  Desfire& df = nfc_.desfire();

  // ============== S1 — State detection (no auth required) ==============
  // GetKeyVersion + GetApplicationIDs let us read the card's state without
  // burning an auth probe. We classify into one of four phases and branch.
  PiccPhase phase = ClassifyPicc(df, key_store_);
  const bool app_present = (phase == PiccPhase::kCurrent || phase == PiccPhase::kPrev)
                           ? AppIsPresent(df) : false;
  LOGI("S1: phase=%s app=%s", PhaseName(phase), app_present ? "present" : "missing");

  if (phase == PiccPhase::kError)   return DesfireEnrollState::kPN532Error;
  if (phase == PiccPhase::kForeign) return DesfireEnrollState::kAuthFailed;

  bool did_fresh_setup = false;
  bool did_migration   = false;

  // ============== S2 — PICC MK rotation / type-change ==============
  if (phase == PiccPhase::kFresh) {
    // S2_fresh: PICC MK 2TDEA all-zero -> AES diversified.
    // Elmü's ChangeKey at PICC level OR's the new key type tag into key_no,
    // so a 2TDEA->AES type change is handled by passing an AES new key.
    AES new_picc_aes;
    if (!DerivePicc(picc_div, uid, uid_len, picc_ver, new_picc_aes))
      return DesfireEnrollState::kPN532Error;

    if (!df.Authenticate(0, &df.DES2_DEFAULT_KEY)) {
      LOGW("S2_fresh: AuthISO(0) with 2TDEA default failed");
      return DesfireEnrollState::kAuthFailed;
    }
    // pi_CurKey is ignored for same-key change (slot 0 == authenticated slot 0).
    if (!df.ChangeKey(0, &new_picc_aes, &df.DES2_DEFAULT_KEY)) {
      LOGE("S2_fresh: ChangeKey PICC 2TDEA->AES failed");
      return DesfireEnrollState::kPN532Error;
    }
    LogKeyChange("S2 PICC MK 2TDEA->AES", 0, picc_ver, new_picc_aes.Data());
    did_fresh_setup = true;
  } else if (phase == PiccPhase::kPrev) {
    // S2_migrate: PICC MK prev AES -> current AES.
    AES old_picc, new_picc;
    if (!DerivePicc(picc_div_prev, uid, uid_len, picc_ver_prev, old_picc) ||
        !DerivePicc(picc_div,      uid, uid_len, picc_ver,      new_picc))
      return DesfireEnrollState::kPN532Error;
    if (!df.Authenticate(0, &old_picc)) {
      LOGW("S2_migrate: auth with prev PICC MK failed");
      return DesfireEnrollState::kAuthFailed;
    }
    if (!df.ChangeKey(0, &new_picc, &old_picc)) {
      LOGE("S2_migrate: ChangeKey PICC prev->cur failed");
      return DesfireEnrollState::kPN532Error;
    }
    LogKeyChange("S2 PICC MK rotate", picc_ver_prev, picc_ver, new_picc.Data());
    did_migration = true;
  }
  // phase == kCurrent: nothing to do at S2.

  // Re-auth with new PICC MK so subsequent ops at PICC level work.
  AES picc_now;
  if (!DerivePicc(picc_div, uid, uid_len, picc_ver, picc_now))
    return DesfireEnrollState::kPN532Error;
  if (!df.Authenticate(0, &picc_now)) {
    LOGE("S2 post: re-auth with current PICC MK failed");
    return DesfireEnrollState::kPN532Error;
  }

  // ============== S3 — Create production App if missing ==============
  if (!app_present) {
    if (!df.CreateApplication(DESFIRE_APP_ID,
                              (DESFireKeySettings)kAppKS,
                              kAppKeyCount,
                              DF_KEY_AES)) {
      LOGE("S3: CreateApplication 0x%06lX failed", (unsigned long)DESFIRE_APP_ID);
      return DesfireEnrollState::kPN532Error;
    }
    LOGI("S3: App 0x%06lX created (3 AES keys, KS=0x%02X)",
         (unsigned long)DESFIRE_APP_ID, kAppKS);
  } else {
    LOGI("S3: App 0x%06lX already present", (unsigned long)DESFIRE_APP_ID);
  }

  // ============== S4 — Personalize App keys (idempotent per slot) ==============
  // Order: slots 1 and 2 first, slot 0 (Master) last. If we changed Master
  // first, KS_CHANGE_KEY_WITH_TARGETED_KEY would still let us continue, but
  // doing 1+2 first keeps the auth trail "default all the way" for as long
  // as possible — simpler to reason about on partial re-runs.
  if (!df.SelectApplication(DESFIRE_APP_ID)) {
    LOGE("S4: SelectApplication failed");
    return DesfireEnrollState::kPN532Error;
  }

  const uint8_t kSlotOrder[3] = { 1, 2, 0 };
  for (uint8_t i = 0; i < 3; ++i) {
    const uint8_t slot = kSlotOrder[i];
    AES target;
    if (!DeriveAppSlot(app_div, uid, uid_len, slot, app_ver, target)) {
      LOGE("S4: derive failed for slot %u", slot);
      return DesfireEnrollState::kPN532Error;
    }
    // Try auth with target: if it works the slot is already personalized.
    if (df.Authenticate(slot, &target)) {
      LOGI("S4: slot %u already at v%u (skipped)", slot, app_ver);
      continue;
    }
    // Else: auth with default zero-key and change to target.
    if (!df.Authenticate(slot, &df.AES_DEFAULT_KEY)) {
      LOGW("S4: slot %u neither default nor target auth worked", slot);
      return DesfireEnrollState::kAuthFailed;
    }
    if (!df.ChangeKey(slot, &target, &df.AES_DEFAULT_KEY)) {
      LOGE("S4: ChangeKey slot %u failed", slot);
      return DesfireEnrollState::kPN532Error;
    }
    LogKeyChange(("S4 slot " + std::to_string(slot)).c_str(),
                 0, app_ver, target.Data());
  }

  // ============== S5 — Create signature file if missing ==============
  // BackupDataFile so a card-pull between WriteData and CommitTransaction
  // leaves the primary copy untouched. Re-enroll just writes+commits again.
  // Need App Master auth to create the file (default app KS).
  AES app_master;
  if (!DeriveAppSlot(app_div, uid, uid_len, 0, app_ver, app_master))
    return DesfireEnrollState::kPN532Error;
  if (!df.Authenticate(0, &app_master)) {
    LOGE("S5: auth App Master failed");
    return DesfireEnrollState::kPN532Error;
  }
  if (!FileIsPresent(df, DESFIRE_FILE_ID)) {
    DESFireFilePermissions perms = BuildFilePermissions();
    if (!df.CreateBackupDataFile(DESFIRE_FILE_ID, &perms, DESFIRE_FILE_SIZE)) {
      LOGE("S5: CreateBackupDataFile failed");
      return DesfireEnrollState::kPN532Error;
    }
    LOGI("S5: File %u (BackupDataFile, %uB) created",
         DESFIRE_FILE_ID, DESFIRE_FILE_SIZE);
  } else {
    LOGI("S5: File %u already present", DESFIRE_FILE_ID);
  }

  // ============== S6 — Write signature + commit ==============
  uint8_t sig_hash[32];
  card_crypto::DesfireSigHash(uid, uid_len, sig_hash);
  uint8_t payload[DESFIRE_FILE_SIZE] = {0};
  static_assert(DESFIRE_FILE_SIZE == 64,
                "P-256 sig is 64 bytes — File 0 must be exactly that big");
  if (!crypto::EcdsaSign(sign_priv, sig_hash, payload)) {
    LOGE("S6: P-256 sign failed");
    return DesfireEnrollState::kPN532Error;
  }

  AES write_key;
  if (!DeriveAppSlot(app_div, uid, uid_len, 2, app_ver, write_key))
    return DesfireEnrollState::kPN532Error;
  if (!df.Authenticate(2, &write_key)) {
    LOGE("S6: auth Write Key failed");
    return DesfireEnrollState::kPN532Error;
  }
  if (!df.WriteFileData(DESFIRE_FILE_ID, 0, DESFIRE_FILE_SIZE, payload)) {
    LOGE("S6: WriteFileData failed");
    return DesfireEnrollState::kPN532Error;
  }
  if (!df.CommitTransaction()) {
    LOGE("S6: CommitTransaction failed");
    return DesfireEnrollState::kPN532Error;
  }
  LOGI("S6: Signature written + committed");

  if (did_fresh_setup) return DesfireEnrollState::kFreshEnrolled;
  if (did_migration)   return DesfireEnrollState::kMigratedFromPrev;
  return DesfireEnrollState::kAlreadyEnrolled;
}

bool DesfireEnroller::ReadSignature(const uint8_t* uid, uint8_t uid_len,
                                    uint8_t out_sig[64]) {
  uint8_t app_div[16];
  if (!key_store_.GetDfAppDivKey(app_div)) return false;
  uint8_t app_ver = 0;
  key_store_.GetDfAppKeyVersion(&app_ver);

  Desfire& df = nfc_.desfire();
  if (!df.SelectApplication(DESFIRE_APP_ID)) return false;

  AES read_key;
  if (!DeriveAppSlot(app_div, uid, uid_len, 1, app_ver, read_key)) return false;
  if (!df.Authenticate(1, &read_key)) return false;

  if (!df.ReadFileData(DESFIRE_FILE_ID, 0, DESFIRE_FILE_SIZE, out_sig))
    return false;
  return true;
}

bool DesfireEnroller::VerifySignature(const uint8_t* uid, uint8_t uid_len) {
  uint8_t pub[65];
  if (!key_store_.GetSigningPub(pub)) {
    LOGW("VerifySignature: no DESFire signing pub key (sign_pub)");
    return false;
  }
  uint8_t sig[64];
  if (!ReadSignature(uid, uid_len, sig)) return false;
  uint8_t hash[32];
  card_crypto::DesfireSigHash(uid, uid_len, hash);
  return crypto::EcdsaVerify(pub, hash, sig);
}

DesfireEnroller::ResetResult DesfireEnroller::FactoryReset(const uint8_t* uid,
                                                            uint8_t uid_len) {
  uint8_t picc_div[16], picc_div_prev[16];
  if (!key_store_.GetDfPiccDivKey(picc_div)) return ResetResult::kKeyStoreUnavailable;
  const bool has_prev = key_store_.HasDfPiccDivKeyPrev()
                        && key_store_.GetDfPiccDivKeyPrev(picc_div_prev);
  uint8_t picc_ver = 0, picc_ver_prev = 0;
  key_store_.GetDfPiccKeyVersion(&picc_ver);
  if (has_prev && picc_ver > 0) picc_ver_prev = picc_ver - 1;

  Desfire& df = nfc_.desfire();
  if (!df.SelectApplication(0x000000)) return ResetResult::kPN532Error;

  // Try auth with current, then prev, then default (in case of half-reset card).
  AES picc_aes;
  bool authed = false;
  if (DerivePicc(picc_div, uid, uid_len, picc_ver, picc_aes)
      && df.Authenticate(0, &picc_aes)) {
    authed = true;
  } else if (has_prev
             && DerivePicc(picc_div_prev, uid, uid_len, picc_ver_prev, picc_aes)
             && df.Authenticate(0, &picc_aes)) {
    authed = true;
  } else if (df.Authenticate(0, &df.DES2_DEFAULT_KEY)) {
    LOGI("FactoryReset: PICC was already at 2TDEA default");
    return ResetResult::kOk;  // Nothing to do.
  }
  if (!authed) {
    LOGW("FactoryReset: no PICC MK matched (foreign card)");
    return ResetResult::kAuthFailed;
  }

  if (!df.DeleteApplicationIfExists(DESFIRE_APP_ID)) {
    LOGE("FactoryReset: DeleteApplication failed");
    return ResetResult::kPN532Error;
  }
  LOGI("FactoryReset: App 0x%06lX deleted", (unsigned long)DESFIRE_APP_ID);

  // Reset PICC MK back to 2TDEA default. ChangeKey at PICC level handles the
  // type-change-back via the new key's type tag (2TDEA = 0x00, so key_no
  // stays 0).
  if (!df.ChangeKey(0, &df.DES2_DEFAULT_KEY, &picc_aes)) {
    LOGE("FactoryReset: ChangeKey PICC AES->2TDEA failed");
    return ResetResult::kPN532Error;
  }
  LOGI("FactoryReset: PICC MK AES->2TDEA default");
  return ResetResult::kOk;
}

}  // namespace asys
