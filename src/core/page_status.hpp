#pragma once

#include <cstdint>
#include <optional>

#include "core/dashboard.hpp"
#include "core/device_snapshot.hpp"
#include "core/schedule.hpp"
#include "ui/top_bar.hpp"

// Per-page fetch bookkeeping that drives the top-bar freshness and when to fetch next.
// Times are UTC epoch seconds; local conversion is supplied by the host as for next_update.
namespace core {

struct PageStatus {
    bool has_model = false;     // the page's model holds data that can be drawn
    bool attempted = false;     // a fetch has run since boot
    FetchStatus last_status = FetchStatus::ok;
    std::int64_t last_attempt = 0;
    std::int64_t last_regular_attempt = 0;  // retries do not consume regular data ticks
    bool has_update = false;    // a fetch succeeded
    std::int64_t updated = 0;
    std::uint8_t retries = 0;
};

// Records a finished fetch. A failure keeps the previous data and update time.
void record_fetch(PageStatus& status, FetchStatus result, std::int64_t now, bool retry = false);

// Call only while the device clock is valid. A scheduled fetch takes priority at its tick.
std::optional<std::int64_t> retry_deadline(const PageStatus& status, std::int64_t now,
                                          const Schedule& schedule, ToLocalTime to_local,
                                          void* context);

enum class UpdateKind : std::uint8_t { data, retry, display };

struct ScheduledUpdate {
    std::int64_t at;
    UpdateKind kind;
};

// Coalesce pending work in priority order once due; otherwise pick the earliest deadline.
std::optional<ScheduledUpdate> choose_update(std::int64_t now, std::optional<std::int64_t> data,
                                             std::optional<std::int64_t> retry,
                                             std::optional<std::int64_t> display);

std::optional<std::int64_t> data_age_seconds(const PageStatus& status, std::int64_t now);

IndoorSnapshot indoor_snapshot(const DashboardOps& dashboard, const void* model,
                               const PageStatus& status);

// failed after a failed fetch; stale once a scheduled update has passed since the data was
// fetched or the optional age threshold is reached; none before any successful data.
ui::Freshness freshness(const PageStatus& status, std::int64_t now, const Schedule& schedule,
                        ToLocalTime to_local, void* context, std::uint16_t stale_after_minutes = 0);

// First calendar tick after the last non-retry fetch; the caller handles first fetch/time recovery.
std::optional<std::int64_t> next_data_update(const PageStatus& status, const Schedule& schedule,
                                             ToLocalTime to_local, void* context);

}  // namespace core
