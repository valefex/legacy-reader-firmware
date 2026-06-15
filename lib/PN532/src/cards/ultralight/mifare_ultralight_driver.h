#ifndef ULTRALIGHT_H
#define ULTRALIGHT_H

#include "PN532.h"

// Ultralight NFC commands
#define UL_CMD_READ           (0x30)
#define UL_CMD_WRITE          (0xA2)
#define UL_CMD_GET_VERSION    (0x60)
#define UL_CMD_FAST_READ      (0x3A)
#define UL_CMD_PWD_AUTH       (0x1B)
#define UL_CMD_3DES_AUTH      (0x1A)

enum class UltralightType : uint8_t {
  kUnknown = 0,
  kPlain,       // MF0ICU1 — no auth capability
  kUltralightC, // MF0ICU2 — 3DES authentication
  kEV1_48,      // MF0UL11 — PWD_AUTH, 48 user bytes (20 pages)
  kEV1_128,     // MF0UL21 — PWD_AUTH, 128 user bytes (41 pages)
  kAES,         // MF0AES  — AES-128 mutual authentication
  kNTAG213,     // 144 user bytes
  kNTAG215,     // 504 user bytes
  kNTAG216,     // 888 user bytes
};

struct UltralightVersion {
  uint8_t fixed_header; // 0x00
  uint8_t vendor_id;    // 0x04 = NXP
  uint8_t product_type; // 0x03 = Ultralight, 0x04 = NTAG
  uint8_t product_subtype;
  uint8_t major_ver;
  uint8_t minor_ver;
  uint8_t storage_size; // encoded: 0x0B=48B, 0x0E=128B, 0x0F=144B, 0x11=504B, 0x13=888B
  uint8_t protocol_type;
};

const char* UltralightTypeToStr(UltralightType t);

class Ultralight : public PN532 {
 public:
  // Identify sub-type via GET_VERSION + fallback probes.
  // Card must already be selected (SAK=0x00, uid_len=7).
  UltralightType Identify();

  // GET_VERSION (0x60) — supported by EV1/AES/NTAG, NAK on plain/UL-C.
  bool GetVersion(UltralightVersion* out);

  // Read a single 4-byte page.
  bool ReadPage(uint8_t page, uint8_t out[4]);

  // Write a single 4-byte page.
  bool WritePage(uint8_t page, const uint8_t data[4]);

  // Read multiple consecutive pages (4 bytes each).
  bool ReadPages(uint8_t start_page, uint8_t count, uint8_t* out);

  // PWD_AUTH (0x1B) for EV1/NTAG — sends 4-byte password, expects 2-byte PACK.
  bool PwdAuth(const uint8_t pwd[4], uint8_t pack_out[2]);

 private:
  bool DataExchange(const uint8_t* cmd, uint8_t cmd_len,
                    uint8_t* resp, uint8_t* resp_len);
};

#endif
