#include <Arduino.h>
#include <SPI.h>
#include <gdey/GxEPD2_750_GDEY075T7.h>

#include <cstddef>
#include <cstdint>

#include "core/registry.hpp"
#include "core/sample_state.hpp"
#include "core/screen.hpp"

// Phase 1 demo: shows each dashboard with its sample data. Left/Right switch pages and
// Refresh redraws, by polling while awake. Phase 3 replaces this with the deep-sleep wake
// cycle described in DESIGN.md.
namespace {

constexpr int kEpdClock = 7;
constexpr int kEpdMosi = 9;
constexpr int kEpdCs = 10;
constexpr int kEpdDc = 11;
constexpr int kEpdReset = 12;
constexpr int kEpdBusy = 13;
constexpr int kSdCs = 14;
constexpr int kButtonRefresh = 3;
constexpr int kButtonRight = 4;
constexpr int kButtonLeft = 5;
constexpr std::uint32_t kPanelSpiHz = 2000000;
constexpr std::uint32_t kDebounceMs = 50;

static_assert(ui::kScreenWidth == GxEPD2_750_GDEY075T7::WIDTH &&
                  ui::kScreenHeight == GxEPD2_750_GDEY075T7::HEIGHT,
              "The frame must match the panel geometry");

SPIClass panel_bus(HSPI);
GxEPD2_750_GDEY075T7 panel(kEpdCs, kEpdDc, kEpdReset, kEpdBusy);
ui::Frame frame;
alignas(std::max_align_t) std::uint8_t model[core::kMaxModelBytes];
int current = 0;

struct Button {
    int pin;
    bool was_pressed;
    std::uint32_t changed_at;
};

Button buttons[] = {{kButtonLeft, false, 0}, {kButtonRight, false, 0}, {kButtonRefresh, false, 0}};

void show(int index) {
    const core::DashboardList dashboards = core::all_dashboards();
    const core::DashboardOps& dashboard = dashboards[static_cast<std::size_t>(index)];
    dashboard.sample(model);
    const core::ScreenState state = core::make_sample_state(
        core::SampleState::ok, index, static_cast<int>(dashboards.count));
    core::render_dashboard(dashboard, model, state, frame);

    Serial.printf("E1001 demo: showing '%s' (%d/%u)\n", dashboard.info.id, index + 1,
                  static_cast<unsigned>(dashboards.count));
    // The controller takes 0 for black; the shared frame uses 1.
    panel.writeImageForFullRefresh(frame.data(), 0, 0, ui::kScreenWidth, ui::kScreenHeight, true);
    panel.refresh(false);
    panel.hibernate();
}

// Returns true once per press (falling edge, debounced). Buttons are active low.
bool pressed(Button& button) {
    const bool down = digitalRead(button.pin) == LOW;
    const std::uint32_t now = millis();
    if (down == button.was_pressed || now - button.changed_at < kDebounceMs) {
        return false;
    }
    button.was_pressed = down;
    button.changed_at = now;
    return down;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("E1001 dashboard: phase 1 demo with sample data");

    // The unused microSD slot shares the panel's SPI bus.
    pinMode(kSdCs, OUTPUT);
    digitalWrite(kSdCs, HIGH);
    for (const Button& button : buttons) {
        pinMode(button.pin, INPUT_PULLUP);
    }
    panel_bus.begin(kEpdClock, -1, kEpdMosi, -1);
    panel.selectSPI(panel_bus, SPISettings(kPanelSpiHz, MSBFIRST, SPI_MODE0));
    panel.init(0);
    show(current);
}

void loop() {
    const int count = static_cast<int>(core::all_dashboards().count);
    if (pressed(buttons[0])) {
        current = (current + count - 1) % count;
        show(current);
    } else if (pressed(buttons[1])) {
        current = (current + 1) % count;
        show(current);
    } else if (pressed(buttons[2])) {
        show(current);
    }
    delay(10);
}
