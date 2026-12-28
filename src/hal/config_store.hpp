#pragma once

#include "core/config.hpp"

namespace hal {

// Reads and validates /device.json from the LittleFS "spiffs" partition without ever
// formatting it. On failure `error` says what to fix and `out` is unchanged.
bool load_config(core::DeviceConfig& out, core::ConfigError& error);

}  // namespace hal
