#include "console/screens/stats_screen.h"

#include <Arduino.h>
#include <esp32-hal-psram.h>

namespace asys::console {

void StatsScreen::OnEnter(ConsoleIO& io, ConsoleContext&) {
  io.Println("\n== Memory Statistics ==");

  io.Printf("Heap Free:  %u bytes\n", ESP.getFreeHeap());
  io.Printf("Heap Size:  %u bytes\n", ESP.getHeapSize());
  io.Printf("Heap Used:  %u bytes (%.1f%%)\n",
            ESP.getHeapSize() - ESP.getFreeHeap(),
            100.0 * (ESP.getHeapSize() - ESP.getFreeHeap()) / ESP.getHeapSize());
  io.Printf("Min Free:   %u bytes\n", ESP.getMinFreeHeap());

  if (ESP.getPsramSize() > 0) {
    io.Printf("\nPSRAM Free: %u bytes\n", ESP.getFreePsram());
    io.Printf("PSRAM Size: %u bytes\n", ESP.getPsramSize());
    io.Printf("PSRAM Used: %u bytes (%.1f%%)\n",
              ESP.getPsramSize() - ESP.getFreePsram(),
              100.0 * (ESP.getPsramSize() - ESP.getFreePsram()) / ESP.getPsramSize());
  }

  io.Printf("\nSketch Size: %u bytes\n", ESP.getSketchSize());
  io.Printf("Sketch Free: %u bytes\n", ESP.getFreeSketchSpace());
  io.Printf("Flash Size:  %u bytes\n", ESP.getFlashChipSize());
  io.Printf("Flash Speed: %u MHz\n", ESP.getFlashChipSpeed() / 1000000);

  io.Print("\nPress Enter to return...");
}

ScreenAction StatsScreen::OnLine(ConsoleIO&, ConsoleContext&, const std::string&) {
  return ScreenAction::Pop();
}

}  // namespace asys::console
