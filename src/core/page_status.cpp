#include "core/page_status.hpp"

#include <limits>

namespace core {
namespace {

constexpr std::int64_t kRetryWaitsSeconds[] = {5 * 60, 15 * 60, 30 * 60};
constexpr auto kMaxRetries = sizeof(kRetryWaitsSeconds) / sizeof(kRetryWaitsSeconds[0]);

bool tick_passed(std::int64_t since, std::int64_t now, const Schedule& schedule,
                 ToLocalTime to_local, void* context) {
    const auto next = next_update(since, schedule, to_local, context);
    return next.has_value() && *next <= now;
}

}  // namespace

void record_fetch(PageStatus& status, FetchStatus result, std::int64_t now, bool retry) {
    status.attempted = true;
    status.last_status = result;
    status.last_attempt = now;
    if (!retry) {
        status.last_regular_attempt = now;
    }
    if (!retry || result == FetchStatus::ok) {
        status.retries = 0;
    } else if (status.retries < kMaxRetries) {
        ++status.retries;
    }
    if (result == FetchStatus::ok) {
        status.has_model = true;
        status.has_update = true;
        status.updated = now;
    }
}

std::optional<std::int64_t> retry_deadline(const PageStatus& status, std::int64_t now,
                                          const Schedule& schedule, ToLocalTime to_local,
                                          void* context) {
    if (!status.attempted || status.last_status == FetchStatus::ok ||
        status.last_status == FetchStatus::bad_settings || status.last_status == FetchStatus::no_time ||
        status.retries >= kMaxRetries || status.last_attempt > now ||
        !in_schedule_window(status.last_attempt, schedule, to_local, context)) {
        return std::nullopt;
    }
    const auto wait = kRetryWaitsSeconds[status.retries];
    if (status.last_attempt > std::numeric_limits<std::int64_t>::max() - wait) {
        return std::nullopt;
    }
    const auto deadline = status.last_attempt + wait;
    if (!in_schedule_window(deadline, schedule, to_local, context) ||
        (now > deadline && !in_schedule_window(now, schedule, to_local, context))) {
        return std::nullopt;
    }
    return deadline;
}

std::optional<ScheduledUpdate> choose_update(std::int64_t now, std::optional<std::int64_t> data,
                                             std::optional<std::int64_t> retry,
                                             std::optional<std::int64_t> display) {
    std::optional<ScheduledUpdate> next;
    const auto consider = [&](std::optional<std::int64_t> at, UpdateKind kind) {
        if (at && (!next || (next->at > now && *at < next->at))) {
            next = ScheduledUpdate{*at, kind};
        }
    };
    consider(data, UpdateKind::data);
    consider(retry, UpdateKind::retry);
    consider(display, UpdateKind::display);
    return next;
}

std::optional<std::int64_t> data_age_seconds(const PageStatus& status, std::int64_t now) {
    if (!status.has_model || !status.has_update || status.updated <= 0 || now < status.updated) {
        return std::nullopt;
    }
    return now - status.updated;
}

IndoorSnapshot indoor_snapshot(const DashboardOps& dashboard, const void* model,
                               const PageStatus& status) {
    IndoorSnapshot snapshot;
    if (dashboard.cached_sht4x == nullptr) {
        return snapshot;
    }
    snapshot.sensor_error = status.attempted && status.last_status == FetchStatus::sensor_error;
    if (status.has_model && model != nullptr) {
        snapshot.reading = dashboard.cached_sht4x(model);
        snapshot.sampled_at = snapshot.reading && status.has_update ? status.updated : 0;
    }
    return snapshot;
}

ui::Freshness freshness(const PageStatus& status, std::int64_t now, const Schedule& schedule,
                        ToLocalTime to_local, void* context, std::uint16_t stale_after_minutes) {
    if (status.attempted && status.last_status != FetchStatus::ok) {
        return ui::Freshness::failed;
    }
    if (!status.has_model || !status.has_update) {
        return ui::Freshness::none;
    }
    const auto age = data_age_seconds(status, now);
    if (!age || (stale_after_minutes != 0 && *age >= stale_after_minutes * 60) ||
        tick_passed(status.updated, now, schedule, to_local, context)) {
        return ui::Freshness::stale;
    }
    return ui::Freshness::fresh;
}

std::optional<std::int64_t> next_data_update(const PageStatus& status, const Schedule& schedule,
                                             ToLocalTime to_local, void* context) {
    return next_update(status.last_regular_attempt, schedule, to_local, context);
}

}  // namespace core
