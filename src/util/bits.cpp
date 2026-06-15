#include "util/bits.h"

#define LOG_TAG "BITS"
#include "util/log.h"  // for LOGV and current log level
#include <stdio.h>
// Dumps bytes in hex (space-separated), limited to LOG_LEVEL_VERBOSE
void PrintHexDump(const char* prefix, const uint8_t* data, size_t len) {
  if (LOG_LEVEL < 4) return;  // avoid overhead if not needed

  char line[3 * 16 + 1];  // one line = up to 16 bytes, each "XX " + null
  size_t offset = 0;

  LOGV("%s (%u bytes):", prefix, (unsigned)len);

  while (offset < len) {
    size_t chunk = (len - offset > 16) ? 16 : len - offset;
    char* p = line;
    for (size_t i = 0; i < chunk; i++) {
      p += snprintf(p, sizeof(line) - (p - line), "%02X ", data[offset + i]);
    }
    *p = '\0';
    LOGV("%s", line);
    offset += chunk;
  }
}
