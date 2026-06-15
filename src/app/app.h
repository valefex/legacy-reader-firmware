#pragma once
#include <Arduino.h>
#include "config.h"
#include "util/log.h"

// HAL
#include "hal/io_handler.h"
#include "hal/pn532_wrapper.h"

// Services
#include "services/card_handler.h"
#include "services/access_handler.h"
#include "services/wifi_manager.h"
#include "services/clock.h"

// Setup (provisioning)
#include "setup/setup_mode.h"

// Storage & Repos
#include "storage/nvs_storage.h"
#include "storage/db.h"
#include "repo/card_repo.h"
#include "repo/permission_repo.h"
#include "repo/holiday_repo.h"

// Console
#include "console/serial_console.h"
#include "util/key_store.h"

// Enrollment
#include "services/classic_enroll.h"
#include "services/desfire_enroll.h"

// Network
#include "net/mqtt_client.h"

class App {
public:
  App();
  void Begin();
  void Loop();

private:
  IoHandler     io_;
  Pn532Wrapper  nfc_;
  asys::NvsStorage      nvs_;
  asys::KeyStore        key_store_{nvs_};
  CardHandler   card_;
  asys::ClassicEnroller enroller_{nfc_, key_store_};
  asys::DesfireEnroller df_enroller_{nfc_, key_store_};
  asys::Db              db_;
  asys::CardRepo        card_repo_{db_};
  asys::PermissionRepo  perm_repo_{db_};
  asys::HolidayRepo     holiday_repo_{db_};

  // Services
  asys::WiFiManager     wifi_{nvs_};
  asys::Clock           clock_;
  AccessHandler         access_{io_, card_repo_, perm_repo_, clock_, holiday_repo_};
  asys::SerialConsole   console_;

  // Provisioning (only active before first successful setup)
  asys::SetupMode       setup_mode_{nvs_};

  // Backend communication
  asys::MqttClient      mqtt_{nvs_, card_repo_, perm_repo_, clock_, holiday_repo_};
  bool                  mqtt_started_ = false;

  bool                  standalone_   = false;  // set from NVS "system"/"mode" at boot
};