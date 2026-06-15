#include "console/console_io.h"

#include <stdarg.h>
#include <stdio.h>

namespace asys::console {

void ConsoleIO::Printf(const char* fmt, ...) {
  char buf[512];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  Serial.print(buf);
}

}  // namespace asys::console
