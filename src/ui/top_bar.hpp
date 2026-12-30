#pragma once

#include <cstdint>
#include <optional>

#include "ui/canvas.hpp"

namespace ui {

enum class Freshness : std::uint8_t {
    fresh,    // data within its update interval
    stale,    // older than its interval, last fetch did not fail
    failed,   // last fetch failed; older data may still be shown
    none,     // nothing to show yet
};

struct TopBarModel {
    const char* title;
    Icon icon;
    int page_index;
    int page_count;
    std::optional<Freshness> freshness;
    bool has_data;
    std::optional<std::int64_t> data_age_seconds;
    bool wifi_last_failed;
    int battery_percent;  // < 0 when unknown
    bool battery_low;
    bool storage_warning;
    bool rtc_warning;
    unsigned unread_alerts;
};

// Shared 48 px bar at the top of every dashboard. Only the framework calls this.
void draw_top_bar(const Canvas& screen, const TopBarModel& model);

}  // namespace ui
