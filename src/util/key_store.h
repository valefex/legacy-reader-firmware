#pragma once
#include <cstdint>
#include "storage/nvs_storage.h"

namespace asys {

// NVS-backed access to card crypto keys. Keys are persisted as hex strings
// in NVS namespace NS_KEYS. Version fields use uint8.
class KeyStore {
 public:
  explicit KeyStore(NvsStorage& nvs) : nvs_(nvs) {}

  // --- Classic diversification key (16 bytes) ---
  bool GetClassicDivKey(uint8_t out[16]);
  bool PutClassicDivKey(const uint8_t key[16]);
  bool HasClassicDivKey();

  // --- Ultralight diversification key (16 bytes) ---
  bool GetUlDivKey(uint8_t out[16]);
  bool PutUlDivKey(const uint8_t key[16]);
  bool HasUlDivKey();

  // --- DESFire Application div key (current + prev, 16 bytes each) ---
  bool GetDfAppDivKey(uint8_t out[16]);
  bool PutDfAppDivKey(const uint8_t key[16]);
  bool HasDfAppDivKey();
  bool GetDfAppDivKeyPrev(uint8_t out[16]);
  bool PutDfAppDivKeyPrev(const uint8_t key[16]);
  bool HasDfAppDivKeyPrev();
  bool GetDfAppKeyVersion(uint8_t* out);
  bool PutDfAppKeyVersion(uint8_t ver);

  // --- DESFire PICC Master (current + prev, 16 bytes each) ---
  bool GetDfPiccDivKey(uint8_t out[16]);
  bool PutDfPiccDivKey(const uint8_t key[16]);
  bool HasDfPiccDivKey();
  bool GetDfPiccDivKeyPrev(uint8_t out[16]);
  bool PutDfPiccDivKeyPrev(const uint8_t key[16]);
  bool HasDfPiccDivKeyPrev();
  bool GetDfPiccKeyVersion(uint8_t* out);
  bool PutDfPiccKeyVersion(uint8_t ver);

  // --- Classic ECDSA secp128r1 signing keypair ---
  bool GetClassicSignPriv(uint8_t out[16]);
  bool PutClassicSignPriv(const uint8_t key[16]);
  bool DelClassicSignPriv();
  bool GetClassicSignPub(uint8_t out[32]);
  bool PutClassicSignPub(const uint8_t key[32]);
  bool HasClassicSignKeypair();

  // --- DESFire ECDSA P-256 signing keypair ---
  bool GetSigningPriv(uint8_t out[32]);
  bool PutSigningPriv(const uint8_t key[32]);
  bool DelSigningPriv();
  bool GetSigningPub(uint8_t out[65]);
  bool PutSigningPub(const uint8_t key[65]);
  bool HasSigningKeypair();
  bool EnsureSigningKeypair();

  // --- API key for MQTT authentication (32 bytes) ---
  bool GetApiKey(uint8_t out[32]);
  bool PutApiKey(const uint8_t key[32]);
  bool HasApiKey();

 private:
  NvsStorage& nvs_;
};

} // namespace asys
