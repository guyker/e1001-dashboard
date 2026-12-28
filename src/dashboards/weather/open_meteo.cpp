#include "dashboards/weather/open_meteo.hpp"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>

namespace dashboards::weather {
namespace {

#include "open_meteo_fields.inc"

static_assert(std::size(kCurrentFields) == kCurrentFieldCount, "current field catalog changed");
static_assert(std::size(kDailyFields) == kDailyFieldCount, "daily field catalog changed");
static_assert(std::size(kHourlyFields) == kHourlyFieldCount, "hourly field catalog changed");

constexpr unsigned kRequestTimeoutMs = 15000;
constexpr std::size_t kHourlyBatchSize = 24;
constexpr std::size_t kSettingsScratchBytes = 6144;
constexpr char kEndpoint[] = "https://api.open-meteo.com/v1/forecast";

// ArduinoJson's temporary allocations come from the caller's reusable scratch space.
class ScratchAllocator final : public ArduinoJson::Allocator {
 public:
    ScratchAllocator(unsigned char* bytes, std::size_t capacity)
        : bytes_(bytes), capacity_(capacity) {}

    void* allocate(std::size_t size) override {
        constexpr auto alignment = alignof(std::max_align_t);
        const auto offset = (used_ + alignment - 1) / alignment * alignment;
        if (offset > capacity_ || alignment > capacity_ - offset ||
            size > capacity_ - offset - alignment) {
            return nullptr;
        }
        std::memcpy(bytes_ + offset, &size, sizeof(size));
        used_ = offset + alignment + size;
        return bytes_ + offset + alignment;
    }

    void deallocate(void*) override {}

    void* reallocate(void* pointer, std::size_t size) override {
        if (size == 0) {
            return nullptr;
        }
        if (pointer == nullptr) {
            return allocate(size);
        }
        std::size_t previous;
        std::memcpy(&previous, static_cast<unsigned char*>(pointer) - alignof(std::max_align_t),
                    sizeof(previous));
        if (size <= previous) {
            return pointer;
        }
        auto* next = allocate(size);
        if (next != nullptr) {
            std::memcpy(next, pointer, previous);
        }
        return next;
    }

