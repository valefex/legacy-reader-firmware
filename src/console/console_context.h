#pragma once

#include <stdint.h>

class CardHandler;
class Pn532Wrapper;

namespace asys {
class NvsStorage;
class Db;
class CardRepo;
class PermissionRepo;
class KeyStore;
class ClassicEnroller;
class DesfireEnroller;
class Clock;
}  // namespace asys

namespace asys::console {

static constexpr uint32_t kCardWaitTimeoutMs = 30000;

struct ConsoleContext {
  NvsStorage*      nvs        = nullptr;
  Db*              db         = nullptr;
  CardRepo*        card_repo  = nullptr;
  PermissionRepo*  perm_repo  = nullptr;
  KeyStore*        key_store  = nullptr;
  ClassicEnroller* enroller     = nullptr;
  DesfireEnroller* df_enroller  = nullptr;
  Clock*           clock        = nullptr;
  ::CardHandler*   card_handler = nullptr;
  ::Pn532Wrapper*  nfc          = nullptr;

  // Auth settings (refreshed by SerialConsole::RefreshSettings).
  uint8_t  max_fails   = 5;
  uint32_t lock_for_ms = 30000;
};

}  // namespace asys::console
