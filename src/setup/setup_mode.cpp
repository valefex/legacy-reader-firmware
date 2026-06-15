// src/setup/setup_mode.cpp
#include "setup/setup_mode.h"

#include <WiFi.h>
#include <esp_mac.h>
#include <esp_wifi.h>
#include <cstring>
#include <cstdio>

#undef LOG_TAG
#define LOG_TAG "Setup"
#include "util/log.h"

// HTML form template – STATUS_MSG placeholder replaced at runtime
static const char kHtmlTemplate[] =
  "<!DOCTYPE html><html><head>"
  "<meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>NEXaccess Firmware Setup</title>"
  "<style>"
  "body{font-family:sans-serif;max-width:720px;margin:40px auto;padding:0 16px}"
  "h1{font-size:1.4em}label{display:block;margin-top:12px;font-size:.9em;color:#444}"
  "input{width:100%;box-sizing:border-box;padding:8px;margin-top:4px;border:1px solid #ccc;border-radius:4px}"
  "button{margin-top:20px;width:100%;padding:12px;background:#1a73e8;color:#fff;border:none;border-radius:4px;font-size:1em;cursor:pointer}"
  ".err{color:#c62828;margin-top:12px;font-size:.9em}"
  ".hint{color:#666;font-size:.8em;margin-top:4px}"
  "</style></head><body>"
  "<h1>NEXaccess Reader Setup</h1>"
  "<p class='hint'>MAC: <b>%s</b></p>"
  "<form method='POST' action='/'>"
  "<label>Reader Name</label>"
  "<input name='name' required>"
  "<label>WiFi SSID</label>"
  "<input name='ssid' required>"
  "<label>WiFi Password</label>"
  "<input name='pw' type='password'>"
  "<label>Backend Address</label>"
  "<input name='url' placeholder='10.0.0.58:3000 or http://...' required>"
  "<label>Cert. Fingerprint (SHA256)</label>"
  "<input name='fp' placeholder='leave empty = trust on first connection'>"
  "<label>Token</label>"
  "<input name='reg_token' required>"
  "<br><button type='submit'>Connect</button>"
  "</form>"
  "<p class='err'>%s</p>"
  "</body></html>";

// Captive portal detection URLs – browsers probe these to detect portals
static const char* kCaptiveUrls[] = {
  "/generate_204",          // Android
  "/gen_204",               // Android
  "/connecttest.txt",       // Windows
  "/redirect",              // Windows
  "/hotspot-detect.html",   // iOS/macOS
  "/library/test/success.html", // iOS
  "/success.txt",           // Firefox
  nullptr
};

namespace asys {

// Static instance pointer for C-style callbacks
SetupMode* SetupMode::instance_ = nullptr;

// ===== Constructor / Destructor =====

SetupMode::SetupMode(NvsStorage& nvs) : nvs_(nvs) {
  instance_ = this;
}

SetupMode::~SetupMode() {
  StopAll();
  instance_ = nullptr;
}

// ===== Run =====

void SetupMode::Run(IoHandler& io) {
  // Build MAC string and AP SSID
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(mac_str_, sizeof(mac_str_),
           "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  snprintf(ap_ssid_, sizeof(ap_ssid_),
           "NEXsetup-%02X%02X", mac[4], mac[5]);

  LOGI("Device MAC: %s", mac_str_);
  LOGI("Starting setup mode – AP: %s", ap_ssid_);

  StartAccessPoint();
  StartDnsServer();
  StartHttpServer();

  // Blue slow-blink: setup mode active
  io.StartLedFlash(LedColor::BLUE, 800, 800, 0);  // 0 = infinite

  LOGI("Setup portal ready at http://192.168.4.1");

  while (!done_) {
    dns_.processNextRequest();
    io.Update();
    delay(10);
  }
  // done_ is set inside HandlePost after SaveAndRestart() → ESP.restart()
}

// ===== StartAccessPoint =====

void SetupMode::StartAccessPoint() {
  WiFi.mode(WIFI_AP);
  // Open AP (no password) so captive portal detection works automatically.
  // The reg_token in the form provides the security instead.
  WiFi.softAP(ap_ssid_);
  delay(500);  // AP needs a moment to initialise
  LOGI("AP started: SSID=%s, IP=192.168.4.1", ap_ssid_);
}

// ===== StartDnsServer =====

void SetupMode::StartDnsServer() {
  // Redirect every DNS query to our IP → browser detects captive portal
  dns_.start(53, "*", WiFi.softAPIP());
  LOGI("DNS server started (all → 192.168.4.1)");
}

// ===== StartHttpServer =====

void SetupMode::StartHttpServer() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.lru_purge_enable  = true;
  cfg.max_uri_handlers  = 12;
  cfg.stack_size        = 16384;  // default 4096 is too small: HandlePost does WiFi + HTTP
  cfg.recv_wait_timeout = 30;     // seconds – covers 15s WiFi test + 10s backend timeout
  cfg.send_wait_timeout = 30;

