#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

#include "core/registry.hpp"
#include "core/sample_state.hpp"
#include "core/screen.hpp"
#include "ui/icons.hpp"
#include "ui/style.hpp"

namespace {

constexpr int kChargeSampleBattery = 4;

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
    if (argc != 2) {
        std::cerr << "Usage: program <output-directory>\n";
        return 1;
    }
    const std::string out = std::string(argv[1]) + "/";
    static ui::Frame frame;
    alignas(std::max_align_t) static std::uint8_t model[core::kMaxModelBytes];

    const core::DashboardList dashboards = core::all_dashboards();
    const int count = static_cast<int>(dashboards.count);
    for (int index = 0; index < count; ++index) {
        const core::DashboardOps& dashboard = dashboards[static_cast<std::size_t>(index)];
        dashboard.sample(model);
        for (core::SampleState state : core::kAllSampleStates) {
            const core::ScreenState screen = core::make_sample_state(state, index, count);
            core::render_dashboard(dashboard, core::sample_has_model(state) ? model : nullptr,
                                   screen, frame);
            if (!write_pbm(out + dashboard.info.id + "-" + core::to_name(state) + ".pbm", frame)) {
                return 1;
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
    render_icon_sheet(frame);
    return write_pbm(out + "system-icons.pbm", frame) ? 0 : 1;
}
