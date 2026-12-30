#pragma once

#include <cstddef>
#include <cstdint>

#include "core/dashboard.hpp"

namespace core {

inline constexpr std::size_t kAlertCapacity = 8;
inline constexpr std::uint16_t kAlertSchemaVersion = 1;

enum class AlertKind : std::uint8_t { time, storage, indoor, update, low_battery };
enum class AlertState : std::uint8_t { unread, acknowledged, resolved_unread, resolved, expired };

struct AlertEntry {
    std::int64_t first_seen = 0;
    std::int64_t changed_at = 0;
    char dashboard_id[33]{};
    AlertKind kind = AlertKind::time;
    AlertState state = AlertState::unread;
    FetchStatus detail = FetchStatus::ok;
};

struct AlertLog {
    AlertEntry entries[kAlertCapacity]{};
    std::uint8_t count = 0;  // oldest transition first
};

bool valid_alert_log(const AlertLog& log);
bool alert_visible(const AlertEntry& entry);
bool alert_unread(const AlertEntry& entry);
bool alert_active(const AlertEntry& entry);
bool alert_is_error(const AlertEntry& entry);
unsigned unread_alert_count(const AlertLog& log);

// Return true only for a changed record; a repeat of the same active fault is a no-op.
bool raise_alert(AlertLog& log, AlertKind kind, const char* dashboard_id, FetchStatus detail,
                 std::int64_t now);
bool resolve_alert(AlertLog& log, AlertKind kind, const char* dashboard_id, std::int64_t now);
bool acknowledge_alerts(AlertLog& log, std::int64_t now);
bool expire_alerts(AlertLog& log, std::int64_t now);

}  // namespace core