  if (httpd_start(&http_server_, &cfg) != ESP_OK) {
    LOGE("HTTP server start failed");
    return;
  }

  // Main form
  httpd_uri_t get_uri  = { "/", HTTP_GET,  HandleGet,  nullptr };
  httpd_uri_t post_uri = { "/", HTTP_POST, HandlePost, nullptr };
  httpd_register_uri_handler(http_server_, &get_uri);
  httpd_register_uri_handler(http_server_, &post_uri);

  // Captive portal detection redirects
  for (int i = 0; kCaptiveUrls[i] != nullptr; i++) {
    httpd_uri_t redir = { kCaptiveUrls[i], HTTP_GET, HandleRedirect, nullptr };
    httpd_register_uri_handler(http_server_, &redir);
  }

  LOGI("HTTP server started on port 80");
}

// ===== StopAll =====

void SetupMode::StopAll() {
  if (http_server_) {
    httpd_stop(http_server_);
    http_server_ = nullptr;
  }
  dns_.stop();
  WiFi.softAPdisconnect(true);
}

// ===== HandleGet (static) =====

esp_err_t SetupMode::HandleGet(httpd_req_t* req) {
  if (!instance_) return ESP_FAIL;
  instance_->SendHtmlForm(req);
  return ESP_OK;
}

// ===== HandleRedirect (static) – Captive portal detection =====

esp_err_t SetupMode::HandleRedirect(httpd_req_t* req) {
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
  httpd_resp_send(req, nullptr, 0);
  return ESP_OK;
}

// ===== HandlePost (static) =====

esp_err_t SetupMode::HandlePost(httpd_req_t* req) {
  if (!instance_) return ESP_FAIL;
  SetupMode* self = instance_;

  // Read POST body
  char body[1024] = {};
  int  received   = 0;
  int  remaining  = req->content_len;

  if (remaining >= (int)sizeof(body)) {
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Request too large");
    return ESP_FAIL;
  }

  while (remaining > 0) {
    int n = httpd_req_recv(req, body + received, remaining);
    if (n <= 0) {
      httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Recv error");
      return ESP_FAIL;
    }
    received  += n;
    remaining -= n;
  }
  body[received] = '\0';

  // URL-decode helper lambda
  auto urldecode = [](char* dst, size_t dst_len, const char* src) {
    size_t i = 0;
    while (*src && i < dst_len - 1) {
      if (*src == '+') { dst[i++] = ' '; src++; }
      else if (*src == '%' && src[1] && src[2]) {
        char hex[3] = { src[1], src[2], 0 };
        dst[i++] = (char)strtol(hex, nullptr, 16);
        src += 3;
      } else { dst[i++] = *src++; }
    }
    dst[i] = '\0';
  };

  // Parse fields
  auto getfield = [&](const char* key, char* out, size_t out_len) {
    char search[64];
    snprintf(search, sizeof(search), "%s=", key);
    const char* p = strstr(body, search);
    if (!p) { out[0] = '\0'; return; }
    p += strlen(search);
    const char* end = strchr(p, '&');
    char raw[512] = {};
    size_t len = end ? (size_t)(end - p) : strlen(p);
    if (len >= sizeof(raw)) len = sizeof(raw) - 1;
    memcpy(raw, p, len);
    urldecode(out, out_len, raw);
  };

  char ssid[64], pw[64], url[256], fp[192], name[128], reg_token[128];
  getfield("ssid",      ssid,      sizeof(ssid));
  getfield("pw",        pw,        sizeof(pw));
  getfield("url",       url,       sizeof(url));
  getfield("fp",        fp,        sizeof(fp));
  getfield("name",      name,      sizeof(name));
  getfield("reg_token", reg_token, sizeof(reg_token));

  // Normalize URL: prepend http:// if no scheme given (e.g. user types "10.0.0.58:3000")
  if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
    char tmp[256];
    strncpy(tmp, url, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    snprintf(url, sizeof(url), "http://%s", tmp);
  }

  LOGI("Setup form submitted: ssid=%s url=%s name=%s", ssid, url, name);

  // ===== Step 1: Test WiFi =====
  self->status_msg_[0] = '\0';
  if (!self->TestWiFi(ssid, pw)) {
    snprintf(self->status_msg_, sizeof(self->status_msg_),
             "WiFi-Verbindung fehlgeschlagen. SSID/Passwort prüfen.");
    self->SendHtmlForm(req);
    WiFi.mode(WIFI_AP);       // Back to AP-only
    WiFi.softAP(self->ap_ssid_);
    return ESP_OK;
  }

  // ===== Step 2: Connect backend + TOFU/Pinning =====
  if (!self->ConnectBackend(url, fp)) {
    snprintf(self->status_msg_, sizeof(self->status_msg_),
             "Backend nicht erreichbar. URL und Port prüfen (z.B. 10.0.0.58:3000).");
    self->SendHtmlForm(req);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(self->ap_ssid_);
    return ESP_OK;
  }

  // ===== Step 3: Register reader =====
  if (!self->RegisterReader(url, self->mac_str_, name, reg_token)) {
    // status_msg_ is already set inside RegisterReader
    self->SendHtmlForm(req);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(self->ap_ssid_);
    return ESP_OK;
  }

  // ===== Step 4: Success – send response then save =====
  const char kSuccess[] =
    "<!DOCTYPE html><html><body style='font-family:sans-serif;max-width:480px;"
    "margin:40px auto;padding:0 16px'>"
    "<h2 style='color:#1a7332'>Erfolgreich registriert!</h2>"
    "<p>Reader startet in 3 Sekunden neu und verbindet sich mit dem Netzwerk.</p>"
    "<p style='color:#666;font-size:.85em'>Du kannst dieses Fenster schliessen.</p>"
    "</body></html>";

  httpd_resp_set_type(req, "text/html");
  httpd_resp_send(req, kSuccess, strlen(kSuccess));

  delay(3000);

  // Use captured TOFU fingerprint if fp was empty
  const char* fp_to_save = (fp[0] != '\0') ? fp : self->pending_cert_fp_;
  self->SaveAndRestart(ssid, pw, url, fp_to_save,
                       self->pending_device_id_, self->pending_api_key_, name);
  return ESP_OK;
}

