#pragma once

#include <cstdint>
#include <optional>

#include "core/sht4x.hpp"
#include "ui/view_context.hpp"

namespace core {

enum class TimeSource : std::uint8_t { unknown, system, rtc, ntp };
enum class WifiResult : std::uint8_t { not_attempted, success, failed };

struct TimeSnapshot {
    ui::LocalTime local{};
    std::int64_t epoch_seconds = 0;
    TimeSource source = TimeSource::unknown;
};

struct IndoorSnapshot {
    std::optional<sht4x::Reading> reading;
    std::int64_t sampled_at = 0;
    bool sensor_error = false;
};

struct ConnectivitySnapshot {
    // Station connection result, not the current radio state.
    WifiResult last_result = WifiResult::not_attempted;
    std::int64_t last_attempt_at = 0;
    std::int64_t last_success_at = 0;
    bool has_success = false;
};

struct BatterySnapshot {
    int percent = -1;
    bool low = false;
    std::int64_t sampled_at = 0;
    std::optional<std::uint16_t> millivolts{};
};

// UTC timestamps are in seconds; zero means time was unavailable. No snapshot performs I/O.
struct DeviceSnapshot {
    TimeSnapshot time;
    IndoorSnapshot indoor;
    ConnectivitySnapshot connectivity;
    BatterySnapshot battery;
};

}  // namespace core
