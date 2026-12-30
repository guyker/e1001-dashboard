#pragma once

#include <cstddef>
#include <cstdint>

namespace core {
struct DeviceSnapshot;
}

namespace ui {

// Local wall-clock time as shown on screen. Produced by the app (device clock) or by
// sample data (preview); views never read a clock themselves.
struct LocalTime {
    std::int16_t year;
    std::uint8_t month;    // 1..12
    std::uint8_t day;      // 1..31
    std::uint8_t weekday;  // 0 = Sunday
    std::uint8_t hour;     // 0..23
    std::uint8_t minute;   // 0..59
};

// What a dashboard view may know about its surroundings besides its own model.
struct ViewContext {
    const core::DeviceSnapshot& device;
};

const char* weekday_short(std::uint8_t weekday);  // "Sun"
const char* weekday_long(std::uint8_t weekday);   // "Sunday"
const char* month_long(std::uint8_t month);       // "December"

// Writes "HH:MM" (24 h). `out` must hold at least 6 characters.
void format_clock(char* out, std::size_t size, std::uint8_t hour, std::uint8_t minute);
// Writes minutes since midnight as "HH:MM".
void format_minutes(char* out, std::size_t size, std::uint16_t minutes_of_day);

int day_of_year(const LocalTime& t);    // 1..366
int days_in_year(std::int16_t year);    // 365 or 366
int iso_week(const LocalTime& t);       // 1..53

}  // namespace ui
