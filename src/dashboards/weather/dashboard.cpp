#include "core/dashboard.hpp"
#include "dashboards/weather/model.hpp"
#include "ui/icons.hpp"

namespace dashboards::weather {

extern const core::DashboardOps kDashboard =
    core::make_direct_ops<Model, draw, sample, fetch_direct>(
        "weather", "Weather",
        ui::icon::make(ui::icon::Set::weather, ui::icon::code::kPartlyCloudy, 2), "open-meteo");

}  // namespace dashboards::weather
