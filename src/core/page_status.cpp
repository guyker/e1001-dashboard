#include "core/page_status.hpp"

namespace core {
namespace {

bool tick_passed(std::int64_t since, std::int64_t now, const Schedule& schedule,
                 ToLocalTime to_local, void* context) {
    const auto next = next_update(since, schedule, to_local, context);
    return next.has_value() && *next <= now;
}

}  // namespace

void record_fetch(PageStatus& status, FetchStatus result, std::int64_t now,
                  const ui::LocalTime& now_local) {
    status.attempted = true;
    status.last_status = result;
    status.last_attempt = now;
    if (result == FetchStatus::ok) {
        status.has_model = true;
        status.has_update = true;
        status.updated = now;
        status.updated_local = now_local;
    }
}

ui::Freshness freshness(const PageStatus& status, std::int64_t now, const Schedule& schedule,
                        ToLocalTime to_local, void* context) {
    if (status.attempted && status.last_status != FetchStatus::ok) {
        return ui::Freshness::failed;
    }
    if (!status.has_model || !status.has_update) {
        return ui::Freshness::none;
    }
    if (status.has_update && tick_passed(status.updated, now, schedule, to_local, context)) {
        return ui::Freshness::stale;
    }
    return ui::Freshness::fresh;
}

bool fetch_due(const PageStatus& status, std::int64_t now, const Schedule& schedule,
               ToLocalTime to_local, void* context) {
    return !status.attempted || tick_passed(status.last_attempt, now, schedule, to_local, context);
}

}  // namespace core
