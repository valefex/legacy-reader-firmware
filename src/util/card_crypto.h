#pragma once
#include <cstdint>

namespace asys { namespace card_crypto {

// Derive a 6-byte MIFARE Classic sector key via AES-CMAC.
// CMAC input: uid || sector || key_type || zero-pad to 16B.
bool DiversifyClassic(const uint8_t master_key[16],
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t sector, uint8_t key_type,
                      uint8_t out[6]);

// Derive Ultralight PWD (4B) + PACK (2B) via AES-CMAC.
// CMAC input: uid || 0x55 || zero-pad to 16B.
bool DiversifyUltralight(const uint8_t master_key[16],
                         const uint8_t* uid, uint8_t uid_len,
                         uint8_t out_pwd[4], uint8_t out_pack[2]);

// Derive a 16-byte DESFire AES key via AES-CMAC (full output).
// CMAC input: uid || key_slot || zero-pad to 16B.
// Used for both App keys (slots 0/1/2) and PICC key (slot 0x00 with picc_div_key).
bool DiversifyDESFire(const uint8_t master_key[16],
                      const uint8_t* uid, uint8_t uid_len,
                      uint8_t key_slot,
                      uint8_t out_key[16]);

// SHA-256(uid || "CLASSIC") — message hash for Classic card ECDSA signature.
void ClassicSigHash(const uint8_t* uid, uint8_t uid_len, uint8_t out_hash[32]);

// SHA-256(uid || "DESFIRE") — message hash for DESFire card ECDSA signature.
void DesfireSigHash(const uint8_t* uid, uint8_t uid_len, uint8_t out_hash[32]);

}} // namespace asys::card_crypto
