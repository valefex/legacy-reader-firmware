#ifndef PROJECT_HAL_IO_HANDLER_H_
#define PROJECT_HAL_IO_HANDLER_H_

#include <Arduino.h>
#include <Bounce2.h>
#include <cstdint>
#include "config.h"

// Logical LED colors supported by the board.
// Blue is optional and compiled in only if PIN_LED_BLUE is defined.
enum class LedColor : uint8_t {
  RED = 0,
  GREEN,
  BLUE
};

// Identifiers for the two buttons.
enum class ButtonId : uint8_t {
  Btn1 = 0,
  Btn2
};

// IoHandler centralizes LEDs, debounced buttons, and a relay.
// All pin numbers come from config.h (#define PIN_*).
// All operations are non-blocking; call Update() frequently.
class IoHandler {
 public:
  IoHandler();

  // Initialize pin modes, default output states and debouncers.
  // - button_debounce_ms: debounce time for Bounce2.
  // - relay_active_high:  true if "open" means driving the pin HIGH.
  void Begin(uint16_t button_debounce_ms = 30, bool relay_active_high = true);

  // Advance non-blocking state machines (LED flashing and relay pulses).
  // Should be called every loop iteration.
  void Update();

  // Switch LED on (immediate, non-blocking).
  void LedOn(LedColor color) const;
  // Switch LED off (immediate, non-blocking).
  void LedOff(LedColor color) const;

  // Start/stop a non-blocking flash pattern: ON for on_ms, OFF for off_ms,
  // repeated 'times' times. Returns false if the LED is not present.
  bool StartLedFlash(LedColor color, uint32_t on_ms, uint32_t off_ms,
                     uint8_t times = 1);
  void StopLedFlash(LedColor color);

  // Button API.
  bool ButtonIsDown(ButtonId id) const;  // debounced level
  bool ButtonPressed(ButtonId id);       // edge (fell/rose): true once per press

  // Relay API (no-ops/false if PIN_RELAY is not defined).
  bool RelaySupported() const;
  bool RelayOpen();    // drive to "open" level
  bool RelayClose();   // drive to "close" level

  // Start non-blocking pulses; returns false if no relay.
  bool StartRelayPulseOpen(uint32_t ms);   // open for ms, then close
  bool StartRelayPulseClose(uint32_t ms);  // close for ms, then open

  // Query current logical state of relay output.
  bool RelayIsOpen() const;

 private:
  // Internal helpers.
  int LedPinFor(LedColor color) const;
  bool HasLed(LedColor color) const;
  bool HasButton(ButtonId id) const;

  // LED flashing state machine per color.
  struct LedState {
    int pin = -1;
    bool present = false;
    bool flashing = false;
    bool is_on = false;
    uint32_t on_ms = 0;
    uint32_t off_ms = 0;
    uint8_t remaining = 0;        // pairs of on/off counted as 1
    uint32_t next_toggle_ms = 0;  // wall-clock when to toggle next
  };

  LedState led_red_;
  LedState led_green_;
  LedState led_blue_;

  // Button debouncers and presence flags.
  Bounce debouncer_btn1_;
  Bounce debouncer_btn2_;
  bool has_btn1_ = false;
  bool has_btn2_ = false;

  // Relay state machine.
  int relay_pin_ = -1;
  bool relay_present_ = false;
  bool relay_active_high_ = true;

  bool relay_open_ = false;            // current logical state
  bool relay_pulsing_ = false;         // active pulse in progress
  bool relay_pulse_target_open_ = true;
  uint32_t relay_pulse_end_ms_ = 0;
};

#endif  // PROJECT_HAL_IO_HANDLER_H_
