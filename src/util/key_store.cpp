#define LOG_TAG "KEYS"

#include "key_store.h"
#include <cstring>
#include <string>
#include <vector>
#include "util/crypto.h"
#include "util/log.h"

namespace asys {

namespace {

constexpr const char* kClassicDivKey     = "cls_div_key";
constexpr const char* kUlDivKey          = "ul_div_key";
constexpr const char* kDfAppDivKey       = "df_app_key";
constexpr const char* kDfAppDivKeyPrev   = "df_app_key_p";
constexpr const char* kDfAppKeyVer       = "df_app_ver";
constexpr const char* kDfPiccDivKey      = "df_picc_div";
constexpr const char* kDfPiccDivKeyPrev  = "df_picc_div_p";
constexpr const char* kDfPiccKeyVer      = "df_picc_ver";
constexpr const char* kClsSignPriv       = "cls_s_priv";
constexpr const char* kClsSignPub        = "cls_s_pub";
constexpr const char* kSignPriv          = "sign_priv";
constexpr const char* kSignPub           = "sign_pub";
constexpr const char* kApiKey            = "api_key";

bool GetKey(NvsStorage& nvs, const char* name, uint8_t* out, size_t len) {
  std::string hex;
  if (!nvs.GetString(nvs::NS_KEYS, name, &hex)) return false;
  std::vector<uint8_t> bytes;
  if (!crypto::FromHex(hex, bytes) || bytes.size() != len) return false;
  std::memcpy(out, bytes.data(), len);
  return true;
}

bool PutKey(NvsStorage& nvs, const char* name, const uint8_t* key, size_t len) {
  return nvs.PutString(nvs::NS_KEYS, name, crypto::ToHex(key, len));
}

bool HasKey(NvsStorage& nvs, const char* name, size_t expected_hex_len) {
  std::string hex;
  if (!nvs.GetString(nvs::NS_KEYS, name, &hex)) return false;
  return hex.size() == expected_hex_len;
}

}  // namespace

// --- Classic ---

bool KeyStore::GetClassicDivKey(uint8_t out[16]) { return GetKey(nvs_, kClassicDivKey, out, 16); }
bool KeyStore::PutClassicDivKey(const uint8_t key[16]) { return PutKey(nvs_, kClassicDivKey, key, 16); }
bool KeyStore::HasClassicDivKey() { return HasKey(nvs_, kClassicDivKey, 32); }

// --- Ultralight ---

bool KeyStore::GetUlDivKey(uint8_t out[16]) { return GetKey(nvs_, kUlDivKey, out, 16); }
bool KeyStore::PutUlDivKey(const uint8_t key[16]) { return PutKey(nvs_, kUlDivKey, key, 16); }
bool KeyStore::HasUlDivKey() { return HasKey(nvs_, kUlDivKey, 32); }

// --- DESFire App ---

bool KeyStore::GetDfAppDivKey(uint8_t out[16]) { return GetKey(nvs_, kDfAppDivKey, out, 16); }
bool KeyStore::PutDfAppDivKey(const uint8_t key[16]) { return PutKey(nvs_, kDfAppDivKey, key, 16); }
bool KeyStore::HasDfAppDivKey() { return HasKey(nvs_, kDfAppDivKey, 32); }

bool KeyStore::GetDfAppDivKeyPrev(uint8_t out[16]) { return GetKey(nvs_, kDfAppDivKeyPrev, out, 16); }
bool KeyStore::PutDfAppDivKeyPrev(const uint8_t key[16]) { return PutKey(nvs_, kDfAppDivKeyPrev, key, 16); }
bool KeyStore::HasDfAppDivKeyPrev() { return HasKey(nvs_, kDfAppDivKeyPrev, 32); }

bool KeyStore::GetDfAppKeyVersion(uint8_t* out) { return nvs_.GetU8(nvs::NS_KEYS, kDfAppKeyVer, out); }
bool KeyStore::PutDfAppKeyVersion(uint8_t ver) { return nvs_.PutU8(nvs::NS_KEYS, kDfAppKeyVer, ver); }

// --- DESFire PICC Master ---

bool KeyStore::GetDfPiccDivKey(uint8_t out[16]) { return GetKey(nvs_, kDfPiccDivKey, out, 16); }
bool KeyStore::PutDfPiccDivKey(const uint8_t key[16]) { return PutKey(nvs_, kDfPiccDivKey, key, 16); }
bool KeyStore::HasDfPiccDivKey() { return HasKey(nvs_, kDfPiccDivKey, 32); }

bool KeyStore::GetDfPiccDivKeyPrev(uint8_t out[16]) { return GetKey(nvs_, kDfPiccDivKeyPrev, out, 16); }
bool KeyStore::PutDfPiccDivKeyPrev(const uint8_t key[16]) { return PutKey(nvs_, kDfPiccDivKeyPrev, key, 16); }
bool KeyStore::HasDfPiccDivKeyPrev() { return HasKey(nvs_, kDfPiccDivKeyPrev, 32); }

bool KeyStore::GetDfPiccKeyVersion(uint8_t* out) { return nvs_.GetU8(nvs::NS_KEYS, kDfPiccKeyVer, out); }
bool KeyStore::PutDfPiccKeyVersion(uint8_t ver) { return nvs_.PutU8(nvs::NS_KEYS, kDfPiccKeyVer, ver); }

// --- Classic Signing (secp128r1) ---

bool KeyStore::GetClassicSignPriv(uint8_t out[16]) { return GetKey(nvs_, kClsSignPriv, out, 16); }
bool KeyStore::PutClassicSignPriv(const uint8_t key[16]) { return PutKey(nvs_, kClsSignPriv, key, 16); }
bool KeyStore::DelClassicSignPriv() { return nvs_.Del(nvs::NS_KEYS, kClsSignPriv); }
bool KeyStore::GetClassicSignPub(uint8_t out[32]) { return GetKey(nvs_, kClsSignPub, out, 32); }
bool KeyStore::PutClassicSignPub(const uint8_t key[32]) { return PutKey(nvs_, kClsSignPub, key, 32); }
bool KeyStore::HasClassicSignKeypair() { return HasKey(nvs_, kClsSignPriv, 32) && HasKey(nvs_, kClsSignPub, 64); }

// --- DESFire Signing (P-256) ---

bool KeyStore::GetSigningPriv(uint8_t out[32]) { return GetKey(nvs_, kSignPriv, out, 32); }
bool KeyStore::PutSigningPriv(const uint8_t key[32]) { return PutKey(nvs_, kSignPriv, key, 32); }
bool KeyStore::DelSigningPriv() { return nvs_.Del(nvs::NS_KEYS, kSignPriv); }

bool KeyStore::GetSigningPub(uint8_t out[65]) { return GetKey(nvs_, kSignPub, out, 65); }
bool KeyStore::PutSigningPub(const uint8_t key[65]) { return PutKey(nvs_, kSignPub, key, 65); }

bool KeyStore::HasSigningKeypair() {
  return HasKey(nvs_, kSignPriv, 64) && HasKey(nvs_, kSignPub, 130);
}

bool KeyStore::EnsureSigningKeypair() {
  if (HasSigningKeypair()) return true;

  uint8_t priv[32];
  uint8_t pub[65];
  if (!crypto::EcdsaGenerateKeypair(priv, pub)) {
    LOGE("ECDSA keypair generation failed");
    return false;
  }
  if (!PutSigningPriv(priv) || !PutSigningPub(pub)) {
    LOGE("Failed to persist generated ECDSA keypair");
    return false;
  }
  LOGI("Generated fresh ECDSA P-256 signing keypair (persisted to NVS)");
  return true;
}

// --- API Key ---

bool KeyStore::GetApiKey(uint8_t out[32]) { return GetKey(nvs_, kApiKey, out, 32); }
bool KeyStore::PutApiKey(const uint8_t key[32]) { return PutKey(nvs_, kApiKey, key, 32); }
bool KeyStore::HasApiKey() { return HasKey(nvs_, kApiKey, 64); }

} // namespace asys
