#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace core {

constexpr std::size_t kMaxScheduleWindows = 8;

struct ScheduleWindow {
    std::uint16_t from_minute;
    std::uint16_t to_minute;  // 1440 represents 24:00 and is valid only as an end.
    std::uint16_t every_minutes;
};

struct Schedule {
    ScheduleWindow windows[kMaxScheduleWindows]{};
    std::size_t count = 0;
};

struct ScheduleError {
    std::size_t window_index = 0;
    char reason[80]{};
};

struct LocalDateTime {
    std::int16_t year;
    std::uint8_t month;
    std::uint8_t day;
    std::uint8_t hour;
    std::uint8_t minute;
};

// The host supplies its timezone-aware calendar conversion; false means the instant
// could not be represented. This keeps the scheduler deterministic and platform-neutral.
using ToLocalTime = bool (*)(void* context, std::int64_t epoch_seconds, LocalDateTime& out);

bool parse_time_of_day(const char* text, bool is_end, std::uint16_t& minute_of_day);
bool valid_local_date_time(const LocalDateTime& value);
bool validate_schedule(const Schedule& schedule, ScheduleError& error);
// True inside an enabled window, including between its ticks.
bool in_schedule_window(std::int64_t epoch, const Schedule& schedule, ToLocalTime to_local,
                         void* context);

// Returns the first scheduled UTC minute strictly after now. A single schedule is
// supplied deliberately: callers schedule only the dashboard currently on screen.
std::optional<std::int64_t> next_update(std::int64_t now_epoch_seconds, const Schedule& schedule,
                                        ToLocalTime to_local, void* context);

// When time is invalid, use the same system-clock counter across wakes and pages.
std::int64_t clock_recovery_due(std::int64_t now,
                                std::optional<std::int64_t> last_failed_attempt);

// No clock: the caller supplies the recovery deadline as `next_due`. A valid clock with no
// next update may use an idle timer, or sleep with button wake only. A due update prevents sleep.
std::optional<std::uint32_t> wake_delay_seconds(std::int64_t now,
                                               std::optional<std::int64_t> next_due,
                                               std::uint16_t idle_check_minutes);

}  // namespace core
