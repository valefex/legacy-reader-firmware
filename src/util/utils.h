#ifndef UTIL_UTILS_H_
#define UTIL_UTILS_H_

#include <stdint.h>
#include <stddef.h>
#include <string>

// Forward declarations
enum class TagType : uint8_t;
namespace asys { enum class CardType : int; }

// Password strength check
bool IsStrongPW(char pw[20]);

namespace asys {

// TagType → CardType Mapping
CardType TagTypeToCardType(TagType tag_type);

// Check if card type is supported (Classic1K/4K, Desfire)
bool IsSupportedCardType(TagType tag_type);

// UID to Hex-String for display (e.g., "DB A2 32 94")
std::string UidToHexString(const uint8_t* uid, size_t len);

// CardType to human-readable string
const char* CardTypeToString(CardType type);

} // namespace asys

#endif  // UTIL_UTILS_H_