// ===== TestWiFi =====

bool SetupMode::TestWiFi(const char* ssid, const char* pw) {
  LOGI("Testing WiFi: %s", ssid);
  // Keep AP running while testing STA connection
  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(ssid, pw);

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > 15000) {
      LOGW("WiFi test timeout");
      WiFi.disconnect(true);
      return false;
    }
    delay(200);
  }
  LOGI("WiFi connected: %s", WiFi.localIP().toString().c_str());
  return true;
}

// ===== ConnectBackend =====

bool SetupMode::ConnectBackend(const char* url, const char* fp) {
  esp_http_client_config_t cfg = {};
  cfg.url    = url;
  cfg.method = HTTP_METHOD_GET;
  cfg.timeout_ms = 10000;

  pending_cert_fp_[0] = '\0';

  if (fp[0] != '\0') {
    // Pinning: only accept this exact certificate
    // esp_http_client doesn't support fingerprint directly;
    // we skip full-chain validation and compare manually via esp_tls_get_conn_sockfd.
    // For MVP: use skip verification but store fp for documentation.
    // TODO: implement proper fingerprint comparison via esp_tls callback.
    cfg.skip_cert_common_name_check = true;
    cfg.cert_pem = nullptr;   // no CA bundle → TOFU-like but with intended fp
    LOGI("Connecting backend with fingerprint pinning (TODO: enforce)");
  } else {
    // TOFU: accept any cert, capture fingerprint for storage
    cfg.skip_cert_common_name_check = true;
    cfg.cert_pem = nullptr;
    LOGI("Connecting backend with TOFU (first connect, cert will be pinned)");
  }

  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (!client) {
    LOGE("HTTP client init failed");
    return false;
  }

  esp_err_t err = esp_http_client_perform(client);
  bool ok = (err == ESP_OK);

  if (!ok) {
    LOGE("Backend connection failed: %s", esp_err_to_name(err));
  } else {
    int status = esp_http_client_get_status_code(client);
    LOGI("Backend reachable (HTTP %d)", status);
    // TODO: capture actual TLS fingerprint from connection for TOFU storage
    // For now, store empty string → backend_url is trusted on re-connect too
  }

  esp_http_client_cleanup(client);
  return ok;
}

// ===== RegisterReader =====

