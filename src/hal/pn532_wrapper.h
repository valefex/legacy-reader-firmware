#pragma once
#include <Arduino.h>
#include "config.h"
#include "util/log.h"
#include <PN532.h>   // PN532 + TagInfo/TagType (modified library)
#include <cards/classic/mifare_classic_driver.h>       // Elmü's MIFARE Classic driver
#include <cards/desfire/mifare_desfire_driver.h>       // Elmü's MIFARE DESFire driver
#include <cards/ultralight/mifare_ultralight_driver.h> // Ultralight/NTAG sub-type detection

// Wrapper for PN532 NFC reader with MIFARE Classic and DESFire support.
// Initializes the PN532 chip and provides access to card-type-specific drivers.
class Pn532Wrapper {
public:
  // Initialize PN532 chip (SPI/I2C based on PN532_MODE in config.h)
  // Sets up SAM configuration and passive activation retries
  bool begin(uint8_t pn532_debug = 0);

  // Detect and classify tag (blocking operation)
  // Returns false if no tag present or read error
  bool readTag(TagInfo& out);

  // Access to specialized card drivers (initialized with same bus pins)
  Classic&    classic();      // Only use if last detected tag is MIFARE Classic
  Desfire&    desfire();      // Only use if last detected tag is MIFARE DESFire
  Ultralight& ultralight();  // Only use if last detected tag is MIFARE Ultralight/NTAG

  // Convert TagType enum to human-readable string
  static const char* tagTypeToStr(TagType t);

private:
  PN532  base_;       // Handles PN532 initialization and tag polling
  Classic    classic_;      // Shared bus - configured via Init*() methods, not begin()
  Desfire    desfire_;      // Shared bus - configured via Init*() methods, not begin()
  Ultralight ultralight_;  // Shared bus - configured via Init*() methods, not begin()

  bool busInitDone_ = false;
};
