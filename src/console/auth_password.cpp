#define LOG_TAG "AUTH"

#include "console/auth_password.h"

#include <string.h>
#include <vector>

#include "config.h"
#include "util/crypto.h"
#include "util/log.h"

namespace asys::console::auth {

namespace {

constexpr size_t kSaltLen = 16;

std::string ComputeHashHex(const uint8_t* salt, const std::string& pw) {
  std::vector<uint8_t> buf;
  buf.reserve(kSaltLen + pw.size());
  buf.insert(buf.end(), salt, salt + kSaltLen);
  buf.insert(buf.end(), pw.begin(), pw.end());
  auto digest = crypto::Sha256(buf.data(), buf.size());
  return crypto::ToHex(digest.data(), digest.size());
}

}  // namespace

bool VerifyPassword(NvsStorage& store, const std::string& input) {
  std::string salt_hex, hash_hex;
  if (!store.GetString(nvs::NS_CONSOLE, "pw_salt", &salt_hex)) return false;
  if (!store.GetString(nvs::NS_CONSOLE, "pw_hash", &hash_hex)) return false;

  std::vector<uint8_t> salt;
  if (!crypto::FromHex(salt_hex, salt) || salt.size() != kSaltLen) return false;

  return crypto::ConstTimeEq(hash_hex, ComputeHashHex(salt.data(), input));
}

bool SetPassword(NvsStorage& store, const std::string& pw) {
  if (pw.empty()) return false;

  uint8_t salt[kSaltLen];
  crypto::RandomBytes(salt, sizeof(salt));

  const std::string salt_hex = crypto::ToHex(salt, sizeof(salt));
  const std::string hash_hex = ComputeHashHex(salt, pw);

  if (!store.PutString(nvs::NS_CONSOLE, "pw_salt", salt_hex)) return false;
  if (!store.PutString(nvs::NS_CONSOLE, "pw_hash", hash_hex)) return false;
  return true;
}

void EnsureDefaultPassword(NvsStorage& store) {
  std::string dummy;
  if (store.GetString(nvs::NS_CONSOLE, "pw_hash", &dummy)) return;
  SetPassword(store, ASYS_DEFAULT_CONSOLE_PW);
  LOGI("Console: default password set (%s) — change after first login",
       ASYS_DEFAULT_CONSOLE_PW);
}

}  // namespace asys::console::auth
