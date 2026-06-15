#include "card_crypto.h"
#include <cstring>
#include <mbedtls/aes.h>
#include <mbedtls/sha256.h>

namespace asys { namespace card_crypto {

void ClassicSigHash(const uint8_t* uid, uint8_t uid_len, uint8_t out_hash[32]) {
  static const char kTag[] = "CLASSIC";
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts_ret(&ctx, 0);
  mbedtls_sha256_update_ret(&ctx, uid, uid_len);
  mbedtls_sha256_update_ret(&ctx, reinterpret_cast<const uint8_t*>(kTag), sizeof(kTag) - 1);
  mbedtls_sha256_finish_ret(&ctx, out_hash);
  mbedtls_sha256_free(&ctx);
}

void DesfireSigHash(const uint8_t* uid, uint8_t uid_len, uint8_t out_hash[32]) {
  static const char kTag[] = "DESFIRE";
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts_ret(&ctx, 0);
  mbedtls_sha256_update_ret(&ctx, uid, uid_len);
  mbedtls_sha256_update_ret(&ctx, reinterpret_cast<const uint8_t*>(kTag), sizeof(kTag) - 1);
  mbedtls_sha256_finish_ret(&ctx, out_hash);
  mbedtls_sha256_free(&ctx);
}

// AES-CMAC subkey K1 derivation per RFC 4493 (single-block path).
static void DeriveK1(mbedtls_aes_context& ctx, uint8_t k1[16]) {
  uint8_t L[16] = {0};
  mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, L, L);

  uint8_t msb = L[0] & 0x80;
  for (int i = 0; i < 15; ++i) k1[i] = (uint8_t)((L[i] << 1) | (L[i + 1] >> 7));
  k1[15] = (uint8_t)(L[15] << 1);
  if (msb) k1[15] ^= 0x87;
}

// Core AES-CMAC over a single 16-byte input block. Returns full 16-byte tag.
static bool CmacBlock(const uint8_t master_key[16], const uint8_t input[16], uint8_t out[16]) {
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  if (mbedtls_aes_setkey_enc(&ctx, master_key, 128) != 0) {
    mbedtls_aes_free(&ctx);
    return false;
  }

  uint8_t k1[16];
  DeriveK1(ctx, k1);

  uint8_t block[16];
  for (int i = 0; i < 16; ++i) block[i] = input[i] ^ k1[i];

  int rc = mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, block, out);
  mbedtls_aes_free(&ctx);
  return rc == 0;
}

bool DiversifyClassic(const uint8_t master_key[16],
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t sector, uint8_t key_type,
                      uint8_t out[6]) {
  if (!master_key || !uid || !out) return false;
  if (uid_len != 4 && uid_len != 7) return false;
  if (key_type > 1) return false;

  uint8_t input[16] = {0};
  std::memcpy(input, uid, uid_len);
  input[uid_len]     = sector;
  input[uid_len + 1] = key_type;

  uint8_t cmac[16];
  if (!CmacBlock(master_key, input, cmac)) return false;
  std::memcpy(out, cmac, 6);
  return true;
}

bool DiversifyUltralight(const uint8_t master_key[16],
                         const uint8_t* uid, uint8_t uid_len,
                         uint8_t out_pwd[4], uint8_t out_pack[2]) {
  if (!master_key || !uid || !out_pwd || !out_pack) return false;
  if (uid_len != 7) return false;

  uint8_t input[16] = {0};
  std::memcpy(input, uid, uid_len);
  input[uid_len] = 0x55;

  uint8_t cmac[16];
  if (!CmacBlock(master_key, input, cmac)) return false;
  std::memcpy(out_pwd, cmac, 4);
  std::memcpy(out_pack, cmac + 4, 2);
  return true;
}

bool DiversifyDESFire(const uint8_t master_key[16],
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t key_slot,
                      uint8_t out_key[16]) {
  if (!master_key || !uid || !out_key) return false;
  if (uid_len != 4 && uid_len != 7) return false;

  uint8_t input[16] = {0};
  std::memcpy(input, uid, uid_len);
  input[uid_len] = key_slot;

  return CmacBlock(master_key, input, out_key);
}

}} // namespace asys::card_crypto
