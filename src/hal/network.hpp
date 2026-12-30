#pragma once

#include <cstdint>

#include "core/config.hpp"
#include "core/schedule.hpp"
#include "ui/view_context.hpp"

namespace hal {

// Station mode; gives up after `timeout_ms`. Leaves the radio off on failure.
bool wifi_connect(const core::WifiConfig& wifi, unsigned timeout_ms);
void wifi_off();

// Applies the POSIX time zone (UTC when not configured), then checks network time only when
// invalid or older than 24 hours. `synchronized_now` is true only after a new SNTP response.
void configure_timezone(const core::TimeConfig& time);
bool sync_time(const core::TimeConfig& time, unsigned timeout_ms, bool& synchronized_now);
bool clock_valid();
bool valid_epoch(std::int64_t epoch);

std::int64_t now_epoch();
ui::LocalTime local_time(std::int64_t epoch);
// core::ToLocalTime for the configured time zone; `context` is unused.
bool to_local(void* context, std::int64_t epoch, core::LocalDateTime& out);

}  // namespace hal
