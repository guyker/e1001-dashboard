#pragma once

#include <cstdint>

#include "core/dashboard.hpp"
#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

// Weather: current conditions, today's details, and a five-day forecast.
// Data source: direct "open-meteo" (direct.cpp); the user's server arrives in phase 5.
namespace dashboards::weather {

// Conditions are WMO weather codes, translated by config/weather_code_descriptions.json.
constexpr std::uint8_t kUnknownPct = 255;  // precipitation chance the source did not provide
constexpr std::uint16_t kNoSunEvent = 0xFFFF;  // sunrise/sunset during polar day or night

struct DayForecast {
    std::uint8_t weekday;  // 0 = Sunday
    std::uint8_t weather_code;
    std::int16_t high;
    std::int16_t low;
    std::uint8_t precip_pct;  // 0-100 or kUnknownPct
};

struct Model {
    static constexpr std::uint16_t kSchemaVersion = 2;
    static constexpr int kDays = 5;

    char location[24];
    char temp_unit;     // 'C' or 'F'
    char wind_unit[6];  // "km/h" or "mph"
    std::uint8_t weather_code;
    bool is_day;
    std::int16_t temperature;
    std::int16_t feels_like;
    std::int16_t high;
    std::int16_t low;
    std::uint8_t humidity_pct;
    std::uint8_t precip_pct;  // 0-100 or kUnknownPct
    std::uint16_t wind_speed;
    std::uint16_t wind_from_deg;  // meteorological: direction the wind comes from
    std::uint16_t sunrise_min;    // minutes since local midnight, or kNoSunEvent
    std::uint16_t sunset_min;
    DayForecast days[kDays];
};

// Implemented in view.cpp, sample.cpp and direct.cpp.
void draw(const Model& model, const ui::Canvas& content, const ui::ViewContext& context);
void sample(Model& model);
// Reads settings {lat, lon, units?, name?}; writes `model` only on success.
core::FetchStatus fetch_direct(const char* settings_json, const core::HttpTransport& http, Model& model);

}  // namespace dashboards::weather
