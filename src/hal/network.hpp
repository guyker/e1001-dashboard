#pragma once

#include <cstdint>

#include "core/config.hpp"
#include "core/schedule.hpp"
#include "ui/view_context.hpp"

namespace hal {

// Station mode; gives up after `timeout_ms`. Leaves the radio off on failure.
bool wifi_connect(const core::WifiConfig& wifi, unsigned timeout_ms);
void wifi_off();

// Applies the POSIX time zone (UTC when not configured), then waits up to `timeout_ms` for
// SNTP while Wi-Fi is connected. Returns true once the clock holds a plausible time.
bool sync_time(const core::TimeConfig& time, unsigned timeout_ms);
bool clock_valid();

std::int64_t now_epoch();
ui::LocalTime local_time(std::int64_t epoch);
// core::ToLocalTime for the configured time zone; `context` is unused.
bool to_local(void* context, std::int64_t epoch, core::LocalDateTime& out);

}  // namespace hal
