#include "core/dashboard.hpp"
#include "dashboards/weather/model.hpp"
#include "ui/icons.hpp"

namespace dashboards::weather {

extern const core::DashboardOps kDashboard = core::make_ops<Model, draw, sample>(
    "weather", "Weather", ui::icon::make(ui::icon::Set::weather, ui::icon::code::kPartlyCloudy, 2));

}  // namespace dashboards::weather
