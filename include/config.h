#ifndef CONFIG_H
#define CONFIG_H
#include <Arduino.h>

// --- Firmware Version ---
#define FIRMWARE_VERSION "1.0.4"

// --- Default Console Password ---
#define ASYS_DEFAULT_CONSOLE_PW  "1111"

// --- PN532 pins ---
// SPI
#define PIN_PN532_SCK    18
#define PIN_PN532_MISO   19
#define PIN_PN532_MOSI   23
#define PIN_PN532_SS     5
// I2C
#define PIN_PN532_IRQ    17
#define PIN_PN532_RST   16


// Button wiring mode
// 1 = Pull-Up wiring (active LOW: pressed == LOW)
// 0 = Pull-Down wiring (active HIGH: pressed == HIGH)
#define BTN_ACTIVE_LOW   0

// Button input pins
#define PIN_BTN_1        26
#define PIN_BTN_2        27

// LED output pins
#define PIN_LED_RED      25
#define PIN_LED_GREEN    33
//#define PIN_LED_BLUE     xx

// Additional output pins
#define PIN_RELAY        14
#endif