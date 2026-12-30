#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

#include "core/config.hpp"
#include "core/registry.hpp"
#include "core/sample_state.hpp"
#include "core/navigation.hpp"
#include "core/screen.hpp"
#include "ui/icons.hpp"
#include "ui/style.hpp"

namespace {

constexpr int kChargeSampleBattery = 4;

int check_config(const char* path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::cerr << "Could not open configuration file.\n";
        return 1;
    }
    char json[core::kMaxConfigBytes + 1];
    input.read(json, sizeof json);
    if (input.bad() || !input.eof()) {
        std::cerr << "Could not read configuration, or it exceeds 8192 bytes.\n";
        return 1;
    }
    core::DeviceConfig config{};
    core::ConfigError error{};
    if (!core::parse_config(json, static_cast<std::size_t>(input.gcount()),
                            core::all_dashboards(), config, error)) {
        std::cerr << error.path << ": " << error.reason << '\n';
        return 1;
    }
    std::cout << "Configuration is valid.\n";
    return 0;
}

bool write_pbm(const std::string& path, const ui::Frame& frame) {
    std::ofstream output(path, std::ios::binary);
    output << "P4\n" << ui::kScreenWidth << ' ' << ui::kScreenHeight << '\n';
    output.write(reinterpret_cast<const char*>(frame.data()),
                 static_cast<std::streamsize>(frame.size()));
    output.close();
    if (!output) {
        std::cerr << "Could not write " << path << '\n';
        return false;
    }
    return true;
}

const char* set_name(ui::icon::Set set) {
    switch (set) {
        case ui::icon::Set::app: return "app";
        case ui::icon::Set::arrow: return "arrow";
        case ui::icon::Set::check: return "check";
        case ui::icon::Set::embedded: return "embedded";
        case ui::icon::Set::thing: return "thing";
        case ui::icon::Set::weather: return "weather";
        case ui::icon::Set::www: return "www";
    }
    return "?";
}

