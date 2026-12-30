#include "core/schedule.hpp"

#include <cstdio>
#include <limits>

namespace core {
namespace {

constexpr std::uint16_t kMinutesPerDay = 24 * 60;
constexpr std::int64_t kSearchHorizonSeconds = 8 * 24 * 60 * 60;
constexpr std::int64_t kClockRecoverySeconds = 60 * 60;

struct Segment {
    std::uint16_t from;
    std::uint16_t to;
};

std::size_t split_window(const ScheduleWindow& window, Segment (&segments)[2]) {
    if (window.from_minute < window.to_minute) {
        segments[0] = {window.from_minute, window.to_minute};
        return 1;
    }

    segments[0] = {window.from_minute, kMinutesPerDay};
    if (window.to_minute == 0) {
        return 1;
    }
    segments[1] = {0, window.to_minute};
    return 2;
}

bool segments_overlap(const Segment& left, const Segment& right) {
    return left.from < right.to && right.from < left.to;
}

std::optional<std::uint16_t> window_elapsed(const ScheduleWindow& window, std::uint16_t minute) {
    if (window.every_minutes == 0) {
        return std::nullopt;
    }
    if (window.from_minute < window.to_minute) {
        if (minute >= window.from_minute && minute < window.to_minute) {
            return minute - window.from_minute;
        }
    } else if (minute >= window.from_minute) {
        return minute - window.from_minute;
    } else if (minute < window.to_minute) {
        return kMinutesPerDay - window.from_minute + minute;
    }
    return std::nullopt;
}

}  // namespace

bool parse_time_of_day(const char* text, bool is_end, std::uint16_t& minute_of_day) {
    if (text == nullptr || text[0] == '\0' || text[1] == '\0' || text[2] == '\0' ||
        text[3] == '\0' || text[4] == '\0' || text[5] != '\0' || text[2] != ':') {
        return false;
    }
    for (std::size_t i = 0; i < 5; ++i) {
        if (i != 2 && (text[i] < '0' || text[i] > '9')) {
            return false;
        }
    }

    const unsigned hour = static_cast<unsigned>((text[0] - '0') * 10 + (text[1] - '0'));
    const unsigned minute = static_cast<unsigned>((text[3] - '0') * 10 + (text[4] - '0'));
    if (minute > 59 || hour > 24 || (hour == 24 && (!is_end || minute != 0))) {
        return false;
    }

    minute_of_day = static_cast<std::uint16_t>(hour * 60 + minute);
    return true;
}

bool valid_local_date_time(const LocalDateTime& value) {
    if (value.year < 1 || value.year > 9999 || value.month < 1 || value.month > 12 ||
        value.hour > 23 || value.minute > 59) {
        return false;
    }

    constexpr std::uint8_t kDaysPerMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    std::uint8_t max_day = kDaysPerMonth[value.month - 1];
    const bool leap_year = (value.year % 4 == 0) && ((value.year % 100 != 0) || (value.year % 400 == 0));
    if (value.month == 2 && leap_year) {
        max_day = 29;
    }
    return value.day >= 1 && value.day <= max_day;
}

bool in_schedule_window(std::int64_t epoch, const Schedule& schedule, ToLocalTime to_local,
                        void* context) {
    LocalDateTime local{};
    if (schedule.count == 0 || schedule.count > kMaxScheduleWindows || to_local == nullptr ||
        !to_local(context, epoch, local) || !valid_local_date_time(local)) {
        return false;
    }
    const auto minute = static_cast<std::uint16_t>(local.hour * 60 + local.minute);
    for (std::size_t i = 0; i < schedule.count; ++i) {
        if (window_elapsed(schedule.windows[i], minute)) {
            return true;
        }
    }
    return false;
}

bool validate_schedule(const Schedule& schedule, ScheduleError& error) {
    error = {};
    if (schedule.count > kMaxScheduleWindows) {
        std::snprintf(error.reason, sizeof(error.reason), "too many schedule windows");
        return false;
    }

    for (std::size_t i = 0; i < schedule.count; ++i) {
        const ScheduleWindow& window = schedule.windows[i];
        if (window.from_minute >= kMinutesPerDay) {
            error.window_index = i;
            std::snprintf(error.reason, sizeof(error.reason), "from must be between 00:00 and 23:59");
            return false;
        }
        if (window.to_minute > kMinutesPerDay) {
            error.window_index = i;
            std::snprintf(error.reason, sizeof(error.reason), "to must be between 00:00 and 24:00");
            return false;
        }
        if (window.from_minute == window.to_minute) {
            error.window_index = i;
            std::snprintf(error.reason, sizeof(error.reason), "window must have a nonzero duration");
            return false;
        }
        if (window.every_minutes > kMinutesPerDay) {
            error.window_index = i;
            std::snprintf(error.reason, sizeof(error.reason), "every must be between 0 and 1440");
            return false;
        }
    }

    for (std::size_t i = 0; i < schedule.count; ++i) {
        Segment left_segments[2]{};
        const std::size_t left_count = split_window(schedule.windows[i], left_segments);
        for (std::size_t j = i + 1; j < schedule.count; ++j) {
            Segment right_segments[2]{};
            const std::size_t right_count = split_window(schedule.windows[j], right_segments);
            for (std::size_t left = 0; left < left_count; ++left) {
                for (std::size_t right = 0; right < right_count; ++right) {
                    if (segments_overlap(left_segments[left], right_segments[right])) {
                        error.window_index = j;
                        std::snprintf(error.reason, sizeof(error.reason), "window overlaps window %u",
                                      static_cast<unsigned>(i));
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

std::optional<std::int64_t> next_update(std::int64_t now_epoch_seconds, const Schedule& schedule,
                                        ToLocalTime to_local, void* context) {
    ScheduleError error{};
    if (to_local == nullptr || !validate_schedule(schedule, error)) {
        return std::nullopt;
    }

    bool has_enabled_window = false;
    for (std::size_t i = 0; i < schedule.count; ++i) {
        has_enabled_window = has_enabled_window || schedule.windows[i].every_minutes != 0;
    }
    if (!has_enabled_window || now_epoch_seconds >
                                   std::numeric_limits<std::int64_t>::max() - kSearchHorizonSeconds - 60) {
        return std::nullopt;
    }

    const std::int64_t quotient = now_epoch_seconds / 60;
    const std::int64_t remainder = now_epoch_seconds % 60;
    std::int64_t candidate_minute = quotient + (remainder >= 0 ? 1 : 0);
    std::int64_t candidate_seconds = candidate_minute * 60;
    for (std::int64_t elapsed = 0; elapsed < kSearchHorizonSeconds; elapsed += 60) {
        LocalDateTime local{};
        if (!to_local(context, candidate_seconds, local) || !valid_local_date_time(local)) {
            return std::nullopt;
        }

        const std::uint16_t minute =
            static_cast<std::uint16_t>(static_cast<unsigned>(local.hour) * 60U + local.minute);
        for (std::size_t i = 0; i < schedule.count; ++i) {
            const auto& window = schedule.windows[i];
            const auto window_minute = window_elapsed(window, minute);
            if (window_minute && *window_minute % window.every_minutes == 0) {
                return candidate_seconds;
            }
        }

        ++candidate_minute;
        candidate_seconds += 60;
    }
    return std::nullopt;
}

std::int64_t clock_recovery_due(std::int64_t now,
                                std::optional<std::int64_t> last_failed_attempt) {
    if (!last_failed_attempt || *last_failed_attempt > now) {
        return now;
    }
    constexpr auto kLatestAttempt = std::numeric_limits<std::int64_t>::max() - kClockRecoverySeconds;
    return *last_failed_attempt > kLatestAttempt ? std::numeric_limits<std::int64_t>::max()
                                                : *last_failed_attempt + kClockRecoverySeconds;
}

std::optional<std::uint32_t> wake_delay_seconds(std::int64_t now,
                                               std::optional<std::int64_t> next_due,
                                               std::uint16_t idle_check_minutes) {
    if (!next_due) {
        return idle_check_minutes == 0 ? std::nullopt
                                       : std::optional<std::uint32_t>{idle_check_minutes * 60U};
    }
    if (*next_due <= now) {
        return 0;
    }
    const auto delay = static_cast<std::uint64_t>(*next_due) - static_cast<std::uint64_t>(now);
    return static_cast<std::uint32_t>(delay > UINT32_MAX ? UINT32_MAX : delay);
}

}  // namespace core
