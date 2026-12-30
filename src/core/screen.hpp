#pragma once

#include <cstdint>
#include <optional>

#include "core/alerts.hpp"
#include "core/dashboard.hpp"
#include "core/device_snapshot.hpp"
#include "core/schedule.hpp"
#include "ui/canvas.hpp"
#include "ui/top_bar.hpp"
#include "ui/view_context.hpp"

// Composes a full screen: shared top bar plus a dashboard's content or a standard state.
namespace core {

struct ScreenState {
    int page_index;
    int page_count;
    ui::Freshness freshness;
    FetchStatus last_status;
    bool has_data;
    std::optional<std::int64_t> data_age_seconds;
    DeviceSnapshot device;
    bool storage_warning;
    bool rtc_warning;
    unsigned unread_alerts;
};

// Draws the top bar and either the dashboard (when `model` is not null) or the standard
// error panel. Overwrites the whole frame.
void render_dashboard(const DashboardOps& dashboard, const void* model, const ScreenState& state,
                      ui::Frame& frame);

struct StatusDetails {
    const char* dashboard_title;
    const char* next_update;
    const char* last_wifi_success;
    FetchStatus last_error;
};

void render_status_screen(const ScreenState& state, const StatusDetails& details, ui::Frame& frame);

void format_local_stamp(char* out, std::size_t size, std::int64_t timestamp,
                         ToLocalTime to_local, void* context);

void render_alerts_screen(const ScreenState& state, const AlertLog& alerts, ToLocalTime to_local,
                          void* context, ui::Frame& frame);

// Whole-screen "please charge" page.
void render_charge_screen(int battery_percent, ui::Frame& frame);

// Whole-screen page shown when /device.json is missing or invalid. `detail` names the
// problem, e.g. "$.wifi.ssid: is required".
void render_setup_screen(const char* detail, ui::Frame& frame);

void render_startup_error(ui::Frame& frame);

}  // namespace core
