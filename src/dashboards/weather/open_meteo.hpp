#pragma once

#include <cstddef>
#include <cstdint>

#include "core/config.hpp"
#include "core/http.hpp"

namespace dashboards::weather {

enum class ForecastGroup { current, daily, hourly };
enum class WeatherStatus {
    ok, bad_settings, invalid_range, insufficient_storage, no_network, timeout,
    http_error, response_too_large, invalid_response
};

constexpr std::size_t kCurrentFieldCount = 15;
constexpr std::size_t kDailyFieldCount = 22;
constexpr std::size_t kHourlyFieldCount = 355;
constexpr std::size_t kMaxLocationName = 24;  // includes the terminator

struct WeatherSettings {
    double latitude;
    double longitude;
    bool imperial;
    char name[kMaxLocationName];  // optional display name; Open-Meteo returns none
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
// Returns field_count(group) when the group has no field with this name.
std::size_t field_index(ForecastGroup group, const char* name);
// Text from config/weather_code_descriptions.json; "Unknown conditions" for other codes.
const char* weather_description(int code);
const char* weather_description(float code);
const char* weather_status_text(WeatherStatus status);

class OpenMeteo {
 public:
    static constexpr unsigned kMaxDays = 16;
    static constexpr unsigned kMaxHours = 24;

    OpenMeteo() = default;
    explicit OpenMeteo(const core::HttpTransport& transport) : transport_(transport) {}
    // The client owns 24 KiB of buffers, so callers keep one instance and swap transports.
    void set_transport(const core::HttpTransport& transport) { transport_ = transport; }
    WeatherStatus fetch_current(const WeatherSettings& settings, WeatherReport& report);
    WeatherStatus fetch_daily(const WeatherSettings& settings, unsigned days, WeatherReport& report);
    WeatherStatus fetch_hourly(const WeatherSettings& settings, unsigned hours, WeatherReport& report);

 private:
    WeatherStatus fetch(ForecastGroup group, const WeatherSettings& settings, unsigned rows,
                        WeatherReport& report);

    core::HttpTransport transport_{};
    char body_[8192];
    alignas(std::max_align_t) unsigned char json_storage_[16384];
};

}  // namespace dashboards::weather
