#pragma once

#include <string>

#include "storage/nvs_storage.h"

namespace asys::console::auth {

bool VerifyPassword(NvsStorage& nvs, const std::string& input);

bool SetPassword(NvsStorage& nvs, const std::string& pw);

void EnsureDefaultPassword(NvsStorage& nvs);

}  // namespace asys::console::auth
