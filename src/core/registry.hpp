#pragma once

#include <cstddef>

#include "core/dashboard.hpp"

namespace core {

// The compiled-in dashboards, in registry order. Configuration (phase 2) decides which
// are enabled and in what order they are shown.
struct DashboardList {
    const DashboardOps* const* items;
    std::size_t count;

    const DashboardOps& operator[](std::size_t index) const { return *items[index]; }
    const DashboardOps* const* begin() const { return items; }
    const DashboardOps* const* end() const { return items + count; }
};

// Defined in src/dashboards/registry.cpp, the only file that lists dashboards.
DashboardList all_dashboards();

// Returns nullptr when no compiled-in dashboard has this id.
const DashboardOps* find_dashboard(const char* id);

}  // namespace core
