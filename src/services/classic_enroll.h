#pragma once

#include <cstdint>

class Pn532Wrapper;

namespace asys {

class KeyStore;

enum class EnrollState {
  kFreshEnrolled,           // Card had factory keys (FF*6); full enrollment ran
  kAlreadyEnrolled,         // All sectors diversified and signature verified
  kAlreadyEnrolledBadSig,   // Diversified key worked but signature did not verify (even after re-write)
  kRecoveredPartial,        // Card was half-enrolled (mix of div + factory or bad sig); completed now
  kAuthFailed,              // ≥1 sector authenticated with neither factory nor div key → unknown / foreign
  kPN532Error,              // Hardware error during auth or write
  kKeyStoreUnavailable,     // Diversification key or signing keypair missing in KeyStore
};

const char* EnrollStateToString(EnrollState s);

// High-level MIFARE Classic enrollment and recovery operations.
// Owns no card state — caller passes UID per operation; PN532 must currently
// have that card selected (i.e., called right after `CardHandler` fires).
class ClassicEnroller {
 public:
  ClassicEnroller(Pn532Wrapper& nfc, KeyStore& key_store);

  // Personalize a card: write diversified keys + access bits to sectors 1..15
  // and write the ECDSA signature to the signature blocks. Smart-detects an
  // already-enrolled card via a Key A auth probe on sector 1.
  EnrollState Enroll(const uint8_t* uid, uint8_t uid_len);

  // Read the 32-byte secp128r1 signature from sector 1. Authenticates with
  // diversified Key A. Returns false on auth or read failure.
  bool ReadSignature(const uint8_t* uid, uint8_t uid_len, uint8_t out_sig[32]);

  // Reads signature + verifies it against the stored public key for this UID.
  bool VerifySignature(const uint8_t* uid, uint8_t uid_len);

  enum class ResetResult { kOk, kCardRemoved, kPartial };

  // Reset all sectors 1..15 back to factory default keys (FF*6) and clear the
  // signature blocks. Best-effort: a sector that already has factory keys is
  // a no-op.
  ResetResult FactoryReset(const uint8_t* uid, uint8_t uid_len);

 private:
  Pn532Wrapper& nfc_;
  KeyStore&     key_store_;
};

}  // namespace asys
