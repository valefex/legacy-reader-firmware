#include "app/app.h"

using asys::DbStatus;

App::App()
  : io_(),
    nfc_(),
    card_(nfc_, io_, key_store_)
{}

void App::Begin() {
  Serial.begin(115200);
  delay(30);

  // ===== 1. NVS INITIALIZATION (FIRST!) =====
  LOGI("Initializing NVS...");
  if (!nvs_.Begin()) {
    LOGE("NVS init failed!");
    return;
  }
  LOGI("NVS ready");

  // ===== 2. PROVISIONING CHECK =====
  // If the device has never been set up, enter the WiFi AP setup mode.
  // SetupMode::Run() is blocking and ends with ESP.restart() on success,
  // so normal boot continues only when provisioned == "1".
  {
    std::string provisioned;
    if (!nvs_.GetString(asys::nvs::NS_SYSTEM, "provisioned", &provisioned)
        || provisioned != "1") {
      LOGI("Device not provisioned – entering serial setup");
      io_.Begin(30, true);
      setup_mode_.RunSerial();   // Never returns – ends with ESP.restart()
      return;                    // Unreachable
    }
  }

  // ===== 3. MODE CHECK =====
  {
    std::string mode;
    nvs_.GetString(asys::nvs::NS_SYSTEM, "mode", &mode);
    standalone_ = (mode == "standalone");
    LOGI("Mode: %s", standalone_ ? "standalone" : "network");
  }

  // ===== 3a. WIFI INITIALIZATION =====
  // WiFi runs in both modes: network mode needs it for MQTT, standalone
  // needs it for NTP-only. Without NVS credentials WiFiManager stays in
  // WIFI_DISABLED and Update() is a no-op — safe to call unconditionally.
  LOGI("Initializing WiFi...");
  if (wifi_.Begin()) {
    LOGI("WiFi manager ready");
  } else {
    LOGW("WiFi manager init failed");
  }

  // ===== 3b. NTP CLOCK =====
  clock_.Begin();

  // ===== 3c. FILESYSTEM & DATABASE =====
  LOGI("Initializing filesystem...");
  if (!db_.InitFs(false)) {
    LOGE("FS init failed");
    return;
  }

  // Development feature: wipe database on boot (DO NOT USE IN PRODUCTION!)
  #ifdef WIPE_DB_ON_BOOT
    if (LittleFS.exists("/device.db-journal")) LittleFS.remove("/device.db-journal");
    if (LittleFS.exists("/device.db"))         LittleFS.remove("/device.db");
    LOGW("WIPE_DB_ON_BOOT: removed /device.db and /device.db-journal");
  #endif

  // Initialize database and run migrations
  if (db_.Open("/littlefs/device.db") != DbStatus::kOk) { LOGE("DB open failed"); }
  else if (db_.Configure() != DbStatus::kOk)            { LOGE("DB config failed"); }
  else if (db_.EnsureSchema("/resources/db/migrations_v1.sql", 1) != DbStatus::kOk) {
    LOGE("Migration failed");
  } else {
    LOGI("DB ready");
    access_.SetDb(&db_);
  }

  #if LOG_LEVEL >= 5  // Diagnostic logging (very verbose)
    LOGI("exists(/resources/db/migrations_v1.sql)=%d",
        LittleFS.exists("/resources/db/migrations_v1.sql"));
    LOGI("exists(/device.db)=%d", LittleFS.exists("/device.db"));

    File dir = LittleFS.open("/");
    if (!dir) {
      LOGW("open('/') failed; skipping list.");
    } else {
      LOGI("List / :");
      while (true) {
        File f = dir.openNextFile();
        if (!f) break;
        LOGI(" - %s (%u)", f.name(), static_cast<unsigned>(f.size()));
      }
    }
  #endif

  // ===== 4. CONSOLE SETUP =====
  // Provision default settings in NVS if they don't exist yet.
  std::string temp_str;
  if (!nvs_.GetString(asys::nvs::NS_CONSOLE, "enabled", &temp_str)) {
    LOGI("Console config not found in NVS, creating defaults.");
    nvs_.PutString(asys::nvs::NS_CONSOLE, "enabled", "1");
    nvs_.PutU8(asys::nvs::NS_CONSOLE, "max_fails", 5);
    nvs_.PutU32(asys::nvs::NS_CONSOLE, "lock_for_s", 30);
  }

  // Ensure ECDSA signing keypair exists (generates on first boot).
  if (!key_store_.EnsureSigningKeypair()) {
    LOGE("Failed to ensure signing keypair");
  }

  console_.SetNvsStorage(&nvs_);
  console_.SetRepositories(&db_, &card_repo_, &perm_repo_);
  console_.SetKeyStore(&key_store_);
  console_.SetEnroller(&enroller_);
  console_.SetDesfireEnroller(&df_enroller_);
  console_.SetCardHandler(&card_);
  console_.SetNfc(&nfc_);
  console_.SetClock(&clock_);
  console_.Begin(115200);

  // ===== 5. HARDWARE INITIALIZATION =====
  io_.Begin(/*debounce*/30, /*relay_active_high*/true);

  if (!nfc_.begin()) {
    LOGE("PN532 init failed");
  } else {
    LOGI("PN532 ready");
  }

  // ===== 6. CARD HANDLER SETUP =====
  card_.AddListener(&access_);
  card_.AddListener(&console_);
  if (!standalone_) card_.AddListener(&mqtt_);
  card_.begin();

  int card_count = card_repo_.Count();
  LOGI("Card management: DB-based access control active (%d cards)", card_count);

  // ===== 7. MQTT =====
  // Begin() is deferred to Loop() – starts only once WiFi is connected.

  // ===== 8. READY =====
  io_.StartLedFlash(LedColor::GREEN, 120, 80, 20);
  io_.StartLedFlash(LedColor::RED, 140, 120, 20);
  LOGI("System ready");
}

void App::Loop() {
  io_.Update();
  card_.tick();
  console_.Update();

  wifi_.Update();
  clock_.Update();

  // Standalone-Mode: WiFi+NTP laufen weiter (Uhrzeit-Sync), aber kein MQTT.
  // Im Standalone ist keine Broker-Adresse / kein api_key im NVS provisioniert.
  if (!standalone_) {
    if (!mqtt_started_ && wifi_.IsConnected()) {
      mqtt_.Begin();
      mqtt_started_ = true;
    }
    mqtt_.Update();
  }

  if (io_.ButtonPressed(ButtonId::Btn1)) {
    access_.LogManualOpen();
    io_.StartRelayPulseOpen(1500);
  }
  if(io_.ButtonPressed(ButtonId::Btn2)) LOGI("Button 2 pressed!");
}
