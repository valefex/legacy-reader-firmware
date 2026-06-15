#pragma once

namespace asys { namespace keys {

// Serial console configuration keys
static const char ConsoleEnabled[]   = "console.enabled";     // "1"/"true"/"on"
static const char ConsolePwScheme[]  = "console.pw_scheme";   // "1" = SHA256(salt||pw)
static const char ConsolePwHash[]    = "console.pw_hash";     // hex(32 bytes) = 64 hex chars
static const char ConsoleSalt[]      = "console.salt";        // hex(16 bytes recommended)
static const char ConsoleMaxFails[]  = "console.max_fails";   // e.g., "3"
static const char ConsoleLockForS[]  = "console.lock_for_s";  // e.g., "10" (seconds)

}} // namespace asys::keys
