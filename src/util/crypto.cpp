#include "util/crypto.h"
#include <cstring>
#include <mbedtls/ecdsa.h>
#include <mbedtls/ecp.h>
#include <mbedtls/sha256.h>
#include <esp_system.h>   // esp_random

namespace asys { namespace crypto {

std::array<uint8_t,32> Sha256(const void* data, size_t len) {
  std::array<uint8_t,32> out{};
  // mbedTLS: 0 = ok; last arg 0 => SHA-256 (not SHA-224)
  mbedtls_sha256_ret(static_cast<const unsigned char*>(data), len, out.data(), 0);
  return out;
}

std::string ToHex(const uint8_t* data, size_t len) {
  static const char* kHex = "0123456789abcdef";
  std::string s;
  s.resize(len * 2);
  for (size_t i = 0; i < len; ++i) {
    s[2*i]   = kHex[(data[i] >> 4) & 0xF];
    s[2*i+1] = kHex[(data[i]     ) & 0xF];
  }
  return s;
}

bool FromHex(const std::string& hex, std::vector<uint8_t>& out) {
  if (hex.size() % 2 != 0) return false;
  out.resize(hex.size()/2);
  auto hexval = [](char c)->int{
    if (c>='0'&&c<='9') return c-'0';
    if (c>='a'&&c<='f') return c-'a'+10;
    if (c>='A'&&c<='F') return c-'A'+10;
    return -1;
  };
  for (size_t i=0;i<out.size();++i) {
    int hi = hexval(hex[2*i]);
    int lo = hexval(hex[2*i+1]);
    if (hi<0 || lo<0) return false;
    out[i] = static_cast<uint8_t>((hi<<4)|lo);
  }
  return true;
}

void RandomBytes(uint8_t* dst, size_t len) {
  while (len) {
    uint32_t r = esp_random();
    size_t take = len < 4 ? len : 4;
    for (size_t i=0;i<take;++i) dst[i] = (uint8_t)(r >> (i*8));
    dst  += take;
    len  -= take;
  }
}

bool ConstTimeEq(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char diff = 0;
  for (size_t i=0;i<a.size();++i)
    diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  return diff == 0;
}

namespace {

int RngCallback_(void*, unsigned char* buf, size_t len) {
  while (len) {
    uint32_t r = esp_random();
    size_t take = len < 4 ? len : 4;
    std::memcpy(buf, &r, take);
    buf += take;
    len -= take;
  }
  return 0;
}

}  // namespace

// --- ECDSA secp128r1 (SEC 2 v2, custom curve) ---
// 64-bit security level — acceptable for Classic legacy tier where the real
// protection comes from the enrollment/reader asymmetry, not the curve strength.

namespace {

// SEC 2 v2 secp128r1: y^2 = x^3 + ax + b (mod p), p = 2^128 - 2^97 - 1
static const uint8_t kSecp128r1P[] = {
    0xFF, 0xFF, 0xFF, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint8_t kSecp128r1A[] = {
    0xFF, 0xFF, 0xFF, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC};
static const uint8_t kSecp128r1B[] = {
    0xE8, 0x75, 0x79, 0xC1, 0x10, 0x79, 0xF4, 0x3D,
    0xD8, 0x24, 0x99, 0x3C, 0x2C, 0xEE, 0x5E, 0xD3};
static const uint8_t kSecp128r1Gx[] = {
    0x16, 0x1F, 0xF7, 0x52, 0x8B, 0x89, 0x9B, 0x2D,
    0x0C, 0x28, 0x60, 0x7C, 0xA5, 0x2C, 0x5B, 0x86};
static const uint8_t kSecp128r1Gy[] = {
    0xCF, 0x5A, 0xC8, 0x39, 0x5B, 0xAF, 0xEB, 0x13,
    0xC0, 0x2D, 0xA2, 0x92, 0xDD, 0xED, 0x7A, 0x83};
static const uint8_t kSecp128r1N[] = {
    0xFF, 0xFF, 0xFF, 0xFE, 0x00, 0x00, 0x00, 0x00,
    0x75, 0xA3, 0x0D, 0x1B, 0x90, 0x38, 0xA1, 0x15};

int LoadSecp128r1_(mbedtls_ecp_group* grp) {
  mbedtls_ecp_group_init(grp);
  grp->id = MBEDTLS_ECP_DP_NONE;
  grp->pbits = 128;
  grp->nbits = 128;
  grp->h = 1;
  grp->modp = nullptr;

  int ret = 0;
  ret |= mbedtls_mpi_read_binary(&grp->P, kSecp128r1P, 16);
  ret |= mbedtls_mpi_read_binary(&grp->A, kSecp128r1A, 16);
  ret |= mbedtls_mpi_read_binary(&grp->B, kSecp128r1B, 16);
  ret |= mbedtls_mpi_read_binary(&grp->G.X, kSecp128r1Gx, 16);
  ret |= mbedtls_mpi_read_binary(&grp->G.Y, kSecp128r1Gy, 16);
  ret |= mbedtls_mpi_lset(&grp->G.Z, 1);
  ret |= mbedtls_mpi_read_binary(&grp->N, kSecp128r1N, 16);
  return ret;
}

}  // namespace

bool Secp128r1GenerateKeypair(uint8_t priv_out[16], uint8_t pub_out[32]) {
  mbedtls_ecp_group grp;
  mbedtls_mpi d;
  mbedtls_ecp_point Q;
  mbedtls_mpi_init(&d);
  mbedtls_ecp_point_init(&Q);
  bool ok = false;

  if (LoadSecp128r1_(&grp) == 0 &&
      mbedtls_ecp_gen_privkey(&grp, &d, RngCallback_, nullptr) == 0 &&
      mbedtls_ecp_mul(&grp, &Q, &d, &grp.G, RngCallback_, nullptr) == 0 &&
      mbedtls_mpi_write_binary(&d, priv_out, 16) == 0 &&
      mbedtls_mpi_write_binary(&Q.X, pub_out, 16) == 0 &&
      mbedtls_mpi_write_binary(&Q.Y, pub_out + 16, 16) == 0) {
    ok = true;
  }

  mbedtls_mpi_free(&d);
  mbedtls_ecp_point_free(&Q);
  mbedtls_ecp_group_free(&grp);
  return ok;
}

bool Secp128r1Sign(const uint8_t priv[16], const uint8_t hash[32], uint8_t sig_out[32]) {
  mbedtls_ecp_group grp;
  mbedtls_mpi d, r, s;
  mbedtls_mpi_init(&d);
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  bool ok = false;

  if (LoadSecp128r1_(&grp) == 0 &&
      mbedtls_mpi_read_binary(&d, priv, 16) == 0 &&
      mbedtls_ecdsa_sign(&grp, &r, &s, &d, hash, 32, RngCallback_, nullptr) == 0 &&
      mbedtls_mpi_write_binary(&r, sig_out, 16) == 0 &&
      mbedtls_mpi_write_binary(&s, sig_out + 16, 16) == 0) {
    ok = true;
  }

  mbedtls_mpi_free(&d);
  mbedtls_mpi_free(&r);
  mbedtls_mpi_free(&s);
  mbedtls_ecp_group_free(&grp);
  return ok;
}

bool Secp128r1Verify(const uint8_t pub[32], const uint8_t hash[32], const uint8_t sig[32]) {
  mbedtls_ecp_group grp;
  mbedtls_ecp_point Q;
  mbedtls_mpi r, s;
  mbedtls_ecp_point_init(&Q);
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  bool ok = false;

  if (LoadSecp128r1_(&grp) == 0 &&
      mbedtls_mpi_read_binary(&Q.X, pub, 16) == 0 &&
      mbedtls_mpi_read_binary(&Q.Y, pub + 16, 16) == 0 &&
      mbedtls_mpi_lset(&Q.Z, 1) == 0 &&
      mbedtls_mpi_read_binary(&r, sig, 16) == 0 &&
      mbedtls_mpi_read_binary(&s, sig + 16, 16) == 0 &&
      mbedtls_ecdsa_verify(&grp, hash, 32, &Q, &r, &s) == 0) {
    ok = true;
  }

  mbedtls_ecp_point_free(&Q);
  mbedtls_mpi_free(&r);
  mbedtls_mpi_free(&s);
  mbedtls_ecp_group_free(&grp);
  return ok;
}

bool Secp128r1PubFromPriv(const uint8_t priv[16], uint8_t pub_out[32]) {
  mbedtls_ecp_group grp;
  mbedtls_mpi d;
  mbedtls_ecp_point Q;
  mbedtls_mpi_init(&d);
  mbedtls_ecp_point_init(&Q);
  bool ok = false;

  if (LoadSecp128r1_(&grp) == 0 &&
      mbedtls_mpi_read_binary(&d, priv, 16) == 0 &&
      mbedtls_ecp_mul(&grp, &Q, &d, &grp.G, RngCallback_, nullptr) == 0 &&
      mbedtls_mpi_write_binary(&Q.X, pub_out, 16) == 0 &&
      mbedtls_mpi_write_binary(&Q.Y, pub_out + 16, 16) == 0) {
    ok = true;
  }

  mbedtls_mpi_free(&d);
  mbedtls_ecp_point_free(&Q);
  mbedtls_ecp_group_free(&grp);
  return ok;
}

// --- ECDSA P-256 ---

bool EcdsaGenerateKeypair(uint8_t priv_out[32], uint8_t pub_out[65]) {
  mbedtls_ecdsa_context ctx;
  mbedtls_ecdsa_init(&ctx);
  bool ok = false;

  if (mbedtls_ecdsa_genkey(&ctx, MBEDTLS_ECP_DP_SECP256R1, RngCallback_, nullptr) == 0) {
    if (mbedtls_mpi_write_binary(&ctx.d, priv_out, 32) == 0) {
      size_t olen = 0;
      if (mbedtls_ecp_point_write_binary(&ctx.grp, &ctx.Q,
                                         MBEDTLS_ECP_PF_UNCOMPRESSED,
                                         &olen, pub_out, 65) == 0 && olen == 65) {
        ok = true;
      }
    }
  }

  mbedtls_ecdsa_free(&ctx);
  return ok;
}

bool EcdsaPubFromPriv(const uint8_t priv[32], uint8_t pub_out[65]) {
  mbedtls_ecp_group grp;
  mbedtls_ecp_point Q;
  mbedtls_mpi d;
  mbedtls_ecp_group_init(&grp);
  mbedtls_ecp_point_init(&Q);
  mbedtls_mpi_init(&d);
  bool ok = false;

  if (mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
      mbedtls_mpi_read_binary(&d, priv, 32) == 0 &&
      mbedtls_ecp_mul(&grp, &Q, &d, &grp.G, RngCallback_, nullptr) == 0) {
    size_t olen = 0;
    if (mbedtls_ecp_point_write_binary(&grp, &Q, MBEDTLS_ECP_PF_UNCOMPRESSED,
                                       &olen, pub_out, 65) == 0 && olen == 65) {
      ok = true;
    }
  }

  mbedtls_mpi_free(&d);
  mbedtls_ecp_point_free(&Q);
  mbedtls_ecp_group_free(&grp);
  return ok;
}

bool EcdsaSign(const uint8_t priv[32], const uint8_t hash[32], uint8_t sig_out[64]) {
  mbedtls_ecdsa_context ctx;
  mbedtls_ecdsa_init(&ctx);
  mbedtls_mpi r, s;
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  bool ok = false;

  if (mbedtls_ecp_group_load(&ctx.grp, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
      mbedtls_mpi_read_binary(&ctx.d, priv, 32) == 0 &&
      mbedtls_ecdsa_sign(&ctx.grp, &r, &s, &ctx.d, hash, 32, RngCallback_, nullptr) == 0 &&
      mbedtls_mpi_write_binary(&r, sig_out,      32) == 0 &&
      mbedtls_mpi_write_binary(&s, sig_out + 32, 32) == 0) {
    ok = true;
  }

  mbedtls_mpi_free(&r);
  mbedtls_mpi_free(&s);
  mbedtls_ecdsa_free(&ctx);
  return ok;
}

bool EcdsaVerify(const uint8_t pub[65], const uint8_t hash[32], const uint8_t sig[64]) {
  mbedtls_ecdsa_context ctx;
  mbedtls_ecdsa_init(&ctx);
  mbedtls_mpi r, s;
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  bool ok = false;

  if (mbedtls_ecp_group_load(&ctx.grp, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
      mbedtls_ecp_point_read_binary(&ctx.grp, &ctx.Q, pub, 65) == 0 &&
      mbedtls_mpi_read_binary(&r, sig,      32) == 0 &&
      mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0 &&
      mbedtls_ecdsa_verify(&ctx.grp, hash, 32, &ctx.Q, &r, &s) == 0) {
    ok = true;
  }

  mbedtls_mpi_free(&r);
  mbedtls_mpi_free(&s);
  mbedtls_ecdsa_free(&ctx);
  return ok;
}

}} // namespace asys::crypto
