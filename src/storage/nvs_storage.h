// src/storage/nvs_storage.h
#pragma once

#include <string>
#include <nvs.h>
#include <nvs_flash.h>

namespace asys {

// NVS namespace constants
namespace nvs {
  static const char* NS_CONSOLE = "console";    // Console auth, lockout
  static const char* NS_SYSTEM  = "system";     // Provisioning state, reader identity
  static const char* NS_NETWORK = "network";    // WiFi credentials, backend URL
  static const char* NS_KEYS    = "card_keys";  // Card crypto keys (stored as hex)

  // NS_KEYS key names (values are hex strings):
  //   "cls_div_key"  → 16-byte AES Classic diversification key (32 hex chars)
  //   "sign_priv"    → 32-byte ECDSA P-256 private key (64 hex chars)
  //   "sign_pub"     → 65-byte uncompressed ECDSA P-256 public key (130 hex chars)
  //   (DESFire keys come in later iterations)

  // NS_SYSTEM keys:
  //   "provisioned"  → "1" = normal operation, missing = setup mode
  //   "mode"         → "standalone" | "network"  (set during RunSerial)
  //   "device_id"    → 8-char device ID assigned by backend (e.g. "n3f7a2b1")
  //   "api_key"      → 64-char hex API key for MQTT authentication
  //   "reader_name"  → human-readable name (e.g. "Eingang Hauptgebäude")

  // NS_NETWORK keys (existing: "ssid", "password"):
  //   "backend_url"  → e.g. "https://192.168.1.5:3000"
  //   "cert_fp"      → SHA256 fingerprint hex or "" (empty = TOFU on first connect)
}

// Simple C++ wrapper around ESP-IDF NVS (non-volatile storage)
class NvsStorage {
public:
  NvsStorage() = default;
  ~NvsStorage() = default;

  // Initialize NVS partition
  bool Begin();

  // Type-safe getters (return false if key not found or error)
  bool GetString(const char* ns, const char* key, std::string* out);
  bool GetU8(const char* ns, const char* key, uint8_t* out);
  bool GetU32(const char* ns, const char* key, uint32_t* out);

  // Type-safe setters
  bool PutString(const char* ns, const char* key, const std::string& value);
  bool PutU8(const char* ns, const char* key, uint8_t value);
  bool PutU32(const char* ns, const char* key, uint32_t value);

  // Delete key (for Clear Credentials)
  bool Del(const char* ns, const char* key);
};

} // namespace asys
