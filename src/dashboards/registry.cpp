#include "core/registry.hpp"

// The only list of compiled-in dashboards. To add one: declare its kDashboard below and add
// it to kAll. Order here is only the default; configuration sets the shown order (phase 2).
namespace dashboards {
namespace clock {
extern const core::DashboardOps kDashboard;
}
namespace weather {
extern const core::DashboardOps kDashboard;
}
}  // namespace dashboards

namespace core {
namespace {

const DashboardOps* const kAll[] = {
    &dashboards::clock::kDashboard,
    &dashboards::weather::kDashboard,
};

}  // namespace

DashboardList all_dashboards() {
    return {kAll, sizeof(kAll) / sizeof(kAll[0])};
}

}  // namespace core
