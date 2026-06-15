// src/net/mqtt_client.cpp
#include "net/mqtt_client.h"

#include <WiFi.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>

#undef LOG_TAG
#define LOG_TAG "MQTT"
#include "util/log.h"

namespace asys {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Extract hostname from a URL.
// "http://10.0.0.58:3000" → "10.0.0.58"
// "10.0.0.58:3000"        → "10.0.0.58"
static void ExtractHost(const char* url, char* host, size_t host_len) {
  const char* p = url;
  if (strncmp(p, "https://", 8) == 0) p += 8;
  else if (strncmp(p, "http://", 7) == 0) p += 7;
  size_t i = 0;
  while (*p && *p != ':' && *p != '/' && i < host_len - 1) {
    host[i++] = *p++;
  }
  host[i] = '\0';
}

void MqttClient::UidToHex(const uint8_t* uid, size_t len, char* out, size_t out_len) {
  size_t i = 0;
  for (size_t b = 0; b < len && i + 2 < out_len; b++, i += 2) {
    snprintf(out + i, 3, "%02X", uid[b]);
  }
  out[i] = '\0';
}

// ---------------------------------------------------------------------------
// Constructor / Destructor
// ---------------------------------------------------------------------------

MqttClient::MqttClient(NvsStorage& nvs, CardRepo& cards, PermissionRepo& perms,
                       Clock& clock, HolidayRepo& holidays)
    : nvs_(nvs), cards_(cards), perms_(perms), clock_(clock), holidays_(holidays) {}

MqttClient::~MqttClient() {
  if (client_) {
    esp_mqtt_client_stop(client_);
    esp_mqtt_client_destroy(client_);
    client_ = nullptr;
  }
}

// ---------------------------------------------------------------------------
// Begin
// ---------------------------------------------------------------------------

bool MqttClient::Begin() {
  // Load credentials from NVS
  std::string device_id_str, api_key_str, backend_url_str;

  if (!nvs_.GetString(nvs::NS_SYSTEM, "device_id", &device_id_str) || device_id_str.empty()) {
    LOGE("device_id not in NVS – skip MQTT init");
    return false;
  }
  if (!nvs_.GetString(nvs::NS_SYSTEM, "api_key", &api_key_str) || api_key_str.empty()) {
    LOGE("api_key not in NVS – skip MQTT init");
    return false;
  }
  if (!nvs_.GetString(nvs::NS_NETWORK, "backend_url", &backend_url_str) || backend_url_str.empty()) {
    LOGE("backend_url not in NVS – skip MQTT init");
    return false;
  }

  strncpy(device_id_, device_id_str.c_str(), sizeof(device_id_) - 1);
  strncpy(api_key_,   api_key_str.c_str(),   sizeof(api_key_)   - 1);

  // Extract broker host and build URI
  char host[48] = {};
  ExtractHost(backend_url_str.c_str(), host, sizeof(host));
  snprintf(broker_uri_, sizeof(broker_uri_), "mqtt://%s:1883", host);

  // Build topic strings
  snprintf(sub_cards_,    sizeof(sub_cards_),    "nexaccess/sync/%s/cards",       device_id_);
  snprintf(sub_perms_,    sizeof(sub_perms_),    "nexaccess/sync/%s/permissions", device_id_);
  snprintf(sub_holidays_, sizeof(sub_holidays_), "nexaccess/sync/%s/holidays",    device_id_);
  snprintf(sub_cmds_,     sizeof(sub_cmds_),     "nexaccess/devices/%s/commands", device_id_);
  snprintf(pub_status_, sizeof(pub_status_), "nexaccess/devices/%s/status",   device_id_);
  snprintf(pub_logs_,   sizeof(pub_logs_),   "nexaccess/devices/%s/logs",     device_id_);

  LOGI("Connecting to broker: %s (device_id=%s)", broker_uri_, device_id_);

  // Build client ID
  char client_id[32];
  snprintf(client_id, sizeof(client_id), "device-%s", device_id_);

  // Configure esp_mqtt_client (ESP-IDF 4.x flat struct)
  esp_mqtt_client_config_t cfg = {};
  cfg.uri       = broker_uri_;
  cfg.client_id = client_id;
  cfg.username  = device_id_;
  cfg.password  = api_key_;
  cfg.keepalive = 30;

  client_ = esp_mqtt_client_init(&cfg);
  if (!client_) {
    LOGE("esp_mqtt_client_init failed");
    return false;
  }

  esp_mqtt_client_register_event(client_, (esp_mqtt_event_id_t)ESP_EVENT_ANY_ID,
                                 EventHandler, this);
  esp_mqtt_client_start(client_);
  return true;
}

// ---------------------------------------------------------------------------
// Update (main loop)
// ---------------------------------------------------------------------------

void MqttClient::Update() {
  if (!client_) return;
  if (!connected_) return;

  uint32_t now = millis();
  if (now - last_heartbeat_ms_ >= kHeartbeatMs) {
    PublishHeartbeat();
    last_heartbeat_ms_ = now;
  }
}

// ---------------------------------------------------------------------------
// EventHandler (MQTT task context)
// ---------------------------------------------------------------------------

void MqttClient::EventHandler(void* arg, esp_event_base_t /*base*/,
                               int32_t event_id, void* event_data) {
  MqttClient* self = static_cast<MqttClient*>(arg);
  esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(event_data);

  switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
      LOGI("Connected to broker");
      self->connected_ = true;
      self->OnConnected();
      break;

    case MQTT_EVENT_DISCONNECTED:
      LOGW("Disconnected from broker");
      self->connected_ = false;
      break;

    case MQTT_EVENT_DATA:
      self->OnData(event->topic, event->topic_len,
                   event->data,  event->data_len);
      break;

    case MQTT_EVENT_ERROR:
      LOGE("MQTT error (type=%d)", event->error_handle->error_type);
      break;

    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// OnConnected – subscribe to topics
// ---------------------------------------------------------------------------

void MqttClient::OnConnected() {
  esp_mqtt_client_subscribe(client_, sub_cards_,    1);
  esp_mqtt_client_subscribe(client_, sub_perms_,    1);
  esp_mqtt_client_subscribe(client_, sub_holidays_, 1);
  esp_mqtt_client_subscribe(client_, sub_cmds_,     1);
  LOGI("Subscribed to sync + command topics");

  // Publish initial heartbeat immediately
  PublishHeartbeat();
  last_heartbeat_ms_ = millis();
}

// ---------------------------------------------------------------------------
// OnData – route incoming messages
// ---------------------------------------------------------------------------

void MqttClient::OnData(const char* topic, int topic_len,
                         const char* data,  int data_len) {
  // Null-terminate topic for easy comparison
  char t[80] = {};
  size_t tlen = (topic_len < (int)sizeof(t) - 1) ? topic_len : sizeof(t) - 1;
  memcpy(t, topic, tlen);

  LOGI("Received on %s (%d bytes)", t, data_len);

  if (strcmp(t, sub_cards_) == 0) {
    SyncCards(data, data_len);
  } else if (strcmp(t, sub_perms_) == 0) {
    SyncPermissions(data, data_len);
  } else if (strcmp(t, sub_holidays_) == 0) {
    SyncHolidays(data, data_len);
  } else if (strcmp(t, sub_cmds_) == 0) {
    // Simple command dispatch: look for "sync"
    if (data && data_len > 0 && memmem(data, data_len, "\"sync\"", 6)) {
      LOGI("Sync command received");
      // Backend will follow up with data on sync topics
    }
  }
}

// ---------------------------------------------------------------------------
// SyncCards – parse JSON array and upsert into SQLite
// Input: [{"uid":"AABBCCDD","card_type":0}, ...]
// ---------------------------------------------------------------------------

void MqttClient::SyncCards(const char* json, int len) {
  if (!json || len <= 0) return;

  // Full sync: wipe first so revoked cards don't linger (CASCADE removes permissions too)
  cards_.DeleteAll();
  LOGI("Sync: cleared local card DB");

  int stored = 0;
  const char* p = json;
  const char* end = json + len;

  // Iterate over all "uid" occurrences
  while (p < end) {
    const char* uid_key = (const char*)memmem(p, end - p, "\"uid\"", 5);
    if (!uid_key) break;

    // Find opening quote of uid value
    const char* uid_val_start = (const char*)memchr(uid_key + 5, '"', 16);
    if (!uid_val_start || uid_val_start >= end) break;
    uid_val_start++;  // skip the opening quote

    // Find closing quote
    const char* uid_val_end = (const char*)memchr(uid_val_start, '"', 32);
    if (!uid_val_end || uid_val_end >= end) break;

    size_t hex_len = uid_val_end - uid_val_start;
    if (hex_len == 0 || hex_len > 20 || hex_len % 2 != 0) {
      p = uid_val_end + 1;
      continue;
    }

    // Hex-decode UID
    size_t uid_len = hex_len / 2;
    std::vector<uint8_t> uid(uid_len);
    for (size_t i = 0; i < uid_len; i++) {
      char byte[3] = { uid_val_start[i * 2], uid_val_start[i * 2 + 1], 0 };
      uid[i] = (uint8_t)strtol(byte, nullptr, 16);
    }

    // Find card_type in the same object (next 80 bytes)
    int card_type = 0;
    const char* ct_key = (const char*)memmem(uid_val_end, min((int)(end - uid_val_end), 80),
                                              "\"card_type\"", 11);
    if (ct_key) {
      const char* colon = (const char*)memchr(ct_key, ':', 16);
      if (colon) card_type = atoi(colon + 1);
    }

    // Upsert card
    CardRow row;
    row.uid        = uid;
    row.type       = static_cast<CardType>(card_type);
    row.format_ver = 1;

    if (cards_.Upsert(row)) stored++;

    p = uid_val_end + 1;
  }

  LOGI("Sync: stored %d cards", stored);
}

// ---------------------------------------------------------------------------
// SyncPermissions – parse JSON and store per-card time rules
// Input: [{"uid":"AABBCCDD","weekday_start":1,"weekday_end":5,
//           "daily_start_min":480,"daily_end_min":1020,
//           "apply_in_holiday":0,"expires_ts":null}, ...]
// ---------------------------------------------------------------------------

void MqttClient::SyncPermissions(const char* json, int len) {
  if (!json || len <= 0) return;

  perms_.DeleteAll();
  LOGI("Sync perms: cleared permission DB");

  // Helper: find numeric or null value for a key in the object starting at `p`.
  // Returns true and sets `out` if key found; `is_null` indicates JSON null.
  auto findInt = [](const char* p, const char* end, const char* key,
                    int64_t* out, bool* is_null) -> bool {
    size_t klen = strlen(key);
    const char* kp = (const char*)memmem(p, end - p, key, klen);
    if (!kp) return false;
    const char* colon = (const char*)memchr(kp + klen, ':', 8);
    if (!colon || colon >= end) return false;
    while (*colon == ':' || *colon == ' ') colon++;
    if (strncmp(colon, "null", 4) == 0) { *is_null = true; return true; }
    *is_null = false;
    *out = atol(colon);
    return true;
  };

  int stored = 0;
  const char* p = json;
  const char* end = json + len;

  while (p < end) {
    const char* uid_key = (const char*)memmem(p, end - p, "\"uid\"", 5);
    if (!uid_key) break;

    const char* uid_start = (const char*)memchr(uid_key + 5, '"', 16);
    if (!uid_start || uid_start >= end) break;
    uid_start++;
    const char* uid_end = (const char*)memchr(uid_start, '"', 32);
    if (!uid_end || uid_end >= end) break;

    size_t hex_len = uid_end - uid_start;
    if (hex_len == 0 || hex_len > 20 || hex_len % 2 != 0) { p = uid_end + 1; continue; }

    size_t uid_len = hex_len / 2;
    std::vector<uint8_t> uid(uid_len);
    for (size_t i = 0; i < uid_len; i++) {
      char byte[3] = { uid_start[i*2], uid_start[i*2+1], 0 };
      uid[i] = (uint8_t)strtol(byte, nullptr, 16);
    }

    // Find end of this JSON object (next '}' within 256 bytes)
    const char* obj_end = (const char*)memchr(uid_end, '}', 256);
    if (!obj_end || obj_end >= end) obj_end = end;

    PermissionRow row;
    int64_t val = 0; bool is_null = false;

    if (findInt(uid_end, obj_end, "\"weekday_start\"",   &val, &is_null))
      row.weekday_start   = is_null ? -1 : (int)val;
    if (findInt(uid_end, obj_end, "\"weekday_end\"",     &val, &is_null))
      row.weekday_end     = is_null ? -1 : (int)val;
    if (findInt(uid_end, obj_end, "\"daily_start_min\"", &val, &is_null))
      row.daily_start_min = is_null ? -1 : (int)val;
    if (findInt(uid_end, obj_end, "\"daily_end_min\"",   &val, &is_null))
      row.daily_end_min   = is_null ? -1 : (int)val;
    if (findInt(uid_end, obj_end, "\"apply_in_holiday\"",&val, &is_null))
      row.apply_in_holiday = is_null ? -1 : (int)val;
    if (findInt(uid_end, obj_end, "\"expires_ts\"",      &val, &is_null))
      row.expires_ts      = is_null ? -1 : val;

    if (perms_.InsertPermission(uid.data(), uid_len, row)) stored++;

    p = obj_end + 1;
  }

  LOGI("Sync perms: stored %d permission rows", stored);
}

// ---------------------------------------------------------------------------
// SyncHolidays – parse JSON and store holiday ranges
// Input: [{"id":1,"from_ts":1751328000,"until_ts":1754006400}, ...]
// ---------------------------------------------------------------------------

void MqttClient::SyncHolidays(const char* json, int len) {
  if (!json || len <= 0) return;

  holidays_.DeleteAll();
  LOGI("Sync holidays: cleared holiday DB");

  int stored = 0;
  const char* p = json;
  const char* end = json + len;

  while (p < end) {
    const char* id_key = (const char*)memmem(p, end - p, "\"id\"", 4);
    if (!id_key) break;

    const char* obj_end = (const char*)memchr(id_key, '}', 128);
    if (!obj_end || obj_end >= end) obj_end = end;

    auto readInt64 = [](const char* from, const char* to, const char* key) -> int64_t {
      size_t klen = strlen(key);
      const char* kp = (const char*)memmem(from, to - from, key, klen);
      if (!kp) return 0;
      const char* colon = (const char*)memchr(kp + klen, ':', 8);
      if (!colon) return 0;
      return (int64_t)atol(colon + 1);
    };

    HolidayRow row;
    row.holiday_id = readInt64(id_key, obj_end, "\"id\"");
    row.from_ts    = readInt64(id_key, obj_end, "\"from_ts\"");
    row.until_ts   = readInt64(id_key, obj_end, "\"until_ts\"");

    if (row.holiday_id > 0 && row.from_ts > 0 && row.until_ts > 0) {
      if (holidays_.Upsert(row)) stored++;
    }

    p = obj_end + 1;
  }

  LOGI("Sync holidays: stored %d holiday entries", stored);
}

// ---------------------------------------------------------------------------
// PublishHeartbeat
// ---------------------------------------------------------------------------

void MqttClient::PublishHeartbeat() {
  if (!client_ || !connected_) return;

  char payload[128];
  snprintf(payload, sizeof(payload),
           "{\"ip\":\"%s\",\"version\":\"" FIRMWARE_VERSION "\","
           "\"rssi\":%d,\"uptime_s\":%lu}",
           WiFi.localIP().toString().c_str(),
           WiFi.RSSI(),
           (unsigned long)(millis() / 1000));

  esp_mqtt_client_publish(client_, pub_status_, payload, 0, 0, 0);
  LOGV("Heartbeat sent: %s", payload);
}

// ---------------------------------------------------------------------------
// AccessResultStr – map AccessResult to JSON result string
// ---------------------------------------------------------------------------

static const char* AccessResultStr(AccessResult r) {
  switch (r) {
    case AccessResult::kGranted:            return "granted";
    case AccessResult::kDeniedNoPermission: return "denied_no_permission";
    case AccessResult::kDeniedTime:         return "denied_time";
    case AccessResult::kDeniedExpired:      return "denied_expired";
    case AccessResult::kDeniedHoliday:      return "denied_holiday";
    case AccessResult::kDeniedNtpNotSynced: return "denied_ntp";
    default:                                return "denied";
  }
}

// ---------------------------------------------------------------------------
// OnCardPresent – publish access log
// ---------------------------------------------------------------------------

void MqttClient::OnCardPresent(const TagInfo& info) {
  if (!client_ || !connected_) return;

  uint32_t now_s = clock_.IsSynced() ? (uint32_t)clock_.GetUnixTime() : 0;

  const char* result_str;
  if (!cards_.Exists(info.uid, info.uid_len)) {
    result_str = "unknown_card";
  } else {
    bool is_holiday = (now_s > 0) && holidays_.IsHoliday((int64_t)now_s);
    result_str = AccessResultStr(perms_.CheckAccess(info.uid, info.uid_len, now_s, is_holiday));
  }

  char uid_hex[24] = {};
  UidToHex(info.uid, info.uid_len, uid_hex, sizeof(uid_hex));

  char payload[160];
  snprintf(payload, sizeof(payload),
           "{\"event_type\":\"access\",\"uid\":\"%s\",\"result\":\"%s\",\"timestamp\":%lu}",
           uid_hex, result_str, (unsigned long)now_s);

  esp_mqtt_client_publish(client_, pub_logs_, payload, 0, 1, 0);
  LOGI("Log published: uid=%s result=%s", uid_hex, result_str);
}

}  // namespace asys
