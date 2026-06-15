#pragma once
#include <Arduino.h>

// Build-time log level (0..4). If not passed via build_flags, default to 3 (info).
#ifndef LOG_LEVEL
#define LOG_LEVEL 3
#endif


// Unified log prefix with timestamp (ms) and module tag
inline void log_print_prefix_(const char* lvl) {
  static bool inited = false;
  if (!inited) { Serial.begin(115200); inited = true; }
  Serial.printf("[%10lu - %s] ", (unsigned long)millis(), lvl);
}

// Logging macros with compile-time stripping (code is removed if LOG_LEVEL is too low)
#if LOG_LEVEL >= 1
  #define LOGE(fmt, ...) do { log_print_prefix_("E"); Serial.printf(fmt, ##__VA_ARGS__); Serial.print("\n"); } while(0)
#else
  #define LOGE(...) do{}while(0)
#endif

#if LOG_LEVEL >= 2
  #define LOGW(fmt, ...) do { log_print_prefix_("W"); Serial.printf(fmt, ##__VA_ARGS__); Serial.print("\n"); } while(0)
#else
  #define LOGW(...) do{}while(0)
#endif

#if LOG_LEVEL >= 3
  #define LOGI(fmt, ...) do { log_print_prefix_("I"); Serial.printf(fmt, ##__VA_ARGS__); Serial.print("\n"); } while(0)
#else
  #define LOGI(...) do{}while(0)
#endif

#if LOG_LEVEL >= 4
  #define LOGV(fmt, ...) do { log_print_prefix_("V"); Serial.printf(fmt, ##__VA_ARGS__); Serial.print("\n"); } while(0)
#else
  #define LOGV(...) do{}while(0)
#endif
