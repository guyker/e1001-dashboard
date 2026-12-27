#include <cstring>

#include "dashboards/weather/model.hpp"

namespace dashboards::weather {

void sample(Model& model) {
    model = Model{};
    std::strncpy(model.location, "Tel Aviv-Yafo", sizeof model.location - 1);
    model.temp_unit = 'C';
    std::strncpy(model.wind_unit, "km/h", sizeof model.wind_unit - 1);
    model.condition = Condition::partly_cloudy;
    model.is_day = true;
    model.temperature = 21;
    model.feels_like = 19;
    model.high = 24;
    model.low = 15;
    model.humidity_pct = 64;
    model.precip_pct = 20;
    model.wind_speed = 12;
    model.wind_from_deg = 315;
    model.sunrise_min = 6 * 60 + 41;
    model.sunset_min = 16 * 60 + 52;
    model.days[0] = {0, Condition::partly_cloudy, 24, 15, 20};
    model.days[1] = {1, Condition::rain, 19, 13, 80};
    model.days[2] = {2, Condition::thunder, 17, 12, 90};
    model.days[3] = {3, Condition::cloudy, 20, 14, 10};
    model.days[4] = {4, Condition::clear, 23, 15, 0};
}

}  // namespace dashboards::weather
