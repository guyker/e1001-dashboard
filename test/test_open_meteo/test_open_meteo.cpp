#include "dashboards/weather/open_meteo.hpp"

#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace dashboards::weather;

namespace {

struct Mock {
    const char* group;
    unsigned rows;
    std::vector<std::string> requests;
    unsigned calls = 0;
    bool change_time = false;
    bool omit_field = false;
    bool timeout = false;
    std::uint32_t clock = std::numeric_limits<std::uint32_t>::max() - 100;

    core::HttpTransport transport() {
        return {this, [](void* ctx) { return static_cast<Mock*>(ctx)->clock; }, get};
    }

    static core::HttpResult get(void* ctx, const char* url, unsigned timeout_ms, char* body,
                             std::size_t capacity, std::size_t& size) {
        auto& mock = *static_cast<Mock*>(ctx);
        mock.requests.emplace_back(url);
        ++mock.calls;
        if (mock.timeout) mock.clock += timeout_ms;
        const bool current = std::strcmp(mock.group, "current") == 0;
        const bool daily = std::strcmp(mock.group, "daily") == 0;
        const auto marker = std::string("&") + mock.group + "=";
        const auto pos = mock.requests.back().find(marker);
        if (pos == std::string::npos) return core::HttpResult::failed;
        auto fields = mock.requests.back().substr(pos + marker.size());
        JsonDocument json;
        auto block = json[mock.group].to<JsonObject>();
        if (current) {
            block["time"] = "2026-12-27T17:15";
        } else {
            auto timestamps = block["time"].to<JsonArray>();
            for (unsigned i = 0; i < mock.rows; ++i) {
                char stamp[24];
                std::snprintf(stamp, sizeof(stamp), daily ? "2026-12-%02u" : "2026-12-27T%02u:00",
                              daily ? i + 1 : i + (mock.change_time && mock.calls > 1 ? 1 : 0));
                timestamps.add(std::string(stamp));
            }
        }
        while (!fields.empty()) {
            const auto comma = fields.find(',');
            const auto key = fields.substr(0, comma);
            fields = comma == std::string::npos ? "" : fields.substr(comma + 1);
            if (mock.omit_field && key == "weather_code") continue;
            if (current) {
                if (key == "weather_code") block[key] = 2;
                else block[key] = nullptr;
            } else {
                auto series = block[key].to<JsonArray>();
                for (unsigned i = 0; i < mock.rows; ++i) {
                    if (key == "sunrise") series.add("2026-12-01T06:39");
                    else if (key == "sunset") series.add(nullptr);
                    else series.add(mock.calls * 100 + i);
                }
            }
        }
        size = measureJson(json);
        if (size > capacity) return core::HttpResult::too_large;
        serializeJson(json, body, capacity);
        return core::HttpResult::ok;
    }
};

constexpr WeatherSettings kLocation{32.175, 34.90694, false, {}};

void current_preserves_null_and_translates_code() {
    Mock mock{"current", 1};
    OpenMeteo client(mock.transport());
    WeatherTime time;
    float values[15];
    WeatherReport report{&time, 1, values, 15};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::ok, client.fetch_current(kLocation, report));
    TEST_ASSERT_EQUAL_UINT(1, mock.calls);
    TEST_ASSERT_EQUAL_UINT(1, report.rows);
    TEST_ASSERT_EQUAL_STRING("2026-12-27T17:15", time.time);
    TEST_ASSERT_TRUE(std::isnan(values[0]));
    TEST_ASSERT_EQUAL_STRING("Partly cloudy", report.description(0));
    TEST_ASSERT_EQUAL_STRING("Heavy thunderstorm", weather_description(97));
    TEST_ASSERT_EQUAL_STRING("Unknown conditions", weather_description(values[0]));
    mock.omit_field = true;
    TEST_ASSERT_EQUAL_INT(WeatherStatus::invalid_response, client.fetch_current(kLocation, report));
    TEST_ASSERT_EQUAL_UINT(0, report.rows);
    TEST_ASSERT_NULL(report.description(0));
}

