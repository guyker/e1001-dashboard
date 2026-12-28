#include "dashboards/weather/model.hpp"
#include "dashboards/weather/open_meteo.hpp"

#include <ArduinoJson.h>
#include <unity.h>

#include <cstring>
#include <string>

using namespace dashboards::weather;

namespace {

struct Mock {
    bool imperial_seen = false;
    bool null_precip = false;
    bool null_temperature = false;
    bool polar = false;
    unsigned calls = 0;

    core::HttpTransport transport() {
        return {this, [](void*) -> std::uint32_t { return 0; }, get};
    }

    static void fill_current(Mock& mock, JsonObject block, const std::string& key) {
        if (key == "temperature_2m") {
            if (mock.null_temperature) block[key] = nullptr;
            else block[key] = 21.5;
        } else if (key == "apparent_temperature") block[key] = 19.4;
        else if (key == "relative_humidity_2m") block[key] = 64;
        else if (key == "weather_code") block[key] = 61;
        else if (key == "is_day") block[key] = 0;
        else if (key == "wind_speed_10m") block[key] = 12.6;
        else if (key == "wind_direction_10m") block[key] = 360;
        else block[key] = nullptr;
    }

    static void fill_daily(Mock& mock, JsonObject block, const std::string& key) {
        auto series = block[key].to<JsonArray>();
        for (int i = 0; i < Model::kDays; ++i) {
            if (key == "weather_code") series.add(i == 0 ? 3 : 95);
            else if (key == "temperature_2m_max") series.add(24.5 + i);
            else if (key == "temperature_2m_min") series.add(-0.6);
            else if (key == "precipitation_probability_max") {
                if (mock.null_precip && i == 1) series.add(nullptr);
                else series.add(10 * i);
            } else if (key == "sunrise") series.add(mock.polar ? "2026-12-27T00:00" : "2026-12-27T06:39");
            else if (key == "sunset") series.add(mock.polar ? "2026-12-27T00:00" : "2026-12-27T16:52");
            else series.add(nullptr);
        }
    }

    static core::HttpResult get(void* ctx, const char* url, unsigned, char* body,
                                std::size_t capacity, std::size_t& size) {
        auto& mock = *static_cast<Mock*>(ctx);
        ++mock.calls;
        const std::string request(url);
        mock.imperial_seen = request.find("temperature_unit=fahrenheit") != std::string::npos;
        const bool current = request.find("&current=") != std::string::npos;
        const std::string marker = current ? "&current=" : "&daily=";
        std::string fields = request.substr(request.find(marker) + marker.size());
        JsonDocument json;
        auto block = json[current ? "current" : "daily"].to<JsonObject>();
        if (current) {
            block["time"] = "2026-12-27T17:15";
        } else {
            auto times = block["time"].to<JsonArray>();
            // 2026-12-27 is a Sunday.
            for (int i = 0; i < Model::kDays; ++i) times.add("2026-12-" + std::to_string(27 + i));
        }
        while (!fields.empty()) {
            const auto comma = fields.find(',');
            const auto key = fields.substr(0, comma);
            fields = comma == std::string::npos ? "" : fields.substr(comma + 1);
            if (current) fill_current(mock, block, key);
            else fill_daily(mock, block, key);
        }
        size = measureJson(json);
        if (size > capacity) return core::HttpResult::too_large;
        serializeJson(json, body, capacity);
        return core::HttpResult::ok;
    }
};

constexpr char kSettings[] = R"({"lat":32.175,"lon":34.90694,"name":"Kfar Saba"})";

void maps_open_meteo_into_the_model() {
    Mock mock;
    Model model{};
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::ok, fetch_direct(kSettings, mock.transport(), model));
    TEST_ASSERT_EQUAL_UINT(2, mock.calls);
    TEST_ASSERT_EQUAL_STRING("Kfar Saba", model.location);
    TEST_ASSERT_EQUAL_CHAR('C', model.temp_unit);
    TEST_ASSERT_EQUAL_STRING("km/h", model.wind_unit);
    TEST_ASSERT_EQUAL_INT(22, model.temperature);
    TEST_ASSERT_EQUAL_INT(19, model.feels_like);
    TEST_ASSERT_EQUAL_UINT8(61, model.weather_code);
    TEST_ASSERT_FALSE(model.is_day);
    TEST_ASSERT_EQUAL_UINT(13, model.wind_speed);
    TEST_ASSERT_EQUAL_UINT(0, model.wind_from_deg);
    TEST_ASSERT_EQUAL_INT(25, model.high);
    TEST_ASSERT_EQUAL_INT(-1, model.low);
    TEST_ASSERT_EQUAL_UINT8(0, model.precip_pct);
    TEST_ASSERT_EQUAL_UINT(6 * 60 + 39, model.sunrise_min);
    TEST_ASSERT_EQUAL_UINT(16 * 60 + 52, model.sunset_min);
    TEST_ASSERT_EQUAL_UINT8(0, model.days[0].weekday);
    TEST_ASSERT_EQUAL_UINT8(4, model.days[4].weekday);
    TEST_ASSERT_EQUAL_UINT8(95, model.days[1].weather_code);
    TEST_ASSERT_EQUAL_UINT8(40, model.days[4].precip_pct);
    TEST_ASSERT_EQUAL_STRING("Slight rain", weather_description(static_cast<int>(model.weather_code)));
}

void imperial_units_and_missing_optional_values() {
    Mock mock;
    mock.null_precip = true;
    mock.polar = true;
    Model model{};
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::ok,
                          fetch_direct(R"({"lat":32.175,"lon":34.90694,"units":"imperial"})",
                                       mock.transport(), model));
    TEST_ASSERT_TRUE(mock.imperial_seen);
    TEST_ASSERT_EQUAL_CHAR('F', model.temp_unit);
    TEST_ASSERT_EQUAL_STRING("mph", model.wind_unit);
    TEST_ASSERT_EQUAL_STRING("32.175, 34.907", model.location);
    TEST_ASSERT_EQUAL_UINT8(kUnknownPct, model.days[1].precip_pct);
    TEST_ASSERT_EQUAL_UINT(kNoSunEvent, model.sunrise_min);
    TEST_ASSERT_EQUAL_UINT(kNoSunEvent, model.sunset_min);
}

void failures_keep_the_previous_model() {
    Mock mock;
    mock.null_temperature = true;
    Model model{};
    sample(model);
    const Model before = model;
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::parse_error, fetch_direct(kSettings, mock.transport(), model));
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::bad_settings,
                          fetch_direct(R"({"lat":32})", mock.transport(), model));
    core::HttpTransport offline{nullptr, [](void*) -> std::uint32_t { return 0; },
                                [](void*, const char*, unsigned, char*, std::size_t, std::size_t&) {
                                    return core::HttpResult::no_network;
                                }};
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::no_network, fetch_direct(kSettings, offline, model));
    TEST_ASSERT_EQUAL_MEMORY(&before, &model, sizeof model);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(maps_open_meteo_into_the_model);
    RUN_TEST(imperial_units_and_missing_optional_values);
    RUN_TEST(failures_keep_the_previous_model);
    return UNITY_END();
}
