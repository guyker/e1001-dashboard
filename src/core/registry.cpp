#include "core/registry.hpp"

#include <cstring>

namespace core {

const DashboardOps* find_dashboard(const char* id) {
    for (const DashboardOps* dashboard : all_dashboards()) {
        if (std::strcmp(dashboard->info.id, id) == 0) {
            return dashboard;
        }
    }
    return nullptr;
}

}  // namespace core
