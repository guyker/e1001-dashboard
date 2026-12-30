#include "core/dashboard.hpp"
#include "dashboards/clock/model.hpp"
#include "ui/icons.hpp"

namespace dashboards::clock {

extern const core::DashboardOps kDashboard =
    core::make_sht4x_ops<Model, draw, sample, update_sht4x, cached_sht4x>(
        "clock", "Clock", ui::icon::make(ui::icon::Set::app, ui::icon::code::kClock, 2));

}  // namespace dashboards::clock
