#pragma once

#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

namespace ui {

enum class Freshness : std::uint8_t {
    fresh,    // data within its update interval
    stale,    // older than its interval, last fetch did not fail
    failed,   // last fetch failed; older data may still be shown
    none,     // nothing to show yet
};

enum class WifiState : std::uint8_t { unknown, connected, failed };

struct TopBarModel {
    const char* title;
    Icon icon;
    int page_index;
    int page_count;
    Freshness freshness;
    bool has_update_time;
    LocalTime updated;
    WifiState wifi;
    int battery_percent;  // < 0 when unknown
    bool battery_low;
};

// Shared 48 px bar at the top of every dashboard. Only the framework calls this.
void draw_top_bar(const Canvas& screen, const TopBarModel& model);

}  // namespace ui
