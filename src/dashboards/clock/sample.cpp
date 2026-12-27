#include "dashboards/clock/model.hpp"

namespace dashboards::clock {

void sample(Model& model) {
    model = Model{};
    model.has_sensor = true;
    model.indoor_temp_c10 = 224;
    model.humidity_pct = 48;
}

}  // namespace dashboards::clock
