#include "dashboards/clock/model.hpp"

namespace dashboards::clock {
namespace {

bool valid_reading(const core::sht4x::Reading& reading) {
    return reading.temperature_c10 >= -400 && reading.temperature_c10 <= 1250 &&
           reading.humidity_pct <= 100;
}

}  // namespace

core::FetchStatus update_sht4x(const core::sht4x::Reading& reading, Model& model) {
    if (!valid_reading(reading)) {
        return core::FetchStatus::sensor_error;
    }
    Model next = model;
    next.has_sensor = true;
    next.indoor_temp_c10 = reading.temperature_c10;
    next.humidity_pct = reading.humidity_pct;
    model = next;
    return core::FetchStatus::ok;
}

std::optional<core::sht4x::Reading> cached_sht4x(const Model& model) {
    const core::sht4x::Reading reading{model.indoor_temp_c10, model.humidity_pct};
    return model.has_sensor && valid_reading(reading) ? std::optional{reading} : std::nullopt;
}

}  // namespace dashboards::clock
