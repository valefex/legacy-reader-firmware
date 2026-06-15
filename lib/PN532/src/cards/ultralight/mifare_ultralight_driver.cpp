#include "cards/ultralight/mifare_ultralight_driver.h"

#include <cstring>

const char* UltralightTypeToStr(UltralightType t) {
  switch (t) {
    case UltralightType::kPlain:       return "Ultralight";
    case UltralightType::kUltralightC: return "Ultralight C";
    case UltralightType::kEV1_48:      return "Ultralight EV1 (48B)";
    case UltralightType::kEV1_128:     return "Ultralight EV1 (128B)";
    case UltralightType::kAES:         return "Ultralight AES";
    case UltralightType::kNTAG213:     return "NTAG213";
    case UltralightType::kNTAG215:     return "NTAG215";
    case UltralightType::kNTAG216:     return "NTAG216";
    default:                           return "Ultralight (unknown)";
  }
}

bool Ultralight::DataExchange(const uint8_t* cmd, uint8_t cmd_len,
                              uint8_t* resp, uint8_t* resp_len) {
  mu8_PacketBuffer[0] = PN532_COMMAND_INDATAEXCHANGE;
  mu8_PacketBuffer[1] = 1; // logical target number
  memcpy(mu8_PacketBuffer + 2, cmd, cmd_len);

  if (!SendCommandCheckAck(mu8_PacketBuffer, 2 + cmd_len))
    return false;

  byte len = ReadData(mu8_PacketBuffer, PN532_PACKBUFFSIZE);
  if (len < 3 || mu8_PacketBuffer[1] != (PN532_COMMAND_INDATAEXCHANGE + 1))
    return false;

  if (!CheckPN532Status(mu8_PacketBuffer[2]))
    return false;

  uint8_t payload_len = len - 3;
  if (resp && resp_len) {
    if (payload_len > *resp_len) payload_len = *resp_len;
    memcpy(resp, mu8_PacketBuffer + 3, payload_len);
    *resp_len = payload_len;
  }
  return true;
}

bool Ultralight::GetVersion(UltralightVersion* out) {
  uint8_t cmd = UL_CMD_GET_VERSION;
  uint8_t resp[8];
  uint8_t resp_len = sizeof(resp);

  if (!DataExchange(&cmd, 1, resp, &resp_len))
    return false;

  if (resp_len < 8)
    return false;

  memcpy(out, resp, 8);
  return true;
}

UltralightType Ultralight::Identify() {
  UltralightVersion ver;
  if (GetVersion(&ver)) {
    if (ver.vendor_id != 0x04) return UltralightType::kUnknown;

    // NXP Ultralight family (product_type 0x03)
    if (ver.product_type == 0x03) {
      if (ver.product_subtype == 0x01) {
        // Ultralight AES (MF0AES)
        return UltralightType::kAES;
      }
      // EV1 variants distinguished by storage size
      switch (ver.storage_size) {
        case 0x0B: return UltralightType::kEV1_48;
        case 0x0E: return UltralightType::kEV1_128;
        default:   return UltralightType::kEV1_48;
      }
    }

    // NTAG family (product_type 0x04)
    if (ver.product_type == 0x04) {
      switch (ver.storage_size) {
        case 0x0F: return UltralightType::kNTAG213;
        case 0x11: return UltralightType::kNTAG215;
        case 0x13: return UltralightType::kNTAG216;
        default:   return UltralightType::kNTAG213;
      }
    }

    return UltralightType::kUnknown;
  }

  // GET_VERSION failed (NAK) — card is either plain UL or UL-C.
  // Probe with 3DES auth start command (0x1A 0x00).
  // UL-C responds with 0xAF + 8 bytes; plain UL returns NAK.
  DeselectCard();
  if (!SelectCard()) return UltralightType::kUnknown;

  uint8_t auth_cmd[2] = { UL_CMD_3DES_AUTH, 0x00 };
  uint8_t resp[9];
  uint8_t resp_len = sizeof(resp);

  if (DataExchange(auth_cmd, 2, resp, &resp_len) && resp_len >= 1) {
    // Any response means UL-C (it sent back the challenge).
    // Card is now in auth-pending state — deselect to reset.
    DeselectCard();
    SelectCard();
    return UltralightType::kUltralightC;
  }

  // NAK — plain Ultralight.
  DeselectCard();
  SelectCard();
  return UltralightType::kPlain;
}

bool Ultralight::ReadPage(uint8_t page, uint8_t out[4]) {
  uint8_t cmd[2] = { UL_CMD_READ, page };
  uint8_t resp[16]; // READ returns 4 pages (16 bytes) per spec
  uint8_t resp_len = sizeof(resp);

  if (!DataExchange(cmd, 2, resp, &resp_len))
    return false;

  if (resp_len < 4)
    return false;

  memcpy(out, resp, 4);
  return true;
}

bool Ultralight::WritePage(uint8_t page, const uint8_t data[4]) {
  uint8_t cmd[6] = { UL_CMD_WRITE, page };
  memcpy(cmd + 2, data, 4);

  uint8_t resp_len = 0;
  return DataExchange(cmd, 6, nullptr, &resp_len);
}

bool Ultralight::ReadPages(uint8_t start_page, uint8_t count, uint8_t* out) {
  for (uint8_t i = 0; i < count; ++i) {
    if (!ReadPage(start_page + i, out + i * 4))
      return false;
  }
  return true;
}

bool Ultralight::PwdAuth(const uint8_t pwd[4], uint8_t pack_out[2]) {
  uint8_t cmd[5] = { UL_CMD_PWD_AUTH };
  memcpy(cmd + 1, pwd, 4);

  uint8_t resp[2];
  uint8_t resp_len = sizeof(resp);

  if (!DataExchange(cmd, 5, resp, &resp_len))
    return false;

  if (resp_len < 2)
    return false;

  memcpy(pack_out, resp, 2);
  return true;
}
