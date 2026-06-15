#include "util/utils.h"
#include "hal/pn532_wrapper.h"  // TagType
#include "repo/card_repo.h"     // CardType
#include <cstdio>

namespace asys {

CardType TagTypeToCardType(TagType tag_type) {
  switch (tag_type) {
    case TagType::kMifareClassic1K:
    case TagType::kMifareClassic4K:
      return CardType::kClassic;

    case TagType::kDesfire:
      return CardType::kDesfireEv1;

    default:
      return CardType::kClassic;
  }
}

bool IsSupportedCardType(TagType tag_type) {
  return tag_type == TagType::kMifareClassic1K ||
         tag_type == TagType::kMifareClassic4K ||
         tag_type == TagType::kDesfire;
}

std::string UidToHexString(const uint8_t* uid, size_t len) {
  std::string result;
  result.reserve(len * 3);  // "AA BB CC DD"

  for (size_t i = 0; i < len; ++i) {
    char buf[4];
    snprintf(buf, sizeof(buf), "%02X%s", uid[i], (i < len - 1) ? " " : "");
    result += buf;
  }

  return result;
}

const char* CardTypeToString(CardType type) {
  switch (type) {
    case CardType::kClassic:    return "Mifare Classic";
    case CardType::kDesfireEv1: return "Desfire EV1";
    case CardType::kDesfireEv2: return "Desfire EV2";
    default:                     return "Unknown";
  }
}

} // namespace asys
