#include "dashboards/clock/model.hpp"

namespace dashboards::clock {

core::FetchStatus update_sht4x(const core::sht4x::Reading& reading, Model& model) {
    if (reading.temperature_c10 < -400 || reading.temperature_c10 > 1250 ||
        reading.humidity_pct > 100) {
        return core::FetchStatus::sensor_error;
    }
    Model next = model;
    next.has_sensor = true;
    next.indoor_temp_c10 = reading.temperature_c10;
    next.humidity_pct = reading.humidity_pct;
    model = next;
    return core::FetchStatus::ok;
}

}  // namespace dashboards::clock
