#include "ui/view_context.hpp"

#include <cstdio>

namespace ui {
namespace {

constexpr const char* kWeekdaysShort[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
constexpr const char* kWeekdaysLong[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                         "Thursday", "Friday", "Saturday"};
constexpr const char* kMonthsLong[] = {"January", "February", "March",     "April",
                                       "May",     "June",     "July",      "August",
                                       "September", "October", "November", "December"};

}  // namespace

const char* weekday_short(std::uint8_t weekday) {
    return weekday < 7 ? kWeekdaysShort[weekday] : "?";
}

const char* weekday_long(std::uint8_t weekday) {
    return weekday < 7 ? kWeekdaysLong[weekday] : "?";
}

const char* month_long(std::uint8_t month) {
    return month >= 1 && month <= 12 ? kMonthsLong[month - 1] : "?";
}

void format_clock(char* out, std::size_t size, std::uint8_t hour, std::uint8_t minute) {
    std::snprintf(out, size, "%02u:%02u", static_cast<unsigned>(hour % 24),
                  static_cast<unsigned>(minute % 60));
}

void format_minutes(char* out, std::size_t size, std::uint16_t minutes_of_day) {
    format_clock(out, size, static_cast<std::uint8_t>(minutes_of_day / 60),
                 static_cast<std::uint8_t>(minutes_of_day % 60));
}

int days_in_year(std::int16_t year) {
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return leap ? 366 : 365;
}

int day_of_year(const LocalTime& t) {
    constexpr int kDaysBeforeMonth[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    const int month = t.month >= 1 && t.month <= 12 ? t.month : 1;
    const int leap_day = month > 2 && days_in_year(t.year) == 366 ? 1 : 0;
    return kDaysBeforeMonth[month - 1] + leap_day + t.day;
}

namespace {

// Weekday (0 = Sunday) of 31 December of `year`, used for ISO week counts.
int december31_weekday(int year) {
    return (year + year / 4 - year / 100 + year / 400) % 7;
}

int iso_weeks_in_year(int year) {
    return december31_weekday(year) == 4 || december31_weekday(year - 1) == 3 ? 53 : 52;
}

}  // namespace

int iso_week(const LocalTime& t) {
    const int iso_weekday = t.weekday == 0 ? 7 : t.weekday;
    const int week = (day_of_year(t) - iso_weekday + 10) / 7;
    if (week < 1) {
        return iso_weeks_in_year(t.year - 1);
    }
    if (week > iso_weeks_in_year(t.year)) {
        return 1;
    }
    return week;
}

}  // namespace ui
