#pragma once
#include <stddef.h>
#include <stdint.h>
#include <array>
#include <string>
#include <vector>

namespace asys { namespace crypto {

// SHA-256
std::array<uint8_t,32> Sha256(const void* data, size_t len);

// Hex helpers
std::string ToHex(const uint8_t* data, size_t len);
bool FromHex(const std::string& hex, std::vector<uint8_t>& out);

// Random bytes (ESP32 hardware RNG)
void RandomBytes(uint8_t* dst, size_t len);

// Constant-time string comparison (expects equal length)
bool ConstTimeEq(const std::string& a, const std::string& b);

// --- ECDSA secp128r1 (custom curve via mbedtls) ---
// 64-bit security. Classic-only: 32B sig fits in one sector.
// Priv=16B, Pub=32B (x||y raw), Sig=32B (r||s).
bool Secp128r1GenerateKeypair(uint8_t priv_out[16], uint8_t pub_out[32]);
bool Secp128r1Sign(const uint8_t priv[16], const uint8_t hash[32], uint8_t sig_out[32]);
bool Secp128r1Verify(const uint8_t pub[32], const uint8_t hash[32], const uint8_t sig[32]);
bool Secp128r1PubFromPriv(const uint8_t priv[16], uint8_t pub_out[32]);

// --- ECDSA P-256 ---

// Generate a fresh P-256 keypair.
//   priv_out: 32 bytes (scalar d)
//   pub_out:  65 bytes uncompressed point: 0x04 || X(32) || Y(32)
bool EcdsaGenerateKeypair(uint8_t priv_out[32], uint8_t pub_out[65]);

// Derive uncompressed P-256 public key from a 32-byte private key scalar.
bool EcdsaPubFromPriv(const uint8_t priv[32], uint8_t pub_out[65]);

// Sign a 32-byte message digest with a 32-byte P-256 private key.
//   sig_out: 64 bytes raw r || s
bool EcdsaSign(const uint8_t priv[32], const uint8_t hash[32], uint8_t sig_out[64]);

// Verify a raw 64-byte ECDSA-P256 signature (r || s) against a 32-byte digest
// using a 65-byte uncompressed public key.
bool EcdsaVerify(const uint8_t pub[65], const uint8_t hash[32], const uint8_t sig[64]);

}} // namespace asys::crypto
