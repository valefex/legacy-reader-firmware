#include "hal/io_handler.h"

// --- Internal helpers --------------------------------------------------

static inline uint32_t Now() { return millis(); }

static void DigitalWriteSafe(int pin, bool level) {
  if (pin >= 0) {
    digitalWrite(pin, level ? HIGH : LOW);
  }
}

// --- LED pin mapping ---------------------------------------------------

int IoHandler::LedPinFor(LedColor color) const {
  switch (color) {
    case LedColor::RED:
    #ifdef PIN_LED_RED
      return PIN_LED_RED;
    #else
      return -1;
    #endif

    case LedColor::GREEN:
    #ifdef PIN_LED_GREEN
      return PIN_LED_GREEN;
    #else
      return -1;
    #endif

    case LedColor::BLUE:
    #ifdef PIN_LED_BLUE
      return PIN_LED_BLUE;
    #else
      return -1;
    #endif
  }
  return -1;
}

bool IoHandler::HasLed(LedColor color) const {
  return LedPinFor(color) >= 0;
}

bool IoHandler::HasButton(ButtonId id) const {
  switch (id) {
    case ButtonId::Btn1:
    #ifdef PIN_BTN_1
      return true;
    #else
      return false;
    #endif
    case ButtonId::Btn2:
    #ifdef PIN_BTN_2
      return true;
    #else
      return false;
    #endif
  }
  return false;
}

// --- Lifecycle ---------------------------------------------------------

IoHandler::IoHandler() = default;

void IoHandler::Begin(uint16_t button_debounce_ms, bool relay_active_high) {
  // Configure LEDs.
  led_red_.pin = LedPinFor(LedColor::RED);
  led_red_.present = led_red_.pin >= 0;
  led_green_.pin = LedPinFor(LedColor::GREEN);
  led_green_.present = led_green_.pin >= 0;
  led_blue_.pin = LedPinFor(LedColor::BLUE);
  led_blue_.present = led_blue_.pin >= 0;

  if (led_red_.present) {
    pinMode(led_red_.pin, OUTPUT);
    DigitalWriteSafe(led_red_.pin, false);
  }
  if (led_green_.present) {
    pinMode(led_green_.pin, OUTPUT);
    DigitalWriteSafe(led_green_.pin, false);
  }
  if (led_blue_.present) {
    pinMode(led_blue_.pin, OUTPUT);
    DigitalWriteSafe(led_blue_.pin, false);
  }

  // Configure buttons.
#ifdef PIN_BTN_1
  #if BTN_ACTIVE_LOW
    pinMode(PIN_BTN_1, INPUT_PULLUP);
    debouncer_btn1_.attach(PIN_BTN_1, INPUT_PULLUP);
  #else
    #ifdef ARDUINO_ARCH_ESP32
      pinMode(PIN_BTN_1, INPUT_PULLDOWN);      // ESP32 supports pulldown
      debouncer_btn1_.attach(PIN_BTN_1, INPUT_PULLDOWN);
    #else
      pinMode(PIN_BTN_1, INPUT);               // external pulldown
      debouncer_btn1_.attach(PIN_BTN_1, INPUT);
    #endif
  #endif
    debouncer_btn1_.interval(button_debounce_ms);
    debouncer_btn1_.update();
    has_btn1_ = true;
#endif

#ifdef PIN_BTN_2
  #if BTN_ACTIVE_LOW
    pinMode(PIN_BTN_2, INPUT_PULLUP);
    debouncer_btn2_.attach(PIN_BTN_2, INPUT_PULLUP);
  #else
    #ifdef ARDUINO_ARCH_ESP32
      pinMode(PIN_BTN_2, INPUT_PULLDOWN);
      debouncer_btn2_.attach(PIN_BTN_2, INPUT_PULLDOWN);
    #else
      pinMode(PIN_BTN_2, INPUT);
      debouncer_btn2_.attach(PIN_BTN_2, INPUT);
    #endif
  #endif
    debouncer_btn2_.interval(button_debounce_ms);
    debouncer_btn2_.update();
    has_btn2_ = true;
#endif

  // Configure relay (optional).
#ifdef PIN_RELAY
  relay_pin_ = PIN_RELAY;
  relay_present_ = true;
  relay_active_high_ = relay_active_high;
  pinMode(relay_pin_, OUTPUT);
  // Default to "closed" at startup.
  RelayClose();
#else
  (void)relay_active_high;  // unused if no relay defined
  relay_present_ = false;
  relay_pin_ = -1;
#endif
}

