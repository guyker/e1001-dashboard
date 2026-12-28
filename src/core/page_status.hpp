#pragma once

#include <cstdint>

#include "core/dashboard.hpp"
#include "core/schedule.hpp"
#include "ui/top_bar.hpp"
#include "ui/view_context.hpp"

// Per-page fetch bookkeeping that drives the top-bar freshness and when to fetch next.
// Times are UTC epoch seconds; local conversion is supplied by the host as for next_update.
namespace core {

struct PageStatus {
    bool has_model = false;     // the page's model holds data that can be drawn
    bool attempted = false;     // a fetch has run since boot
    FetchStatus last_status = FetchStatus::ok;
    std::int64_t last_attempt = 0;
    bool has_update = false;    // a fetch succeeded
    std::int64_t updated = 0;
    ui::LocalTime updated_local{};
};

// Records a finished fetch. A failure keeps the previous data and update time.
void record_fetch(PageStatus& status, FetchStatus result, std::int64_t now,
                  const ui::LocalTime& now_local);

// failed after a failed fetch; stale once a scheduled update has passed since the data was
// fetched; none before any data; fresh otherwise.
ui::Freshness freshness(const PageStatus& status, std::int64_t now, const Schedule& schedule,
                        ToLocalTime to_local, void* context);

// True before the first attempt and once a scheduled update has passed since the last one.
bool fetch_due(const PageStatus& status, std::int64_t now, const Schedule& schedule,
               ToLocalTime to_local, void* context);

}  // namespace core