void daily_range_and_units_come_from_the_caller() {
    Mock mock{"daily", 2};
    OpenMeteo client(mock.transport());
    WeatherSettings settings{};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::ok,
                          parse_weather_settings(R"({"lat":32,"lon":34,"units":"imperial"})", settings));
    TEST_ASSERT_EQUAL_STRING("", settings.name);
    WeatherSettings named{};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::ok,
                          parse_weather_settings(R"({"lat":32,"lon":34,"name":"Kfar Saba"})", named));
    TEST_ASSERT_EQUAL_STRING("Kfar Saba", named.name);
    TEST_ASSERT_EQUAL_INT(WeatherStatus::bad_settings,
                          parse_weather_settings(R"({"lat":32,"lon":34,"name":"A name that is far too long"})", named));
    TEST_ASSERT_EQUAL_INT(WeatherStatus::bad_settings,
                          parse_weather_settings(R"({"lat":91,"lon":34})", settings));
    WeatherTime times[2];
    float values[44];
    WeatherReport report{times, 2, values, 44};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::invalid_range, client.fetch_daily(settings, 17, report));
    TEST_ASSERT_EQUAL_INT(WeatherStatus::insufficient_storage, client.fetch_daily(settings, 5, report));
    TEST_ASSERT_EQUAL_INT(WeatherStatus::ok, client.fetch_daily(settings, 2, report));
    TEST_ASSERT_EQUAL_UINT(1, mock.calls);
    const auto& url = mock.requests.front();
    TEST_ASSERT_TRUE(url.find("temperature_unit=fahrenheit&wind_speed_unit=mph&precipitation_unit=inch") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(url.find("forecast_days=2&daily=") != std::string::npos);
    TEST_ASSERT_EQUAL_STRING("2026-12-02", times[1].time);
    TEST_ASSERT_EQUAL_STRING("2026-12-01T06:39", times[0].sunrise);
    TEST_ASSERT_EQUAL_STRING("", times[0].sunset);
}

void hourly_merges_all_fields_and_checks_later_timestamps() {
    constexpr unsigned hours = OpenMeteo::kMaxHours;
    Mock mock{"hourly", hours};
    OpenMeteo client(mock.transport());
    WeatherTime times[hours];
    const auto fields = field_count(ForecastGroup::hourly);
    std::vector<float> values(hours * fields);
    WeatherReport report{times, hours, values.data(), values.size()};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::ok, client.fetch_hourly(kLocation, hours, report));
    TEST_ASSERT_EQUAL_UINT(hours, report.rows);
    TEST_ASSERT_GREATER_THAN(1, mock.calls);
    TEST_ASSERT_TRUE(mock.requests[1].find("&start_hour=2026-12-27T00:00&end_hour=2026-12-27T23:00") !=
                     std::string::npos);
    TEST_ASSERT_EQUAL_FLOAT(mock.calls * 100 + hours - 1, values.back());
    mock.change_time = true;
    mock.calls = 0;
    TEST_ASSERT_EQUAL_INT(WeatherStatus::invalid_response, client.fetch_hourly(kLocation, hours, report));
    TEST_ASSERT_EQUAL_UINT(0, report.rows);
    TEST_ASSERT_EQUAL_UINT(2, mock.calls);
}

void rejects_response_after_deadline_even_when_clock_wraps() {
    Mock mock{"current", 1};
    mock.timeout = true;
    OpenMeteo client(mock.transport());
    WeatherTime time;
    float values[15];
    WeatherReport report{&time, 1, values, 15};
    TEST_ASSERT_EQUAL_INT(WeatherStatus::timeout, client.fetch_current(kLocation, report));
    TEST_ASSERT_EQUAL_UINT(0, report.rows);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(current_preserves_null_and_translates_code);
    RUN_TEST(daily_range_and_units_come_from_the_caller);
    RUN_TEST(hourly_merges_all_fields_and_checks_later_timestamps);
    RUN_TEST(rejects_response_after_deadline_even_when_clock_wraps);
    return UNITY_END();
}
