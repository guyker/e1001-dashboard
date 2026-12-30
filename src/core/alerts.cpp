#include "core/alerts.hpp"

#include <cstdio>
#include <cstring>

namespace core {
namespace {

constexpr std::int64_t kExpirySeconds = 7 * 24 * 60 * 60;

std::size_t find(const AlertLog& log, AlertKind kind, const char* dashboard_id) {
    for (std::size_t i = 0; i < log.count; ++i) {
        const auto& entry = log.entries[i];
        if (entry.kind == kind && std::strcmp(entry.dashboard_id, dashboard_id) == 0) {
            return i;
        }
    }
    return log.count;
}

void erase(AlertLog& log, std::size_t index) {
    for (std::size_t i = index + 1; i < log.count; ++i) {
        log.entries[i - 1] = log.entries[i];
    }
    log.entries[--log.count] = {};
}

std::size_t eviction_index(const AlertLog& log) {
    for (std::size_t i = 0; i < log.count; ++i) {
        if (!alert_visible(log.entries[i])) {
            return i;
        }
    }
    for (std::size_t i = 0; i < log.count; ++i) {
        if (!alert_active(log.entries[i]) || !alert_unread(log.entries[i])) {
            return i;
        }
    }
    return 0;
}

}  // namespace

bool valid_alert_log(const AlertLog& log) {
    if (log.count > kAlertCapacity) {
        return false;
    }
    for (std::size_t i = 0; i < log.count; ++i) {
        const auto& entry = log.entries[i];
        if (entry.kind > AlertKind::low_battery || entry.state > AlertState::expired ||
            entry.detail > FetchStatus::sensor_error || entry.first_seen < 0 || entry.changed_at < 0 ||
            std::memchr(entry.dashboard_id, '\0', sizeof entry.dashboard_id) == nullptr ||
            (entry.kind == AlertKind::update) != (entry.dashboard_id[0] != '\0')) {
            return false;
        }
    }
    for (std::size_t i = 0; i < log.count; ++i) {
        const auto& entry = log.entries[i];
        if (find(log, entry.kind, entry.dashboard_id) != i) {
            return false;
        }
    }
    return true;
}

bool alert_visible(const AlertEntry& entry) {
    return entry.state != AlertState::expired;
}

bool alert_unread(const AlertEntry& entry) {
    return entry.state == AlertState::unread || entry.state == AlertState::resolved_unread;
}

bool alert_active(const AlertEntry& entry) {
    return entry.state == AlertState::unread || entry.state == AlertState::acknowledged ||
           entry.state == AlertState::expired;
}

bool alert_is_error(const AlertEntry& entry) {
    return entry.kind == AlertKind::time || entry.kind == AlertKind::storage;
}

unsigned unread_alert_count(const AlertLog& log) {
    unsigned count = 0;
    for (std::size_t i = 0; i < log.count; ++i) {
        count += alert_unread(log.entries[i]);
    }
    return count;
}

bool raise_alert(AlertLog& log, AlertKind kind, const char* dashboard_id, FetchStatus detail,
                 std::int64_t now) {
    const auto index = find(log, kind, dashboard_id);
    AlertEntry entry{};
    if (index < log.count) {
        const auto& previous = log.entries[index];
        if (alert_active(previous)) {
            if (previous.detail == detail) {
                return false;
            }
            entry.first_seen = previous.first_seen;
        } else {
            entry.first_seen = now;
        }
        erase(log, index);
    } else {
        entry.first_seen = now;
        if (log.count == kAlertCapacity) {
            erase(log, eviction_index(log));
        }
    }
    entry.kind = kind;
    entry.detail = detail;
    entry.changed_at = now;
    std::snprintf(entry.dashboard_id, sizeof entry.dashboard_id, "%s", dashboard_id);
    log.entries[log.count++] = entry;
    return true;
}

bool resolve_alert(AlertLog& log, AlertKind kind, const char* dashboard_id, std::int64_t now) {
    const auto index = find(log, kind, dashboard_id);
    if (index == log.count || !alert_active(log.entries[index])) {
        return false;
    }
    auto entry = log.entries[index];
    erase(log, index);
    if (alert_visible(entry)) {
        entry.state = alert_unread(entry) ? AlertState::resolved_unread : AlertState::resolved;
        entry.changed_at = now;
        log.entries[log.count++] = entry;
    }
    return true;
}

bool acknowledge_alerts(AlertLog& log, std::int64_t now) {
    bool changed = false;
    std::size_t remaining = log.count;
    for (std::size_t i = 0; i < remaining;) {
        auto entry = log.entries[i];
        if (alert_unread(entry)) {
            erase(log, i);
            entry.state = alert_active(entry) ? AlertState::acknowledged : AlertState::resolved;
            entry.changed_at = now;
            log.entries[log.count++] = entry;
            --remaining;
            changed = true;
        } else {
            ++i;
        }
    }
    return changed;
}

bool expire_alerts(AlertLog& log, std::int64_t now) {
    bool changed = false;
    for (std::size_t i = 0; i < log.count;) {
        auto& entry = log.entries[i];
        if (entry.state == AlertState::unread || entry.state == AlertState::expired || now <= 0) {
            ++i;
            continue;
        }
        if (entry.changed_at == 0) {
            // With no trustworthy event time, start retention when the clock recovers.
            entry.changed_at = now;
            changed = true;
        }
        if (now < entry.changed_at || now - entry.changed_at < kExpirySeconds) {
            ++i;
            continue;
        }
        if (alert_active(entry)) {
            // Remember the still-active fault so routine failures cannot reopen it.
            entry.state = AlertState::expired;
            ++i;
        } else {
            erase(log, i);
        }
        changed = true;
    }
    return changed;
}

}  // namespace core
