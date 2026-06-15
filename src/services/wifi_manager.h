// src/services/wifi_manager.h
#pragma once

#include <WiFi.h>
#include <string>

namespace asys {

class NvsStorage;

// WiFi connection states
enum class WiFiState {
  WIFI_DISABLED,      // No credentials configured
  WIFI_DISCONNECTED,  // Credentials set but not connected
  WIFI_CONNECTING,    // Connection attempt in progress
  WIFI_CONNECTED,     // Successfully connected
  WIFI_FAILED         // Connection failed (bad credentials, no AP, etc.)
};

// WiFi status information
struct WiFiStatus {
  WiFiState state = WiFiState::WIFI_DISABLED;
  IPAddress ip;
  int rssi = 0;
  String ssid;
  uint32_t uptime_ms = 0;
  uint32_t retry_count = 0;
};

// Non-blocking WiFi connection manager
// Credentials stored in NVS, auto-reconnect with exponential backoff
class WiFiManager {
public:
  explicit WiFiManager(NvsStorage& nvs);

  // Initialize (load credentials from NVS)
  bool Begin();

  // Must be called in main loop (non-blocking state machine)
  void Update();

  // Connection control
  bool Connect();                                                    // Use saved credentials
  bool Connect(const String& ssid, const String& password, bool save = true);  // Connect with new credentials
  void Disconnect();

  // Status
  WiFiStatus GetStatus() const;
  bool IsConnected() const { return state_ == WiFiState::WIFI_CONNECTED; }

  // Configuration
  bool SaveCredentials(const String& ssid, const String& password);
  bool ClearCredentials();
  bool HasCredentials() const { return !ssid_.isEmpty(); }

private:
  NvsStorage& nvs_;
  WiFiState state_ = WiFiState::WIFI_DISABLED;
  String ssid_;
  String password_;

  uint32_t connect_start_ms_ = 0;
  uint32_t last_retry_ms_ = 0;
  uint32_t retry_count_ = 0;
  uint32_t connected_since_ms_ = 0;

  static constexpr uint32_t CONNECT_TIMEOUT_MS = 10000;  // 10s
};

} // namespace asys
