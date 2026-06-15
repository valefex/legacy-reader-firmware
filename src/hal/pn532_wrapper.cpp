#define LOG_TAG "PN532"
#include "hal/pn532_wrapper.h"

bool Pn532Wrapper::begin(uint8_t pnDbg) {
  // Initialize all three drivers with identical bus configuration
  // Note: classic_ and desfire_ use Init*() methods only, not begin()
#if PN532_MODE == 1
  base_.InitHardwareSPI(PIN_PN532_SS,  PIN_PN532_RST);
  classic_.InitHardwareSPI(PIN_PN532_SS, PIN_PN532_RST);
  desfire_.InitHardwareSPI(PIN_PN532_SS, PIN_PN532_RST);
  ultralight_.InitHardwareSPI(PIN_PN532_SS, PIN_PN532_RST);
#elif PN532_MODE == 2
  base_.InitSoftwareSPI(PIN_PN532_SCK, PIN_PN532_MISO, PIN_PN532_MOSI, PIN_PN532_SS, PIN_PN532_RST);
  classic_.InitSoftwareSPI(PIN_PN532_SCK, PIN_PN532_MISO, PIN_PN532_MOSI, PIN_PN532_SS, PIN_PN532_RST);
  desfire_.InitSoftwareSPI(PIN_PN532_SCK, PIN_PN532_MISO, PIN_PN532_MOSI, PIN_PN532_SS, PIN_PN532_RST);
  ultralight_.InitSoftwareSPI(PIN_PN532_SCK, PIN_PN532_MISO, PIN_PN532_MOSI, PIN_PN532_SS, PIN_PN532_RST);
#elif PN532_MODE == 3
  base_.InitI2C(PIN_PN532_RST);
  classic_.InitI2C(PIN_PN532_RST);
  desfire_.InitI2C(PIN_PN532_RST);
  ultralight_.InitI2C(PIN_PN532_RST);
#else
# error "PN532_MODE must be 1 (HW SPI), 2 (SW SPI), or 3 (I2C)"
#endif
  busInitDone_ = true;

  // Initialize PN532 chip and configure SAM (Security Access Module)
  base_.SetDebugLevel(pnDbg);      // 0..2 (library internal debug level)
  base_.begin();
  if (!base_.SamConfig()) {
    LOGE("SAM config failed");
    return false;
  }
  (void)base_.SetPassiveActivationRetries();

  // Read and log firmware version
  byte ic, vhi, vlo, flags;
  if (base_.GetFirmwareVersion(&ic, &vhi, &vlo, &flags)) {
    LOGI("IC=0x%02X FW=%u.%u Flags=0x%02X", ic, vhi, vlo, flags);
  } else {
    LOGW("Firmware version read failed");
  }
  return true;
}

bool Pn532Wrapper::readTag(TagInfo& out) {
  TagInfo tmp{};
  if (!base_.ReadPassiveTargetInfo(&tmp)) {
    return false;               // Read error or timeout
  }
  if (tmp.uid_len == 0) {
    return false;               // No tag present
  }
  out = tmp;
  return true;                  // Tag successfully read
}

Classic& Pn532Wrapper::classic() {
  return classic_;
}
Desfire& Pn532Wrapper::desfire() {
  return desfire_;
}
Ultralight& Pn532Wrapper::ultralight() {
  return ultralight_;
}

const char* Pn532Wrapper::tagTypeToStr(TagType t) {
  switch (t) {
    case TagType::kMifareMini:       return "MIFARE Mini";
    case TagType::kMifareClassic1K:  return "MIFARE Classic 1K";
    case TagType::kMifareClassic4K:  return "MIFARE Classic 4K";
    case TagType::kMifareUltralight: return "MIFARE Ultralight";
    case TagType::kMifarePlusSL2:    return "MIFARE Plus SL2";
    case TagType::kDesfire:          return "DESFire";
    default:                         return "Unknown";
  }
}
