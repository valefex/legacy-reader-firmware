#pragma once

#include <cstdint>

class Pn532Wrapper;

namespace asys {

class KeyStore;

enum class DesfireEnrollState {
  kFreshEnrolled,           // Card had factory PICC MK (2TDEA all-zero); full enrollment ran
  kAlreadyEnrolled,         // App + signature verified against current keys
  kAlreadyEnrolledBadSig,   // App present and Read-Key auth worked, but signature did not verify
  kMigratedFromPrev,        // Card had previous-version keys; rotated up to current
  kAuthFailed,              // PICC MK didn't match current/prev/default → foreign card
  kPN532Error,              // Hardware / lib error mid-flight
  kKeyStoreUnavailable,     // Required key (div_app, div_picc, sign_priv) missing
};

const char* DesfireEnrollStateToString(DesfireEnrollState s);

// High-level MIFARE DESFire enrollment and reset operations.
// Owns no card state — caller passes UID; PN532 must currently have the card
// activated (i.e., called right after CardHandler fires OnCardPresent).
//
// All steps are idempotent: re-running Enroll() on a half-enrolled card
// detects the partial state via on-card key versions / app list / file list
// and continues from there. The exact state machine and the reasoning for
// each step are documented inline in desfire_enroll.cpp.
class DesfireEnroller {
 public:
  DesfireEnroller(Pn532Wrapper& nfc, KeyStore& key_store);

  // Run the enrollment state machine on the currently-activated card.
  DesfireEnrollState Enroll(const uint8_t* uid, uint8_t uid_len);

  // Authenticate to App with diversified Read Key and read the 64-byte
  // P-256 ECDSA signature from File 0. Returns false on auth or read failure.
  bool ReadSignature(const uint8_t* uid, uint8_t uid_len, uint8_t out_sig[64]);

  // Read + verify signature against the stored public key for this UID.
  bool VerifySignature(const uint8_t* uid, uint8_t uid_len);

  enum class ResetResult { kOk, kAuthFailed, kPN532Error, kKeyStoreUnavailable };

  // Delete production app and rotate PICC MK back to 2TDEA default.
  ResetResult FactoryReset(const uint8_t* uid, uint8_t uid_len);

 private:
  Pn532Wrapper& nfc_;
  KeyStore&     key_store_;
};

}  // namespace asys
