#include "core/screen.hpp"

#include <cstdio>

#include "core/registry.hpp"
#include "firmware_version.inc"
#include "ui/geometry.hpp"
#include "ui/icons.hpp"
#include "ui/states.hpp"
#include "ui/style.hpp"
#include "ui/widgets.hpp"

namespace core {
namespace {

void draw_header(const ui::Canvas& screen, const ScreenState& state, const char* title,
                  ui::Icon icon, std::optional<ui::Freshness> freshness) {
    const ui::TopBarModel bar{
        title, icon, state.page_index, state.page_count, freshness, state.has_data,
        state.data_age_seconds, state.device.connectivity.last_result == WifiResult::failed,
        state.device.battery.percent, state.device.battery.low, state.storage_warning, state.rtc_warning,
        state.unread_alerts,
    };
    ui::draw_top_bar(screen, bar);
}

const char* time_source_text(TimeSource source) {
    switch (source) {
        case TimeSource::unknown: return "Unavailable";
        case TimeSource::system: return "System clock";
        case TimeSource::rtc: return "Onboard RTC";
        case TimeSource::ntp: return "Network time";
    }
    return "Unavailable";
}

const char* wifi_result_text(WifiResult result) {
    switch (result) {
        case WifiResult::success: return "Last connection succeeded";
        case WifiResult::failed: return "Last connection failed";
        case WifiResult::not_attempted: return "No connection attempted";
    }
    return "Connection result unknown";
}

const char* alert_source(const AlertEntry& entry) {
    switch (entry.kind) {
        case AlertKind::time: return "Time";
        case AlertKind::storage: return "Storage";
        case AlertKind::indoor: return "Indoor sensor";
        case AlertKind::low_battery: return "Battery";
        case AlertKind::update: {
            const auto* ops = find_dashboard(entry.dashboard_id);
            return ops != nullptr ? ops->info.title : entry.dashboard_id;
        }
    }
    return "Device";
}

const char* alert_detail(const AlertEntry& entry) {
    if (entry.kind == AlertKind::storage) {
        return "Read or write failed";
    }
    if (entry.kind == AlertKind::low_battery) {
        return "Low charge";
    }
    return to_text(entry.detail);
}

}  // namespace

void format_local_stamp(char* out, std::size_t size, std::int64_t timestamp,
                         ToLocalTime to_local, void* context) {
    LocalDateTime local{};
    if (timestamp <= 0 || to_local == nullptr || !to_local(context, timestamp, local) ||
        !valid_local_date_time(local)) {
        std::snprintf(out, size, "Time unknown");
        return;
    }
    std::snprintf(out, size, "%02u/%02u %02u:%02u", static_cast<unsigned>(local.day),
                  static_cast<unsigned>(local.month), static_cast<unsigned>(local.hour),
                  static_cast<unsigned>(local.minute));
}

void render_dashboard(const DashboardOps& dashboard, const void* model, const ScreenState& state,
                      ui::Frame& frame) {
    ui::Surface surface(frame);
    const ui::Canvas screen = surface.canvas();

    draw_header(screen, state, dashboard.info.title, dashboard.info.icon, state.freshness);

    const ui::Canvas content = screen.sub(ui::style::kContent);
    if (model != nullptr) {
        dashboard.draw(model, content, ui::ViewContext{state.device});
        return;
    }

    char title[48];
    std::snprintf(title, sizeof title, "%s is unavailable", dashboard.info.title);
    const bool failed = state.freshness == ui::Freshness::failed;
    ui::draw_error_panel(content, title,
                         failed ? to_text(state.last_status) : "Waiting for the first update",
                         failed ? "Press Refresh to try again, or wait for the next update."
                                : "Press Refresh to update now.");
}

void render_charge_screen(int battery_percent, ui::Frame& frame) {
    ui::Surface surface(frame);
    ui::draw_charge_screen(surface.canvas(), battery_percent);
}

void render_status_screen(const ScreenState& state, const StatusDetails& details, ui::Frame& frame) {
    ui::Surface surface(frame);
    const auto screen = surface.canvas();
    const auto gear = ui::icon::make(ui::icon::Set::embedded, ui::icon::code::kGear, 2);
    draw_header(screen, state, "Status", gear, std::nullopt);
    const auto content = screen.sub(ui::style::kContent);
    constexpr int kRows = 3;
    constexpr int kColumns = 2;
    constexpr int kGap = ui::style::kGap;
    constexpr int kFooterHeight = 32;
    auto grid = content.bounds();
    grid.h -= kFooterHeight + kGap;
    using ui::icon::Set;
    namespace code = ui::icon::code;
    const auto card = [&](int index, ui::Icon icon, const char* label, const char* value,
                          const char* detail) {
        const auto row = ui::row(grid, kRows, index / kColumns, kGap);
        ui::draw_stat_card(content, ui::column(row, kColumns, index % kColumns, kGap),
                           {label, &icon, value, nullptr, detail});
    };

    const auto& device = state.device;
    char clock[6] = "--:--";
    if (device.time.source != TimeSource::unknown) {
        ui::format_clock(clock, sizeof clock, device.time.local.hour, device.time.local.minute);
    }
    card(0, ui::icon::make(Set::app, code::kClock, 2), "TIME", clock,
         time_source_text(device.time.source));
    card(1, ui::icon::make(Set::embedded, code::kWifi, 2), "WI-FI / LAST SUCCESS",
         details.last_wifi_success, wifi_result_text(device.connectivity.last_result));
    card(2, ui::icon::make(Set::app, code::kTimer, 2), "NEXT UPDATE",
         details.next_update, details.dashboard_title);
    card(3, ui::icon::make(Set::embedded, code::kWarning, 2), "LAST UPDATE ERROR",
         details.last_error == FetchStatus::ok ? "None" : to_text(details.last_error), nullptr);
    char battery[12] = "--";
    if (device.battery.millivolts) {
        const unsigned centivolts = (*device.battery.millivolts + 5U) / 10U;
        std::snprintf(battery, sizeof battery, "%u.%02u V", centivolts / 100, centivolts % 100);
    }
    card(4, ui::icon::make(Set::embedded, code::kBatteryFull, 2), "BATTERY", battery,
         device.battery.millivolts ? "Measured voltage" : "Not measured");
    card(5, ui::icon::make(Set::embedded, code::kGear, 2), "FIRMWARE",
         E1001_FIRMWARE_VERSION, "Source revision");
    const char* footer = device.time.source == TimeSource::unknown
                             ? "Refresh retries clock recovery and reads battery.  Left / Right navigates."
                             : "Dashboard updates paused.  Refresh reads battery.  Left / Right navigates.";
    content.text_fit(0, content.height() - ui::style::kStep, content.width(), ui::font::kBody,
                     footer);
}

void render_alerts_screen(const ScreenState& state, const AlertLog& alerts, ToLocalTime to_local,
                          void* context, ui::Frame& frame) {
    ui::Surface surface(frame);
    const auto screen = surface.canvas();
    const auto bell = ui::icon::make(ui::icon::Set::embedded, ui::icon::code::kBell, 2);
    draw_header(screen, state, "Alerts", bell, std::nullopt);
    const auto content = screen.sub(ui::style::kContent);
    constexpr int kRowHeight = 40;
    int y = ui::style::kStep;
    for (std::size_t i = alerts.count; i > 0; --i) {
        const auto& entry = alerts.entries[i - 1];
        if (!alert_visible(entry)) {
            continue;
        }
        char label[64]{};
        std::snprintf(label, sizeof label, "%s%s  %s: %s", alert_unread(entry) ? "* " : "",
                      alert_is_error(entry) ? "Error" : "Warning", alert_source(entry),
                      alert_detail(entry));
        char when[40]{};
        char stamp[20]{};
        format_local_stamp(stamp, sizeof stamp, entry.first_seen, to_local, context);
        std::snprintf(when, sizeof when, "%s  %s", alert_active(entry) ? "Active" : "Resolved", stamp);
        const auto font = alert_unread(entry) ? ui::font::kBodyBold : ui::font::kBody;
        constexpr int kStateWidth = 210;
        const int state_x = content.width() - kStateWidth;
        content.text_fit(0, y + ui::style::kMargin, state_x - ui::style::kGap, font, label);
        content.text_fit(state_x, y + ui::style::kMargin, kStateWidth, ui::font::kBody, when);
        content.fill({0, y + kRowHeight - ui::style::kStep, content.width(), 1}, ui::Color::black);
        y += kRowHeight;
    }
    if (y == ui::style::kStep) {
        content.text(0, 2 * ui::style::kMargin, ui::font::kValue, "No alerts");
    }
    content.text_fit(0, content.height() - ui::style::kStep, content.width(), ui::font::kBody,
                     "Refresh acknowledges all alerts.  Left / Right leaves this page.");
}

namespace {

void render_recovery_panel(const char* title, const char* detail, const char* hint, ui::Frame& frame) {
    ui::Surface surface(frame);
    const ui::Canvas screen = surface.canvas();
    constexpr int kMargin = ui::style::kMargin;
    const ui::Canvas content = screen.sub(ui::Rect{kMargin, kMargin, ui::kScreenWidth - 2 * kMargin,
                                                   ui::kScreenHeight - 2 * kMargin});
    ui::draw_error_panel(content, title, detail, hint);
}

}  // namespace

void render_setup_screen(const char* detail, ui::Frame& frame) {
    render_recovery_panel("Device setup needed", detail,
                          "Fix config/device.json. Run Config-Check, rebuild, then flash only e1001-config.bin.",
                          frame);
}

void render_startup_error(ui::Frame& frame) {
    render_recovery_panel("Device startup failed", "Could not start button sampling.",
                          "Restart the device. If it still fails, restore known-good firmware.",
                          frame);
}

}  // namespace core
