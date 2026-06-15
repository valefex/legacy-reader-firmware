// src/storage/nvs_storage.cpp
#include "storage/nvs_storage.h"

#include <nvs.h>
#include <nvs_flash.h>

#undef LOG_TAG
#define LOG_TAG "NVS"
#include "util/log.h"

namespace asys {

bool NvsStorage::Begin() {
  esp_err_t err = nvs_flash_init();

  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    // NVS partition was truncated or needs reformatting
    LOGW("NVS partition needs erasing (err=%d), erasing...", err);
    esp_err_t erase_err = nvs_flash_erase();
    if (erase_err != ESP_OK) {
      LOGE("NVS erase failed: %d", erase_err);
      return false;
    }
    err = nvs_flash_init();
  }

  if (err != ESP_OK) {
    LOGE("NVS init failed: %d", err);
    return false;
  }

  LOGI("NVS initialized successfully");
  return true;
}

// ===== GetString =====
bool NvsStorage::GetString(const char* ns, const char* key, std::string* out) {
  if (!out) return false;

  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
  if (err != ESP_OK) {
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_open(%s) failed: %d", ns, err);
    }
    return false;
  }

  // Get required size
  size_t len = 0;
  err = nvs_get_str(handle, key, nullptr, &len);
  if (err != ESP_OK) {
    nvs_close(handle);
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_get_str(%s:%s) size query failed: %d", ns, key, err);
    }
    return false;
  }

  // Read string (len includes null terminator)
  out->resize(len);
  err = nvs_get_str(handle, key, &(*out)[0], &len);
  nvs_close(handle);

  if (err != ESP_OK) {
    LOGW("nvs_get_str(%s:%s) failed: %d", ns, key, err);
    return false;
  }

  // Remove null terminator from std::string
  if (!out->empty() && out->back() == '\0') {
    out->pop_back();
  }

  return true;
}

// ===== GetU8 =====
bool NvsStorage::GetU8(const char* ns, const char* key, uint8_t* out) {
  if (!out) return false;

  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
  if (err != ESP_OK) {
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_open(%s) failed: %d", ns, err);
    }
    return false;
  }

  err = nvs_get_u8(handle, key, out);
  nvs_close(handle);

  if (err != ESP_OK) {
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_get_u8(%s:%s) failed: %d", ns, key, err);
    }
    return false;
  }

  return true;
}

// ===== GetU32 =====
bool NvsStorage::GetU32(const char* ns, const char* key, uint32_t* out) {
  if (!out) return false;

  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
  if (err != ESP_OK) {
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_open(%s) failed: %d", ns, err);
    }
    return false;
  }

  err = nvs_get_u32(handle, key, out);
  nvs_close(handle);

  if (err != ESP_OK) {
    if (err != ESP_ERR_NVS_NOT_FOUND) {
      LOGW("nvs_get_u32(%s:%s) failed: %d", ns, key, err);
    }
    return false;
  }

  return true;
}

// ===== PutString =====
bool NvsStorage::PutString(const char* ns, const char* key, const std::string& value) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    LOGW("nvs_open(%s) for write failed: %d", ns, err);
    return false;
  }

  err = nvs_set_str(handle, key, value.c_str());
  if (err != ESP_OK) {
    LOGW("nvs_set_str(%s:%s) failed: %d", ns, key, err);
    nvs_close(handle);
    return false;
  }

  err = nvs_commit(handle);
  nvs_close(handle);

  if (err != ESP_OK) {
    LOGW("nvs_commit(%s) failed: %d", ns, err);
    return false;
  }

  return true;
}

// ===== PutU8 =====
bool NvsStorage::PutU8(const char* ns, const char* key, uint8_t value) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    LOGW("nvs_open(%s) for write failed: %d", ns, err);
    return false;
  }

  err = nvs_set_u8(handle, key, value);
  if (err != ESP_OK) {
    LOGW("nvs_set_u8(%s:%s) failed: %d", ns, key, err);
    nvs_close(handle);
    return false;
  }

  err = nvs_commit(handle);
  nvs_close(handle);

  if (err != ESP_OK) {
    LOGW("nvs_commit(%s) failed: %d", ns, err);
    return false;
  }

  return true;
}

// ===== PutU32 =====
bool NvsStorage::PutU32(const char* ns, const char* key, uint32_t value) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    LOGW("nvs_open(%s) for write failed: %d", ns, err);
    return false;
  }

  err = nvs_set_u32(handle, key, value);
  if (err != ESP_OK) {
    LOGW("nvs_set_u32(%s:%s) failed: %d", ns, key, err);
    nvs_close(handle);
    return false;
  }

  err = nvs_commit(handle);
  nvs_close(handle);

  if (err != ESP_OK) {
    LOGW("nvs_commit(%s) failed: %d", ns, err);
    return false;
  }

  return true;
}

// ===== Del =====
bool NvsStorage::Del(const char* ns, const char* key) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open(ns, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    LOGW("nvs_open(%s) for delete failed: %d", ns, err);
    return false;
  }

  err = nvs_erase_key(handle, key);
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
    LOGW("nvs_erase_key(%s:%s) failed: %d", ns, key, err);
    nvs_close(handle);
    return false;
  }

  err = nvs_commit(handle);
  nvs_close(handle);

  if (err != ESP_OK) {
    LOGW("nvs_commit(%s) failed: %d", ns, err);
    return false;
  }

  return true;
}

} // namespace asys