 private:
    unsigned char* bytes_;
    std::size_t capacity_;
    std::size_t used_ = 0;
};

bool valid_coordinates(const WeatherSettings& settings) {
    return std::isfinite(settings.latitude) && std::abs(settings.latitude) <= 90 &&
           std::isfinite(settings.longitude) && std::abs(settings.longitude) <= 180;
}

bool copy_time(JsonVariantConst value, char (&out)[17], std::size_t length) {
    const char* time = value.as<const char*>();
    if (time == nullptr || std::strlen(time) != length) {
        return false;
    }
    for (std::size_t i = 0; i < length; ++i) {
        const char expected = i == 4 || i == 7 ? '-' : i == 10 ? 'T' : i == 13 ? ':' : '\0';
        if (expected ? time[i] != expected : time[i] < '0' || time[i] > '9') {
            return false;
        }
    }
    std::memcpy(out, time, length + 1);
    return true;
}

bool read_field(const char* name, JsonVariantConst value, WeatherTime& time, float& number) {
    number = std::numeric_limits<float>::quiet_NaN();
    char (*event)[17] = std::strcmp(name, "sunrise") == 0 ? &time.sunrise :
                       std::strcmp(name, "sunset") == 0 ? &time.sunset : nullptr;
    if (event) {
        return value.isNull() || copy_time(value, *event, 16);
    }
    if (value.isNull()) {
        return true;
    }
    if (!value.is<float>()) {
        return false;
    }
    number = value.as<float>();
    return std::isfinite(number);
}

bool decode_batch(JsonObjectConst object, ForecastGroup group, std::size_t start, std::size_t end,
                  unsigned rows, WeatherReport& report) {
    const bool current = group == ForecastGroup::current;
    JsonArrayConst dates = object["time"].as<JsonArrayConst>();
    if (!current && dates.size() != rows) {
        return false;
    }
    for (unsigned row = 0; row < rows; ++row) {
        char timestamp[17]{};
        if (!copy_time(current ? object["time"] : dates[row], timestamp,
                       group == ForecastGroup::daily ? 10 : 16)) {
            return false;
        }
        if (start == 0) {
            report.times[row] = {};
            std::memcpy(report.times[row].time, timestamp, sizeof(timestamp));
            if (row && std::strcmp(report.times[row - 1].time, timestamp) >= 0) {
                return false;
            }
        } else if (std::strcmp(report.times[row].time, timestamp) != 0) {
            return false;
        }
    }
    for (auto col = start; col < end; ++col) {
        const auto* name = field_name(group, col);
        if (!object[name].is<JsonVariantConst>()) {
            return false;
        }
        const auto series = object[name].as<JsonArrayConst>();
        if (!current && series.size() != rows) {
            return false;
        }
        for (unsigned row = 0; row < rows; ++row) {
            if (!read_field(name, current ? object[name] : series[row], report.times[row],
                            report.values[row * field_count(group) + col])) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

std::size_t field_count(ForecastGroup group) {
    switch (group) {
        case ForecastGroup::current: return std::size(kCurrentFields);
        case ForecastGroup::daily: return std::size(kDailyFields);
        case ForecastGroup::hourly: return std::size(kHourlyFields);
    }
    return 0;
}

const char* field_name(ForecastGroup group, std::size_t index) {
    if (index >= field_count(group)) {
        return nullptr;
    }
    switch (group) {
        case ForecastGroup::current: return kCurrentFields[index];
        case ForecastGroup::daily: return kDailyFields[index];
        case ForecastGroup::hourly: return kHourlyFields[index];
    }
    return nullptr;
}

std::size_t field_index(ForecastGroup group, const char* name) {
    const std::size_t count = field_count(group);
    for (std::size_t i = 0; i < count; ++i) {
        if (std::strcmp(field_name(group, i), name) == 0) {
            return i;
        }
    }
    return count;
}

const char* weather_description(int code) {
#include "weather_descriptions.inc"
}

const char* weather_description(float value) {
    if (!std::isfinite(value) || value < 0 || value > 99 || std::trunc(value) != value) {
        return "Unknown conditions";
    }
    return weather_description(static_cast<int>(value));
}

const char* WeatherReport::description(std::size_t row) const {
    const auto count = field_count(group);
    const auto index = field_index(group, "weather_code");
    if (row >= rows || index == count) {
        return nullptr;
    }
    return weather_description(values[row * count + index]);
}

const char* weather_status_text(WeatherStatus status) {
    switch (status) {
        case WeatherStatus::ok: return "OK";
        case WeatherStatus::bad_settings: return "Invalid Open-Meteo settings";
        case WeatherStatus::invalid_range: return "Forecast length is out of range";
        case WeatherStatus::insufficient_storage: return "Forecast output buffer is too small";
        case WeatherStatus::no_network: return "No Wi-Fi connection";
        case WeatherStatus::timeout: return "Open-Meteo request timed out";
        case WeatherStatus::http_error: return "Open-Meteo HTTPS request failed";
        case WeatherStatus::response_too_large: return "Open-Meteo response exceeds its budget";
        case WeatherStatus::invalid_response: return "Invalid or inconsistent Open-Meteo response";
    }
    return "Unknown weather error";
}

WeatherStatus parse_weather_settings(const char* json, WeatherSettings& out) {
    // Settings are parsed on every fetch. ArduinoJson reserves a whole slot pool up front, too
    // much for the loop-task stack, so the (single-threaded) parse uses static scratch.
    alignas(std::max_align_t) static unsigned char scratch[kSettingsScratchBytes];
    ScratchAllocator allocator(scratch, sizeof(scratch));
    JsonDocument doc(&allocator);
    if (json == nullptr || std::strlen(json) >= core::kMaxDashboardSettingsJsonBytes ||
        deserializeJson(doc, json) || !doc.is<JsonObject>() || !doc["lat"].is<double>() ||
        !doc["lon"].is<double>()) {
        return WeatherStatus::bad_settings;
    }
    const char* units = doc["units"].is<JsonVariant>() ? doc["units"].as<const char*>() : "metric";
    if (units == nullptr || (std::strcmp(units, "metric") != 0 && std::strcmp(units, "imperial") != 0)) {
        return WeatherStatus::bad_settings;
    }
    WeatherSettings result{doc["lat"].as<double>(), doc["lon"].as<double>(),
                           std::strcmp(units, "imperial") == 0, {}};
    if (!valid_coordinates(result)) {
        return WeatherStatus::bad_settings;
    }
    if (doc["name"].is<JsonVariant>()) {
        const char* name = doc["name"].as<const char*>();
        if (name == nullptr || name[0] == '\0' || std::strlen(name) >= sizeof(result.name)) {
            return WeatherStatus::bad_settings;
        }
        std::memcpy(result.name, name, std::strlen(name) + 1);
    }
    out = result;
    return WeatherStatus::ok;
}

WeatherStatus OpenMeteo::fetch_current(const WeatherSettings& settings, WeatherReport& report) {
    return fetch(ForecastGroup::current, settings, 1, report);
}

WeatherStatus OpenMeteo::fetch_daily(const WeatherSettings& settings, unsigned days,
                                    WeatherReport& report) {
    return fetch(ForecastGroup::daily, settings, days, report);
}

WeatherStatus OpenMeteo::fetch_hourly(const WeatherSettings& settings, unsigned hours,
                                     WeatherReport& report) {
    return fetch(ForecastGroup::hourly, settings, hours, report);
}

WeatherStatus OpenMeteo::fetch(ForecastGroup group, const WeatherSettings& settings, unsigned rows,
                              WeatherReport& report) {
    report.rows = 0;
    const bool hourly = group == ForecastGroup::hourly;
    const bool current = group == ForecastGroup::current;
    if (rows == 0 || rows > (hourly ? kMaxHours : kMaxDays)) {
        return WeatherStatus::invalid_range;
    }
    if (!valid_coordinates(settings) || !transport_.get || !transport_.now_ms) {
        return WeatherStatus::bad_settings;
    }
    const auto count = field_count(group);
    if (!report.times || !report.values || report.time_capacity < rows ||
        report.value_capacity < rows * count) {
        return WeatherStatus::insufficient_storage;
    }
    const char* key = hourly ? "hourly" : current ? "current" : "daily";
    const auto batch_size = hourly ? kHourlyBatchSize : count;
    const auto started = transport_.now_ms(transport_.context);
    for (std::size_t start = 0; start < count; start += batch_size) {
        char url[1600];
        int prefix = std::snprintf(
            url, sizeof(url), "%s?latitude=%.6f&longitude=%.6f&timezone=auto"
            "&temperature_unit=%s&wind_speed_unit=%s&precipitation_unit=%s",
            kEndpoint, settings.latitude, settings.longitude, settings.imperial ? "fahrenheit" : "celsius",
            settings.imperial ? "mph" : "kmh", settings.imperial ? "inch" : "mm");
        if (prefix < 0 || static_cast<std::size_t>(prefix) >= sizeof(url)) {
            return WeatherStatus::bad_settings;
        }
        const auto available = sizeof(url) - prefix;
        const int suffix = hourly && start != 0
            ? std::snprintf(url + prefix, available, "&start_hour=%s&end_hour=%s&%s=",
                            report.times[0].time, report.times[rows - 1].time, key)
            : std::snprintf(url + prefix, available, "&%s=%u&%s=",
                            hourly ? "forecast_hours" : "forecast_days", rows, key);
        if (suffix < 0 || static_cast<std::size_t>(suffix) >= available) {
            return WeatherStatus::bad_settings;
        }
        prefix += suffix;
        auto length = static_cast<std::size_t>(prefix);
        const auto end = std::min(count, start + batch_size);
        for (auto i = start; i < end; ++i) {
            const int n = std::snprintf(url + length, sizeof(url) - length, "%s%s",
                                        i == start ? "" : ",", field_name(group, i));
            if (n < 0 || static_cast<std::size_t>(n) >= sizeof(url) - length) {
                return WeatherStatus::bad_settings;
            }
            length += static_cast<std::size_t>(n);
        }
        const auto elapsed = transport_.now_ms(transport_.context) - started;
        if (elapsed >= kRequestTimeoutMs) {
            return WeatherStatus::timeout;
        }
        std::size_t body_size = 0;
        const auto result = transport_.get(transport_.context, url, kRequestTimeoutMs - elapsed,
                                           body_, sizeof(body_), body_size);
        switch (result) {
            case core::HttpResult::ok: break;
            case core::HttpResult::no_network: return WeatherStatus::no_network;
            case core::HttpResult::timeout: return WeatherStatus::timeout;
            case core::HttpResult::too_large: return WeatherStatus::response_too_large;
            case core::HttpResult::failed: return WeatherStatus::http_error;
        }
        if (transport_.now_ms(transport_.context) - started >= kRequestTimeoutMs) {
            return WeatherStatus::timeout;
        }
        if (body_size > sizeof(body_)) {
            return WeatherStatus::response_too_large;
        }
        ScratchAllocator allocator(json_storage_, sizeof(json_storage_));
        JsonDocument doc(&allocator);
        const auto error = deserializeJson(doc, body_, body_size);
        if (error == DeserializationError::NoMemory) {
            return WeatherStatus::response_too_large;
        }
        if (error || !decode_batch(doc[key].as<JsonObjectConst>(), group, start, end, rows, report)) {
            return WeatherStatus::invalid_response;
        }
    }
    report.group = group;
    report.rows = rows;
    return WeatherStatus::ok;
}

}  // namespace dashboards::weather
