#include "hal/config_store.hpp"

#include <FS.h>
#include <LittleFS.h>

#include <cstdio>

#include "core/registry.hpp"

namespace hal {
namespace {

constexpr char kPath[] = "/device.json";

char buffer[core::kMaxConfigBytes];

bool fail(core::ConfigError& error, const char* reason) {
    std::snprintf(error.path, sizeof error.path, "%s", kPath);
    std::snprintf(error.reason, sizeof error.reason, "%s", reason);
    return false;
}

}  // namespace

bool load_config(core::DeviceConfig& out, core::ConfigError& error) {
    if (!LittleFS.begin(false)) {
        return fail(error, "configuration partition is unreadable or not installed");
    }
    File file = LittleFS.open(kPath, "r");
    if (!file) {
        LittleFS.end();
        return fail(error, "is missing from the configuration image");
    }
    const std::size_t size = file.size();
    const std::size_t read = size <= sizeof buffer ? file.read(reinterpret_cast<std::uint8_t*>(buffer), size) : 0;
    file.close();
    LittleFS.end();
    if (size > sizeof buffer) {
        return fail(error, "is larger than 8 KiB");
    }
    if (read != size) {
        return fail(error, "could not be read");
    }
    return core::parse_config(buffer, size, core::all_dashboards(), out, error);
}

}  // namespace hal
