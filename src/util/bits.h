#ifndef UTIL_BITS_H_
#define UTIL_BITS_H_

#include <stdint.h>
#include <stddef.h>
// Dumps a buffer in hex format to the log (respects log level)
void PrintHexDump(const char* prefix, const uint8_t* data, size_t len);

#endif  // UTIL_BITS_H_
