#pragma once

#include <cstdint>

#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

// Weather: current conditions, today's details, and a five-day forecast.
// Data source (phase 5): direct "open-meteo" or the user's server.
namespace dashboards::weather {

enum class Condition : std::uint8_t { clear, partly_cloudy, cloudy, fog, drizzle, rain, snow, thunder };

struct DayForecast {
    std::uint8_t weekday;  // 0 = Sunday
    Condition condition;
    std::int16_t high;
    std::int16_t low;
    std::uint8_t precip_pct;
};

struct Model {
    static constexpr std::uint16_t kSchemaVersion = 1;
    static constexpr int kDays = 5;

    char location[24];
    char temp_unit;     // 'C' or 'F'
    char wind_unit[6];  // "km/h" or "mph"
    Condition condition;
    bool is_day;
    std::int16_t temperature;
    std::int16_t feels_like;
    std::int16_t high;
    std::int16_t low;
    std::uint8_t humidity_pct;
    std::uint8_t precip_pct;
    std::uint16_t wind_speed;
    std::uint16_t wind_from_deg;  // meteorological: direction the wind comes from
    std::uint16_t sunrise_min;    // minutes since local midnight
    std::uint16_t sunset_min;
    DayForecast days[kDays];
};

// Implemented in view.cpp and sample.cpp.
void draw(const Model& model, const ui::Canvas& content, const ui::ViewContext& context);
void sample(Model& model);

}  // namespace dashboards::weather
