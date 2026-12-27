#pragma once

#include <cstddef>
#include <cstdint>

#include "core/config.hpp"

namespace dashboards::weather {

enum class ForecastGroup { current, daily, hourly };
enum class WeatherStatus {
    ok, bad_settings, invalid_range, insufficient_storage, no_network, timeout,
    http_error, response_too_large, invalid_response
};

struct WeatherSettings {
    double latitude;
    double longitude;
    bool imperial;
};

// Accepts the weather dashboard's settings_json. An omitted units setting means metric.
WeatherStatus parse_weather_settings(const char* json, WeatherSettings& out);

struct WeatherTime {
    char time[17];
    char sunrise[17];
    char sunset[17];
};

struct WeatherReport {
    // Supply timestamp storage and a row-major buffer: requested rows * field_count(group).
    // Missing numeric values are NaN; missing sunrise/sunset values are empty strings.
    WeatherTime* times;
    std::size_t time_capacity;
    float* values;
    std::size_t value_capacity;
    std::size_t rows = 0;
    ForecastGroup group = ForecastGroup::current;

    const char* description(std::size_t row) const;
};

std::size_t field_count(ForecastGroup group);
const char* field_name(ForecastGroup group, std::size_t index);
const char* weather_description(float code);
const char* weather_status_text(WeatherStatus status);

struct WeatherTransport {
    void* context;
    std::uint32_t (*now_ms)(void* context);
    WeatherStatus (*get)(void* context, const char* url, unsigned timeout_ms,
                         char* body, std::size_t capacity, std::size_t& size);
};

class OpenMeteo {
 public:
    static constexpr unsigned kMaxDays = 16;
    static constexpr unsigned kMaxHours = 24;

    explicit OpenMeteo(WeatherTransport transport) : transport_(transport) {}
    WeatherStatus fetch_current(const WeatherSettings& settings, WeatherReport& report);
    WeatherStatus fetch_daily(const WeatherSettings& settings, unsigned days, WeatherReport& report);
    WeatherStatus fetch_hourly(const WeatherSettings& settings, unsigned hours, WeatherReport& report);

 private:
    WeatherStatus fetch(ForecastGroup group, const WeatherSettings& settings, unsigned rows,
                        WeatherReport& report);

    WeatherTransport transport_;
    char body_[8192];
    alignas(std::max_align_t) unsigned char json_storage_[16384];
};

}  // namespace dashboards::weather
