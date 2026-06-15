// src/setup/setup_mode.h
#pragma once

#include <Arduino.h>
#include "config.h"
#include <DNSServer.h>
#include <esp_http_server.h>
#include <esp_http_client.h>
#include <esp_tls.h>

#include "storage/nvs_storage.h"
#include "hal/io_handler.h"

namespace asys {

// SetupMode handles first-time device provisioning via WiFi AP + Captive Portal.
//
// Flow:
//   1. Starts a WiFi AP ("NEXa-Setup-XXXX", last 4 of MAC)
//   2. Starts a DNS server (redirects all queries to 192.168.4.1)
//   3. Starts an HTTP server serving a config form
//   4. Admin connects phone/laptop to the AP, browser auto-opens the form
//   5. Admin fills in: WiFi SSID/PW, backend URL, optional cert fingerprint,
//      reader name, and registration token (shown in backend settings page)
//   6. Reader tests WiFi, connects backend (TOFU or pinning), POSTs to
//      /api/devices/register, saves all to NVS, then restarts
//
// After restart, NVS has "system"/"provisioned" = "1" and normal boot proceeds.
class SetupMode {
public:
  explicit SetupMode(NvsStorage& nvs);
  ~SetupMode();

  // Blocking entry point. Never returns – ends with ESP.restart() on success
  // or stays in the AP loop waiting for admin input on error.
  void Run(IoHandler& io);

  // Serial-based provisioning. Always runs on first boot.
  // Prompts mode selection (standalone / network) and all required credentials
  // via Serial, then calls SaveAndRestart() which never returns.
  void RunSerial();

private:
  // ===== Infrastructure =====
  void StartAccessPoint();
  void StartDnsServer();
  void StartHttpServer();
  void StopAll();

  // ===== HTTP handlers (static – required by esp_http_server C API) =====
  static esp_err_t HandleGet(httpd_req_t* req);
  static esp_err_t HandlePost(httpd_req_t* req);
  static esp_err_t HandleRedirect(httpd_req_t* req);  // Captive portal detection

  // ===== Provisioning logic =====
  bool TestWiFi(const char* ssid, const char* pw);

  // Connect to backend via HTTPS.
  // fp: SHA256 fingerprint string ("AA:BB:..." or "") – empty = TOFU.
  // On TOFU: connects with verification disabled, captures fingerprint,
  //          stores it in nvs_ (net / cert_fp) for subsequent pinning.
  // Returns true on success.
  bool ConnectBackend(const char* url, const char* fp);

  // POST /api/devices/register to the backend.
  // Populates pending_device_id_ and pending_api_key_ on success.
  bool RegisterReader(const char* url, const char* mac,
                      const char* name, const char* reg_token);

  // Writes all provisioning data to NVS and calls ESP.restart().
  void SaveAndRestart(const char* ssid,      const char* pw,
                      const char* url,       const char* fp,
                      const char* device_id, const char* api_key,
                      const char* name);

  // Render the HTML form with the current status_msg_.
  void SendHtmlForm(httpd_req_t* req);

  // ===== State =====
  NvsStorage&    nvs_;
  DNSServer      dns_;
  httpd_handle_t http_server_ = nullptr;

  // Single-instance pointer for static handler callbacks
  static SetupMode* instance_;

  char mac_str_[18]     = "";   // "AA:BB:CC:DD:EE:FF"
  char ap_ssid_[32]     = "";   // "NEXa-Setup-XXXX"
  char status_msg_[256] = "";   // Error/status shown in the HTML form
  bool done_            = false; // Set to true after SaveAndRestart()

  // Temporary storage for registration results before NVS write
  char pending_device_id_[16]  = "";
  char pending_api_key_[72]    = "";  // 64-char hex + null
  char pending_cert_fp_[192]   = "";  // Captured TOFU fingerprint
};

} // namespace asys