void IoHandler::Update() {
  // Buttons.
  if (has_btn1_) debouncer_btn1_.update();
  if (has_btn2_) debouncer_btn2_.update();

  const uint32_t now = Now();

  // LED flashing state machines.
  auto step_led = [now](LedState& s) {
    if (!s.present || !s.flashing) return;
    if ((int32_t)(now - s.next_toggle_ms) < 0) return;  // not yet time

    // Toggle LED.
    s.is_on = !s.is_on;
    DigitalWriteSafe(s.pin, s.is_on);

    // When we turn OFF, we consumed one on/off cycle.
    if (!s.is_on) {
      if (s.remaining > 0) s.remaining--;
      if (s.remaining == 0) {
        // Stop flashing and ensure OFF.
        s.flashing = false;
        s.is_on = false;
        DigitalWriteSafe(s.pin, false);
        return;
      }
      // Next period is OFF time after switching OFF.
      s.next_toggle_ms = now + s.off_ms;
    } else {
      // Next period is ON time after switching ON.
      s.next_toggle_ms = now + s.on_ms;
    }
  };

  step_led(led_red_);
  step_led(led_green_);
  step_led(led_blue_);

  // Relay pulse state machine.
  if (relay_present_ && relay_pulsing_) {
    if ((int32_t)(now - relay_pulse_end_ms_) >= 0) {
      // End of pulse: go to the opposite of the pulsed state.
      if (relay_pulse_target_open_) {
        // we were open; now close.
        RelayClose();
      } else {
        // we were close; now open.
        RelayOpen();
      }
      relay_pulsing_ = false;
    }
  }
}

// --- LEDs --------------------------------------------------------------

void IoHandler::LedOn(LedColor color) const {
  const int pin = LedPinFor(color);
  if (pin < 0) return;
  DigitalWriteSafe(pin, true);
}

void IoHandler::LedOff(LedColor color) const {
  const int pin = LedPinFor(color);
  if (pin < 0) return;
  DigitalWriteSafe(pin, false);
}

bool IoHandler::StartLedFlash(LedColor color, uint32_t on_ms, uint32_t off_ms,
                              uint8_t times) {
  LedState* s = nullptr;
  switch (color) {
    case LedColor::RED:   s = &led_red_;   break;
    case LedColor::GREEN: s = &led_green_; break;
    case LedColor::BLUE:  s = &led_blue_;  break;
  }
  if (!s || !s->present || on_ms == 0 || off_ms == 0 || times == 0) return false;

  s->flashing = true;
  s->is_on = false;        // will toggle to ON on first step
  s->on_ms = on_ms;
  s->off_ms = off_ms;
  s->remaining = times;
  s->next_toggle_ms = Now();  // toggle asap
  return true;
}

void IoHandler::StopLedFlash(LedColor color) {
  LedState* s = nullptr;
  switch (color) {
    case LedColor::RED:   s = &led_red_;   break;
    case LedColor::GREEN: s = &led_green_; break;
    case LedColor::BLUE:  s = &led_blue_;  break;
  }
  if (!s || !s->present) return;
  s->flashing = false;
  s->is_on = false;
  DigitalWriteSafe(s->pin, false);
}

// --- Buttons -----------------------------------------------------------

bool IoHandler::ButtonIsDown(ButtonId id) const {
#if BTN_ACTIVE_LOW
  // Pull-Up wiring: pressed == LOW
  if (id == ButtonId::Btn1 && has_btn1_) return debouncer_btn1_.read() == LOW;
  if (id == ButtonId::Btn2 && has_btn2_) return debouncer_btn2_.read() == LOW;
#else
  // Pull-Down wiring: pressed == HIGH
  if (id == ButtonId::Btn1 && has_btn1_) return debouncer_btn1_.read() == HIGH;
  if (id == ButtonId::Btn2 && has_btn2_) return debouncer_btn2_.read() == HIGH;
#endif
  return false;
}

bool IoHandler::ButtonPressed(ButtonId id) {
#if BTN_ACTIVE_LOW
  // Pull-Up wiring: press = HIGH → LOW
  if (id == ButtonId::Btn1 && has_btn1_) return debouncer_btn1_.fell();
  if (id == ButtonId::Btn2 && has_btn2_) return debouncer_btn2_.fell();
#else
  // Pull-Down wiring: press = LOW → HIGH
  if (id == ButtonId::Btn1 && has_btn1_) return debouncer_btn1_.rose();
  if (id == ButtonId::Btn2 && has_btn2_) return debouncer_btn2_.rose();
#endif
  return false;
}

// --- Relay -------------------------------------------------------------

bool IoHandler::RelaySupported() const { return relay_present_; }

bool IoHandler::RelayOpen() {
  if (!relay_present_) return false;
  relay_open_ = true;
  relay_pulsing_ = false;
  DigitalWriteSafe(relay_pin_, relay_active_high_);
  return true;
}

bool IoHandler::RelayClose() {
  if (!relay_present_) return false;
  relay_open_ = false;
  relay_pulsing_ = false;
  DigitalWriteSafe(relay_pin_, !relay_active_high_);
  return true;
}

bool IoHandler::StartRelayPulseOpen(uint32_t ms) {
  if (!relay_present_ || ms == 0) return false;
  RelayOpen();
  relay_pulsing_ = true;
  relay_pulse_target_open_ = true;
  relay_pulse_end_ms_ = Now() + ms;
  return true;
}

bool IoHandler::StartRelayPulseClose(uint32_t ms) {
  if (!relay_present_ || ms == 0) return false;
  RelayClose();
  relay_pulsing_ = true;
  relay_pulse_target_open_ = false;
  relay_pulse_end_ms_ = Now() + ms;
  return true;
}

bool IoHandler::RelayIsOpen() const { return relay_open_; }
