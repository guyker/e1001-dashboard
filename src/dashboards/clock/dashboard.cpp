#include "core/dashboard.hpp"
#include "dashboards/clock/model.hpp"
#include "ui/icons.hpp"

namespace dashboards::clock {

extern const core::DashboardOps kDashboard = core::make_ops<Model, draw, sample>(
    "clock", "Clock", ui::icon::make(ui::icon::Set::app, ui::icon::code::kClock, 2));

}  // namespace dashboards::clock
