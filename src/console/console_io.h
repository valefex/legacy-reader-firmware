#pragma once

#include <Arduino.h>

namespace asys::console {

class ConsoleIO {
 public:
  void Print(const char* s)   { Serial.print(s); }
  void Println()              { Serial.println(); }
  void Println(const char* s) { Serial.println(s); }
  void PutChar(char c)        { Serial.print(c); }
  void Printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
};

}  // namespace asys::console
