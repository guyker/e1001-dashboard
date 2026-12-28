#include "core/screen.hpp"

#include <cstdio>

#include "ui/states.hpp"
#include "ui/style.hpp"

namespace core {

void render_dashboard(const DashboardOps& dashboard, const void* model, const ScreenState& state,
                      ui::Frame& frame) {
    ui::Surface surface(frame);
    const ui::Canvas screen = surface.canvas();

    const ui::TopBarModel bar{
        dashboard.info.title, dashboard.info.icon, state.page_index,  state.page_count,
        state.freshness,      state.has_update_time, state.updated_at, state.wifi,
        state.battery_percent, state.battery_low,
    };
    ui::draw_top_bar(screen, bar);

    const ui::Canvas content = screen.sub(ui::style::kContent);
    if (model != nullptr) {
        dashboard.draw(model, content, ui::ViewContext{state.now});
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

void render_setup_screen(const char* detail, ui::Frame& frame) {
    ui::Surface surface(frame);
    const ui::Canvas screen = surface.canvas();
    constexpr int kMargin = ui::style::kMargin;
    const ui::Canvas content = screen.sub(ui::Rect{kMargin, kMargin, ui::kScreenWidth - 2 * kMargin,
                                                   ui::kScreenHeight - 2 * kMargin});
    ui::draw_error_panel(content, "Device setup needed", detail,
                         "Fix config/device.json, rebuild the firmware bundle and flash e1001-config.bin.");
}

}  // namespace core