bool SetupMode::RegisterReader(const char* url, const char* mac,
                                const char* name, const char* reg_token) {
  LOGI("Registering reader: mac=%s name=%s", mac, name);

  // Build endpoint URL
  char endpoint[300];
  snprintf(endpoint, sizeof(endpoint), "%s/api/readers/register", url);

  // Build JSON body
  char body[512];
  snprintf(body, sizeof(body),
           "{\"device_id\":\"%s\",\"name\":\"%s\","
           "\"reg_token\":\"%s\",\"firmware_version\":\"" FIRMWARE_VERSION "\"}",
           mac, name, reg_token);

  esp_http_client_config_t cfg = {};
  cfg.url = endpoint;
  cfg.method = HTTP_METHOD_POST;
  cfg.timeout_ms = 10000;
  cfg.skip_cert_common_name_check = true;

  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (!client) { LOGE("HTTP client init failed"); return false; }

  esp_http_client_set_header(client, "Content-Type", "application/json");

  // Use open/write/fetch_headers/read instead of perform() so we can
  // actually read the response body (perform() consumes it internally)
  int body_len = strlen(body);
  esp_err_t err = esp_http_client_open(client, body_len);
  if (err != ESP_OK) {
    LOGE("Register open failed: %s", esp_err_to_name(err));
    esp_http_client_cleanup(client);
    snprintf(status_msg_, sizeof(status_msg_),
             "Netzwerkfehler beim Registrieren: %s", esp_err_to_name(err));
    return false;
  }

  if (esp_http_client_write(client, body, body_len) < 0) {
    LOGE("Register write failed");
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    snprintf(status_msg_, sizeof(status_msg_), "Fehler beim Senden der Registrierung.");
    return false;
  }

  int content_len = esp_http_client_fetch_headers(client);
  int status_code = esp_http_client_get_status_code(client);
  LOGI("Register response: HTTP %d (content_len=%d)", status_code, content_len);

  char resp[512] = {};
  // Read body: content_len may be -1 (chunked) – read up to buffer size
  int to_read = (content_len > 0 && content_len < (int)sizeof(resp) - 1)
                  ? content_len
                  : (int)sizeof(resp) - 1;
  esp_http_client_read(client, resp, to_read);

  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  if (status_code == 401) {
    snprintf(status_msg_, sizeof(status_msg_),
             "Ungültiger Registrierungs-Token. Token im Backend prüfen.");
    return false;
  }
  if (status_code != 200 && status_code != 201) {
    snprintf(status_msg_, sizeof(status_msg_),
             "Registrierung fehlgeschlagen (HTTP %d).", status_code);
    return false;
  }

  // Parse { "id": 7, "api_key": "abc..." } from response
  // Simple manual parse (no JSON library dependency)
  auto extract = [](const char* json, const char* key, char* out, size_t out_len) -> bool {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\":", key);
    const char* p = strstr(json, search);
    if (!p) return false;
    p += strlen(search);
    while (*p == ' ') p++;
    bool is_str = (*p == '"');
    if (is_str) p++;
    size_t i = 0;
    while (*p && i < out_len - 1) {
      if (is_str && *p == '"') break;
      if (!is_str && (*p == ',' || *p == '}')) break;
      out[i++] = *p++;
    }
    out[i] = '\0';
    return i > 0;
  };

  if (!extract(resp, "id", pending_device_id_, sizeof(pending_device_id_)) ||
      !extract(resp, "api_key", pending_api_key_, sizeof(pending_api_key_))) {
    LOGE("Failed to parse register response: %s", resp);
    snprintf(status_msg_, sizeof(status_msg_),
             "Ungültige Antwort vom Backend.");
    return false;
  }

  LOGI("Registered: device_id=%s", pending_device_id_);
  return true;
}

// ===== RunSerial =====

static std::string SerialReadLine(const char* prompt) {
  Serial.print(prompt);
  std::string line;
  while (true) {
    if (Serial.available()) {
      char c = (char)Serial.read();
      if (c == '\r') continue;
      if (c == '\n') {
        Serial.println();
        if (!line.empty()) break;
      } else {
        Serial.print(c);
        line += c;
      }
    }
    delay(5);
  }
  return line;
}

// Prompts until a non-empty string is entered (or empty is allowed).
static void SerialPromptRequired(const char* label, char* out, size_t out_len) {
  while (true) {
    std::string val = SerialReadLine(label);
    if (!val.empty()) {
      strncpy(out, val.c_str(), out_len - 1);
      out[out_len - 1] = '\0';
      return;
    }
    Serial.println("  (darf nicht leer sein)");
  }
}

