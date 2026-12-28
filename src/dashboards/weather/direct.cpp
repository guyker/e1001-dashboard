#include <cmath>
#include <cstdio>
#include <cstring>

#include "dashboards/weather/model.hpp"
#include "dashboards/weather/open_meteo.hpp"

namespace dashboards::weather {
namespace {

using core::FetchStatus;

// The client owns 24 KiB of buffers; static storage keeps them off the task stack and heap.
OpenMeteo client;
WeatherTime current_time;
float current_values[kCurrentFieldCount];
WeatherTime daily_times[Model::kDays];
float daily_values[Model::kDays * kDailyFieldCount];

FetchStatus to_fetch_status(WeatherStatus status) {
    switch (status) {
        case WeatherStatus::ok: return FetchStatus::ok;
        case WeatherStatus::bad_settings:
        case WeatherStatus::invalid_range:
        case WeatherStatus::insufficient_storage: return FetchStatus::bad_settings;
        case WeatherStatus::no_network: return FetchStatus::no_network;
        case WeatherStatus::timeout: return FetchStatus::timeout;
        case WeatherStatus::http_error: return FetchStatus::http_error;
        case WeatherStatus::response_too_large:
        case WeatherStatus::invalid_response: return FetchStatus::parse_error;
    }
    return FetchStatus::parse_error;
}

float value(const float* row, ForecastGroup group, const char* name) {
    const std::size_t index = field_index(group, name);
    return index < field_count(group) ? row[index] : NAN;
}

bool to_int(float v, long low, long high, long& out) {
    if (!std::isfinite(v)) {
        return false;
    }
    const long rounded = std::lround(v);
    if (rounded < low || rounded > high) {
        return false;
    }
    out = rounded;
    return true;
}

bool to_code(float v, std::uint8_t& out) {
    long code = 0;
    if (!to_int(v, 0, 99, code) || std::trunc(v) != v) {
        return false;
    }
    out = static_cast<std::uint8_t>(code);
    return true;
}

bool to_temp(float v, std::int16_t& out) {
    long t = 0;
    if (!to_int(v, -200, 200, t)) {
        return false;
    }
    out = static_cast<std::int16_t>(t);
    return true;
}

std::uint8_t to_pct(float v) {
    long pct = 0;
    return to_int(v, 0, 100, pct) ? static_cast<std::uint8_t>(pct) : kUnknownPct;
}

// "YYYY-MM-DD..." → 0 = Sunday (Sakamoto's method).
bool weekday_of(const char* date, std::uint8_t& out) {
    int y = 0;
    int m = 0;
    int d = 0;
    if (std::sscanf(date, "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) {
        return false;
    }
    static constexpr int kOffsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) {
        --y;
    }
    out = static_cast<std::uint8_t>((y + y / 4 - y / 100 + y / 400 + kOffsets[m - 1] + d) % 7);
    return true;
}

// "YYYY-MM-DDTHH:MM" → minutes since local midnight.
bool minutes_of(const char* stamp, std::uint16_t& out) {
    if (std::strlen(stamp) != 16 || stamp[10] != 'T') {
        return false;
    }
    int h = 0;
    int m = 0;
    if (std::sscanf(stamp + 11, "%2d:%2d", &h, &m) != 2 || h > 23 || m > 59 || h < 0 || m < 0) {
        return false;
    }
    out = static_cast<std::uint16_t>(h * 60 + m);
    return true;
}

bool map_current(const float* row, Model& m) {
    constexpr auto g = ForecastGroup::current;
    long humidity = 0;
    long wind = 0;
    long direction = 0;
    long is_day = 0;
    if (!to_temp(value(row, g, "temperature_2m"), m.temperature) ||
        !to_temp(value(row, g, "apparent_temperature"), m.feels_like) ||
        !to_code(value(row, g, "weather_code"), m.weather_code) ||
        !to_int(value(row, g, "relative_humidity_2m"), 0, 100, humidity) ||
        !to_int(value(row, g, "is_day"), 0, 1, is_day) ||
        !to_int(value(row, g, "wind_speed_10m"), 0, 999, wind) ||
        !to_int(value(row, g, "wind_direction_10m"), 0, 360, direction)) {
        return false;
    }
    m.humidity_pct = static_cast<std::uint8_t>(humidity);
    m.is_day = is_day == 1;
    m.wind_speed = static_cast<std::uint16_t>(wind);
    m.wind_from_deg = static_cast<std::uint16_t>(direction % 360);
    return true;
}

bool map_days(Model& m) {
    constexpr auto g = ForecastGroup::daily;
    for (int i = 0; i < Model::kDays; ++i) {
        const float* row = daily_values + i * kDailyFieldCount;
        DayForecast& day = m.days[i];
        if (!weekday_of(daily_times[i].time, day.weekday) ||
            !to_code(value(row, g, "weather_code"), day.weather_code) ||
            !to_temp(value(row, g, "temperature_2m_max"), day.high) ||
            !to_temp(value(row, g, "temperature_2m_min"), day.low)) {
            return false;
        }
        day.precip_pct = to_pct(value(row, g, "precipitation_probability_max"));
    }
    m.high = m.days[0].high;
    m.low = m.days[0].low;
    m.precip_pct = m.days[0].precip_pct;
    if (!minutes_of(daily_times[0].sunrise, m.sunrise_min) ||
        !minutes_of(daily_times[0].sunset, m.sunset_min)) {
        return false;
    }
    if (m.sunrise_min == m.sunset_min) {  // Open-Meteo reports polar day/night as equal times
        m.sunrise_min = kNoSunEvent;
        m.sunset_min = kNoSunEvent;
    }
    return true;
}

}  // namespace

FetchStatus fetch_direct(const char* settings_json, const core::HttpTransport& http, Model& model) {
    WeatherSettings settings{};
    auto status = parse_weather_settings(settings_json, settings);
    if (status != WeatherStatus::ok) {
        return to_fetch_status(status);
    }
    client.set_transport(http);
    WeatherReport current{&current_time, 1, current_values, kCurrentFieldCount};
    status = client.fetch_current(settings, current);
    if (status != WeatherStatus::ok) {
        return to_fetch_status(status);
    }
    WeatherReport daily{daily_times, Model::kDays, daily_values, Model::kDays * kDailyFieldCount};
    status = client.fetch_daily(settings, Model::kDays, daily);
    if (status != WeatherStatus::ok) {
        return to_fetch_status(status);
    }

    Model next{};
    if (settings.name[0] != '\0') {
        std::snprintf(next.location, sizeof next.location, "%s", settings.name);
    } else {
        std::snprintf(next.location, sizeof next.location, "%.3f, %.3f", settings.latitude,
                      settings.longitude);
    }
    next.temp_unit = settings.imperial ? 'F' : 'C';
    std::snprintf(next.wind_unit, sizeof next.wind_unit, "%s", settings.imperial ? "mph" : "km/h");
    if (!map_current(current_values, next) || !map_days(next)) {
        return FetchStatus::parse_error;
    }
    model = next;
    return FetchStatus::ok;
}

}  // namespace dashboards::weather