// Reference sheet of every named icon, so a developer or AI can pick icons by sight.
void render_icon_sheet(ui::Frame& frame) {
    constexpr int kColumns = 4;
    constexpr int kCellWidth = ui::kScreenWidth / kColumns;
    constexpr int kCellHeight = 52;
    constexpr int kTop = 8;
    ui::Surface surface(frame);
    const ui::Canvas screen = surface.canvas();
    for (std::size_t i = 0; i < ui::icon::kCatalogSize; ++i) {
        const ui::icon::CatalogEntry& entry = ui::icon::kCatalog[i];
        const int x = static_cast<int>(i % kColumns) * kCellWidth + 8;
        const int y = kTop + static_cast<int>(i / kColumns) * kCellHeight;
        screen.icon(x, y, ui::icon::make(entry.set, entry.code, 4));
        screen.text_fit(x + 40, y + 14, kCellWidth - 48, ui::font::kBodyBold, entry.name);
        char detail[24];
        std::snprintf(detail, sizeof detail, "%s 0x%02X", set_name(entry.set),
                      static_cast<unsigned>(entry.code));
        screen.text(x + 40, y + 32, ui::font::kCaption, detail);
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc == 3 && std::string_view(argv[1]) == "--check-config") {
        return check_config(argv[2]);
    }
    if (argc < 2 || argc > 4) {
        std::cerr << "Usage: program <output-directory> [dashboard [state]]\n"
                     "       program --check-config <device.json>\n";
        return 1;
    }
    const std::string out = std::string(argv[1]) + "\\";
    const std::string_view dashboard_id = argc >= 3 ? argv[2] : "";
    const std::string_view state_name = argc == 4 ? argv[3] : "ok";
    if (argc >= 3 && core::find_dashboard(argv[2]) == nullptr) {
        std::cerr << "Unknown dashboard: " << dashboard_id << '\n';
        return 1;
    }
    if (argc >= 3) {
        bool known_state = false;
        for (core::SampleState state : core::kAllSampleStates) {
            known_state |= state_name == core::to_name(state);
        }
        if (!known_state) {
            std::cerr << "Unknown preview state: " << state_name << '\n';
            return 1;
        }
    }
    static ui::Frame frame;
    alignas(std::max_align_t) static std::uint8_t model[core::kMaxModelBytes];

    const core::DashboardList dashboards = core::all_dashboards();
    const int count = static_cast<int>(dashboards.count);
    const int total_pages = count + core::kSystemPageCount;
    for (int index = 0; index < count; ++index) {
        const core::DashboardOps& dashboard = dashboards[static_cast<std::size_t>(index)];
        if (argc >= 3 && dashboard_id != dashboard.info.id) {
            continue;
        }
        dashboard.init_model(model);
        dashboard.sample(model);
        for (core::SampleState state : core::kAllSampleStates) {
            if (argc >= 3 && state_name != core::to_name(state)) {
                continue;
            }
            const void* drawable = core::sample_has_model(state) ? model : nullptr;
            const auto screen = core::make_sample_state(state, index, total_pages, dashboard, drawable);
            core::render_dashboard(dashboard, drawable, screen, frame);
            if (!write_pbm(out + dashboard.info.id + "-" + core::to_name(state) + ".pbm", frame)) {
                return 1;
            }
            if (argc >= 3) {
                return 0;
            }
        }
    }

    core::render_charge_screen(kChargeSampleBattery, frame);
    if (!write_pbm(out + "system-charge.pbm", frame)) {
        return 1;
    }
    core::render_setup_screen("$.wifi.ssid: is required", frame);
    if (!write_pbm(out + "system-setup.pbm", frame)) {
        return 1;
    }
    core::render_startup_error(frame);
    if (!write_pbm(out + "system-startup-error.pbm", frame)) {
        return 1;
    }
    const core::DashboardOps& first = dashboards[0];
    first.init_model(model);
    first.sample(model);
    auto warning = core::make_sample_state(core::SampleState::failed, 0, total_pages, first, model);
    warning.storage_warning = true;
    warning.data_age_seconds.reset();
    warning.device.indoor.sampled_at = 0;
    warning.unread_alerts = 3;
    core::render_dashboard(first, model, warning, frame);
    if (!write_pbm(out + "system-storage-warning.pbm", frame)) {
        return 1;
    }
    auto status = core::make_sample_state(core::SampleState::failed, count, total_pages, first, model);
    status.device.time.source = core::TimeSource::rtc;
    status.device.battery = {};
    const core::StatusDetails status_details{first.info.title, "27/12 10:00", "27/12 06:15",
                                             core::FetchStatus::no_network};
    core::render_status_screen(status, status_details, frame);
    if (!write_pbm(out + "system-status-unmeasured.pbm", frame)) {
        return 1;
    }
    status.device.battery.millivolts = 3820;
    core::render_status_screen(status, status_details, frame);
    if (!write_pbm(out + "system-status.pbm", frame)) {
        return 1;
    }
    core::AlertLog alerts{};
    const auto now = status.device.time.epoch_seconds;
    core::raise_alert(alerts, core::AlertKind::time, "", core::FetchStatus::no_time, now - 600);
    core::resolve_alert(alerts, core::AlertKind::time, "", now - 540);
    core::raise_alert(alerts, core::AlertKind::indoor, "", core::FetchStatus::sensor_error, 0);
    core::acknowledge_alerts(alerts, now - 480);
    core::raise_alert(alerts, core::AlertKind::storage, "", core::FetchStatus::ok, 0);
    core::raise_alert(alerts, core::AlertKind::update, "weather", core::FetchStatus::timeout, now);
    status.page_index = count + 1;
    status.unread_alerts = core::unread_alert_count(alerts);
    const auto sample_time = [](void* context, std::int64_t epoch, core::LocalDateTime& local) {
        const auto last = *static_cast<const std::int64_t*>(context);
        const auto minutes = 9 * 60 + 41 - (last - epoch) / 60;
        local = {2026, 12, 27, static_cast<std::uint8_t>(minutes / 60),
                 static_cast<std::uint8_t>(minutes % 60)};
        return minutes >= 0 && minutes < 24 * 60;
    };
    auto sample_epoch = now;
    core::render_alerts_screen(status, alerts, sample_time, &sample_epoch, frame);
    if (!write_pbm(out + "system-alerts.pbm", frame)) {
        return 1;
    }
    render_icon_sheet(frame);
    return write_pbm(out + "system-icons.pbm", frame) ? 0 : 1;
}