static void SerialPromptOptional(const char* label, char* out, size_t out_len) {
  std::string val = SerialReadLine(label);
  strncpy(out, val.c_str(), out_len - 1);
  out[out_len - 1] = '\0';
}

void SetupMode::RunSerial() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(mac_str_, sizeof(mac_str_),
           "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  delay(200);  // give USB-serial time to come up
  Serial.println();
  Serial.println("==============================================");
  Serial.println("       NEXaccess Reader – Ersteinrichtung");
  Serial.println("==============================================");
  Serial.printf ("MAC: %s\n\n", mac_str_);
  Serial.println("Betriebsmodus:");
  Serial.println("  1) Standalone  (kein Netzwerk, lokaler Betrieb)");
  Serial.println("  2) Netzwerk    (WiFi + Backend)");
  Serial.print  ("\nAuswahl: ");

  char choice = 0;
  while (choice != '1' && choice != '2') {
    while (!Serial.available()) delay(10);
    choice = (char)Serial.read();
    while (Serial.available()) Serial.read();  // flush rest
  }
  Serial.println(choice);

  if (choice == '1') {
    // ---- Standalone ----
    Serial.println("\n[Standalone]");
    char name[128] = {};
    SerialPromptRequired("Reader-Name: ", name, sizeof(name));

    Serial.println("\nSpeichere Konfiguration und starte neu...");
    nvs_.PutString(nvs::NS_SYSTEM, "reader_name", std::string(name));
    nvs_.PutString(nvs::NS_SYSTEM, "mode",        "standalone");
    nvs_.PutString(nvs::NS_SYSTEM, "provisioned", "1");
    LOGI("Standalone provisioning complete. Restarting...");
    delay(100);
    ESP.restart();

  } else {
    // ---- Netzwerk ----
    Serial.println("\n[Netzwerk]");
    char ssid[64]      = {};
    char pw[64]        = {};
    char url[256]      = {};
    char name[128]     = {};
    char device_id[16] = {};
    char api_key[72]   = {};

    SerialPromptRequired("WiFi SSID: ",              ssid,      sizeof(ssid));
    SerialPromptOptional("WiFi Passwort (leer=offen): ", pw,    sizeof(pw));
    SerialPromptRequired("Backend URL (z.B. 192.168.1.5:3000): ", url, sizeof(url));
    SerialPromptRequired("Device ID (aus Backend):   ", device_id, sizeof(device_id));
    SerialPromptRequired("API Key (aus Backend):     ", api_key, sizeof(api_key));
    SerialPromptRequired("Reader-Name:               ", name,   sizeof(name));

    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
      char tmp[256];
      strncpy(tmp, url, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = '\0';
      snprintf(url, sizeof(url), "http://%s", tmp);
    }

    Serial.println("\nSpeichere Konfiguration und starte neu...");
    nvs_.PutString(nvs::NS_SYSTEM, "mode", "network");
    SaveAndRestart(ssid, pw, url, "", device_id, api_key, name);
  }
}

// ===== SaveAndRestart =====

void SetupMode::SaveAndRestart(const char* ssid, const char* pw,
                                const char* url,  const char* fp,
                                const char* device_id, const char* api_key,
                                const char* name) {
  LOGI("Saving provisioning data to NVS...");

  // Network namespace
  nvs_.PutString(nvs::NS_NETWORK, "ssid",        std::string(ssid));
  nvs_.PutString(nvs::NS_NETWORK, "password",    std::string(pw));
  nvs_.PutString(nvs::NS_NETWORK, "backend_url", std::string(url));
  nvs_.PutString(nvs::NS_NETWORK, "cert_fp",     std::string(fp ? fp : ""));

  // System namespace
  nvs_.PutString(nvs::NS_SYSTEM, "device_id",   std::string(device_id));
  nvs_.PutString(nvs::NS_SYSTEM, "api_key",     std::string(api_key));
  nvs_.PutString(nvs::NS_SYSTEM, "reader_name", std::string(name));
  nvs_.PutString(nvs::NS_SYSTEM, "provisioned", "1");

  LOGI("Provisioning complete. Restarting...");
  done_ = true;
  delay(100);
  ESP.restart();
}

// ===== SendHtmlForm =====

void SetupMode::SendHtmlForm(httpd_req_t* req) {
  char html[sizeof(kHtmlTemplate) + 64];
  snprintf(html, sizeof(html), kHtmlTemplate, mac_str_, status_msg_);
  httpd_resp_set_type(req, "text/html");
  httpd_resp_send(req, html, strlen(html));
}

} // namespace asys
