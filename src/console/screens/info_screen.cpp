#include "console/screens/info_screen.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_chip_info.h>
#include <esp_mac.h>

namespace asys::console {

void InfoScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Println("\n== System Info ==");

  io.Printf("WiFi MAC:   %s\n", WiFi.macAddress().c_str());

  uint8_t bt_mac[6] = {0};
  if (esp_read_mac(bt_mac, ESP_MAC_BT) == ESP_OK) {
    io.Printf("BT MAC:     %02X:%02X:%02X:%02X:%02X:%02X\n",
              bt_mac[0], bt_mac[1], bt_mac[2], bt_mac[3], bt_mac[4], bt_mac[5]);
  } else {
    io.Println("BT MAC:     ---");
  }

  const uint32_t uptime_s = millis() / 1000;
  io.Printf("Uptime:     %ud %02u:%02u:%02u\n",
            uptime_s / 86400, (uptime_s % 86400) / 3600,
            (uptime_s % 3600) / 60, uptime_s % 60);

  esp_chip_info_t chip_info;
  esp_chip_info(&chip_info);
  io.Printf("Chip Model: ESP32 rev %d\n", chip_info.revision);
  io.Printf("CPU Cores:  %d\n", chip_info.cores);
  io.Printf("CPU Freq:   %u MHz\n", ESP.getCpuFreqMHz());

  io.Print("Features:   ");
  if (chip_info.features & CHIP_FEATURE_WIFI_BGN) io.Print("WiFi ");
  if (chip_info.features & CHIP_FEATURE_BT)       io.Print("BT ");
  if (chip_info.features & CHIP_FEATURE_BLE)      io.Print("BLE ");
  io.Println();

  io.Printf("SDK Ver:    %s\n", ESP.getSdkVersion());

  io.Print("\nPress Enter to return...");
}

ScreenAction InfoScreen::OnLine(ConsoleIO&, ConsoleContext&, const std::string&) {
  return ScreenAction::Pop();
}

}  // namespace asys::console
