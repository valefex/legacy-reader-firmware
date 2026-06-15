// src/net/mqtt_client.h
#pragma once

#include <Arduino.h>
#include <mqtt_client.h>

#include "services/card_events.h"  // ICardListener + TagInfo
#include "services/clock.h"
#include "storage/nvs_storage.h"
#include "repo/card_repo.h"
#include "repo/permission_repo.h"
#include "repo/holiday_repo.h"

namespace asys {

// MQTT client for the NEXaccess reader.
// Connects to the Mosquitto broker on the same host as the backend.
// Authenticates with device_id (username) + api_key (password).
//
// Subscribes:
//   nexaccess/sync/{id}/cards       – card UID array → SQLite
//   nexaccess/sync/{id}/permissions – permission rules → SQLite (MVP: default perms)
//   nexaccess/devices/{id}/commands – {cmd:"sync"} etc.
//
// Publishes:
//   nexaccess/devices/{id}/status   – heartbeat every 60s
//   nexaccess/devices/{id}/logs     – access event on card present
//
// Thread safety note: OnConnected() and OnData() run in the MQTT task context.
// SQLite writes (Upsert) from those handlers are accepted for MVP (low concurrency).
// A FreeRTOS queue should be used in production for full thread safety.
class MqttClient : public ICardListener {
 public:
  MqttClient(NvsStorage& nvs, CardRepo& cards, PermissionRepo& perms,
             Clock& clock, HolidayRepo& holidays);
  ~MqttClient();

  // Load credentials from NVS, build broker URI, start esp_mqtt_client.
  // Must be called after WiFi.begin() – the client will connect when WiFi is up.
  bool Begin();

  // Non-blocking: drives heartbeat timer. Call every loop iteration.
  void Update();

  bool IsConnected() const { return connected_; }

  // ICardListener – publishes access log when a card is presented
  void OnCardPresent(const TagInfo& info) override;

 private:
  // ESP-IDF event handler (MQTT task context)
  static void EventHandler(void* arg, esp_event_base_t base,
                           int32_t event_id, void* event_data);
  void OnConnected();
  void OnData(const char* topic, int topic_len,
              const char* data,  int data_len);

  void PublishHeartbeat();
  void SyncCards(const char* json, int len);
  void SyncPermissions(const char* json, int len);
  void SyncHolidays(const char* json, int len);

  // Convert binary UID to uppercase hex string (null-terminated)
  static void UidToHex(const uint8_t* uid, size_t len, char* out, size_t out_len);

  NvsStorage&     nvs_;
  CardRepo&       cards_;
  PermissionRepo& perms_;
  Clock&          clock_;
  HolidayRepo&    holidays_;

  esp_mqtt_client_handle_t client_    = nullptr;
  bool                     connected_ = false;

  // Populated in Begin() from NVS
  char device_id_[16]  = {};   // 8-char device ID, e.g. "n3f7a2b1"
  char api_key_[72]    = {};   // 64-char hex key
  char broker_uri_[80] = {};   // "mqtt://10.0.0.58:1883"

  // Topic strings (built in Begin())
  char sub_cards_[72]     = {};
  char sub_perms_[72]     = {};
  char sub_holidays_[72]  = {};
  char sub_cmds_[72]      = {};
  char pub_status_[72] = {};
  char pub_logs_[72]   = {};

  uint32_t last_heartbeat_ms_ = 0;
  static constexpr uint32_t kHeartbeatMs = 60000;  // 60 s
};

}  // namespace asys
