#include "hal/rtc.hpp"

#include <Arduino.h>
#include <Wire.h>

#include <ctime>
#include <sys/time.h>

#include "hal/i2c_bus.hpp"
#include "hal/network.hpp"

namespace hal {
namespace {

constexpr std::uint8_t kRtcAddress = 0x51;
constexpr std::uint8_t kSecondsRegister = 0x02;
constexpr std::int64_t kSecondsPerDay = 86400;

bool from_bcd(std::uint8_t value, std::uint8_t mask, unsigned max, unsigned& result) {
    value &= mask;
    const unsigned ones = value & 0x0F;
    const unsigned tens = (value >> 4) & 0x0F;
    if (ones > 9 || tens > 9) {
        return false;
    }
    result = tens * 10 + ones;
    return result <= max;
}

std::int64_t days_from_civil(int year, unsigned month, unsigned day) {
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
    const unsigned adjusted_month = month > 2 ? month - 3 : month + 9;
    const unsigned day_of_year = (153 * adjusted_month + 2) / 5 + day - 1;
    const unsigned day_of_era =
        year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return static_cast<std::int64_t>(era) * 146097 + day_of_era - 719468;
}

bool valid_date(int year, unsigned month, unsigned day) {
    if (year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1) {
        return false;
    }
    constexpr unsigned kDaysInMonth[] = {31, 28, 31, 30, 31, 30,
                                         31, 31, 30, 31, 30, 31};
    unsigned days = kDaysInMonth[month - 1];
    if (month == 2 && year % 4 == 0) {
        ++days;
    }
    return day <= days;
}

bool read_epoch(std::int64_t& epoch) {
    if (!start_i2c_bus()) {
        return false;
    }
    Wire.beginTransmission(kRtcAddress);
    if (Wire.write(kSecondsRegister) != 1 || Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(kRtcAddress, static_cast<std::uint8_t>(7)) != 7) {
        return false;
    }
    std::uint8_t registers[7]{};
    for (std::uint8_t& value : registers) {
        const int byte = Wire.read();
        if (byte < 0) {
            return false;
        }
        value = static_cast<std::uint8_t>(byte);
    }

    unsigned second = 0;
    unsigned minute = 0;
    unsigned hour = 0;
    unsigned day = 0;
    unsigned weekday = 0;
    unsigned month = 0;
    unsigned year = 0;
    if ((registers[0] & 0x80) != 0 ||
        !from_bcd(registers[0], 0x7F, 59, second) ||
        !from_bcd(registers[1], 0x7F, 59, minute) ||
        !from_bcd(registers[2], 0x3F, 23, hour) ||
        !from_bcd(registers[3], 0x3F, 31, day) ||
        !from_bcd(registers[4], 0x07, 6, weekday) ||
        (registers[5] & 0x80) != 0 ||
        !from_bcd(registers[5], 0x1F, 12, month) ||
        !from_bcd(registers[6], 0xFF, 99, year)) {
        return false;
    }
    const int full_year = 2000 + static_cast<int>(year);
    if (!valid_date(full_year, month, day)) {
        return false;
    }
    epoch = days_from_civil(full_year, month, day) * kSecondsPerDay +
            static_cast<std::int64_t>(hour) * 3600 + minute * 60 + second;
    return valid_epoch(epoch);
}

std::uint8_t to_bcd(unsigned value) {
    return static_cast<std::uint8_t>(((value / 10) << 4) | (value % 10));
}

}  // namespace

bool restore_time_from_rtc() {
    std::int64_t epoch = 0;
    if (!read_epoch(epoch)) {
        return false;
    }
    const timeval time{static_cast<time_t>(epoch), 0};
    return settimeofday(&time, nullptr) == 0;
}

bool write_rtc_time(std::int64_t epoch_seconds) {
    if (!valid_epoch(epoch_seconds) || !start_i2c_bus()) {
        return false;
    }
    const std::time_t timestamp = static_cast<std::time_t>(epoch_seconds);
    std::tm utc{};
    if (gmtime_r(&timestamp, &utc) == nullptr || utc.tm_year + 1900 < 2000 ||
        utc.tm_year + 1900 > 2099) {
        return false;
    }
    const std::uint8_t registers[] = {
        to_bcd(static_cast<unsigned>(utc.tm_sec)),
        to_bcd(static_cast<unsigned>(utc.tm_min)),
        to_bcd(static_cast<unsigned>(utc.tm_hour)),
        to_bcd(static_cast<unsigned>(utc.tm_mday)),
        to_bcd(static_cast<unsigned>(utc.tm_wday)),
        to_bcd(static_cast<unsigned>(utc.tm_mon + 1)),
        to_bcd(static_cast<unsigned>((utc.tm_year + 1900) % 100)),
    };
    Wire.beginTransmission(kRtcAddress);
    if (Wire.write(kSecondsRegister) != 1 || Wire.write(registers, sizeof(registers)) !=
                                                  static_cast<std::size_t>(sizeof(registers)) ||
        Wire.endTransmission() != 0) {
        return false;
    }
    return true;
}

}  // namespace hal
