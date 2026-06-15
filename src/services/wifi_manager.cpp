// src/services/wifi_manager.cpp
#include "services/wifi_manager.h"

#include "storage/nvs_storage.h"

#undef LOG_TAG
#define LOG_TAG "WiFi"
#include "util/log.h"

namespace asys {


WiFiManager::WiFiManager(NvsStorage& nvs) : nvs_(nvs) {}

// ===== Begin =====
bool WiFiManager::Begin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);  // We handle reconnect ourselves

  // Load credentials from NVS
  std::string ssid_str, pw_str;
  bool has_ssid = nvs_.GetString(nvs::NS_NETWORK, "ssid", &ssid_str);
  bool has_pw = nvs_.GetString(nvs::NS_NETWORK, "password", &pw_str);

  if (has_ssid && has_pw && !ssid_str.empty()) {
    ssid_ = ssid_str.c_str();
    password_ = pw_str.c_str();
    state_ = WiFiState::WIFI_DISCONNECTED;
    LOGI("WiFi credentials loaded: %s", ssid_.c_str());

    // Auto-connect on boot
    Connect();
  } else {
    state_ = WiFiState::WIFI_DISABLED;
    LOGI("WiFi disabled (no credentials)");
  }

  return true;
}

// ===== Update (State Machine) =====
void WiFiManager::Update() {
  switch (state_) {
    case WiFiState::WIFI_DISABLED:
    case WiFiState::WIFI_DISCONNECTED:
      // Nothing to do
      break;

    case WiFiState::WIFI_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) {
        state_ = WiFiState::WIFI_CONNECTED;
        retry_count_ = 0;
        connected_since_ms_ = millis();
        LOGI("WiFi connected: %s (RSSI: %d dBm)", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      } else if (millis() - connect_start_ms_ > CONNECT_TIMEOUT_MS) {
        state_ = WiFiState::WIFI_FAILED;
        last_retry_ms_ = millis();
        retry_count_++;
        LOGW("WiFi connection timeout (attempt %d)", retry_count_);
      }
      break;

    case WiFiState::WIFI_CONNECTED:
      if (WiFi.status() != WL_CONNECTED) {
        state_ = WiFiState::WIFI_DISCONNECTED;
        LOGW("WiFi connection lost");
        Connect();  // Auto-reconnect
      }
      break;

    case WiFiState::WIFI_FAILED:
      {
        // Exponential backoff: 5s, 10s, 20s, 40s, ..., max 320s
        uint32_t backoff = 5000 * (1 << min(retry_count_, 6U));
        if (millis() - last_retry_ms_ >= backoff) {
          LOGI("WiFi retry after %d ms (attempt %d)", backoff, retry_count_ + 1);
          Connect();
        }
      }
      break;
  }
}

// ===== Connect =====
bool WiFiManager::Connect() {
  if (ssid_.isEmpty()) {
    LOGW("Cannot connect: no SSID configured");
    return false;
  }

  LOGI("Connecting to WiFi: %s", ssid_.c_str());
  WiFi.begin(ssid_.c_str(), password_.c_str());

  state_ = WiFiState::WIFI_CONNECTING;
  connect_start_ms_ = millis();

  return true;
}

bool WiFiManager::Connect(const String& ssid, const String& password, bool save) {
  if (ssid.isEmpty()) {
    LOGW("Cannot connect: SSID is empty");
    return false;
  }

  ssid_ = ssid;
  password_ = password;

  if (save) {
    SaveCredentials(ssid, password);
  }

  state_ = WiFiState::WIFI_DISCONNECTED;
  return Connect();
}

// ===== Disconnect =====
void WiFiManager::Disconnect() {
  WiFi.disconnect(true);  // wifioff=true
  state_ = WiFiState::WIFI_DISCONNECTED;
  LOGI("WiFi disconnected");
}

// ===== GetStatus =====
WiFiStatus WiFiManager::GetStatus() const {
  WiFiStatus status;
  status.state = state_;
  status.ssid = ssid_;
  status.retry_count = retry_count_;

  if (state_ == WiFiState::WIFI_CONNECTED) {
    status.ip = WiFi.localIP();
    status.rssi = WiFi.RSSI();
    status.uptime_ms = millis() - connected_since_ms_;
  }

  return status;
}

// ===== SaveCredentials =====
bool WiFiManager::SaveCredentials(const String& ssid, const String& password) {
  std::string ssid_str = ssid.c_str();
  std::string pw_str = password.c_str();

  bool ok = nvs_.PutString(nvs::NS_NETWORK, "ssid", ssid_str);
  ok &= nvs_.PutString(nvs::NS_NETWORK, "password", pw_str);

  if (ok) {
    LOGI("WiFi credentials saved to NVS");
  } else {
    LOGE("Failed to save WiFi credentials to NVS");
  }

  return ok;
}

// ===== ClearCredentials =====
bool WiFiManager::ClearCredentials() {
  bool ok = nvs_.Del(nvs::NS_NETWORK, "ssid");
  ok &= nvs_.Del(nvs::NS_NETWORK, "password");

  if (ok) {
    ssid_ = "";
    password_ = "";
    state_ = WiFiState::WIFI_DISABLED;
    Disconnect();
    LOGI("WiFi credentials cleared");
  } else {
    LOGW("Failed to clear WiFi credentials from NVS");
  }

  return ok;
}

} // namespace asys
