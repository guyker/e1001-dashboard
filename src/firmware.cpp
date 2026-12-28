#include <Arduino.h>
#include <SPI.h>
#include <gdey/GxEPD2_750_GDEY075T7.h>
#include <freertos/queue.h>
#include <freertos/timers.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/config.hpp"
#include "core/page_status.hpp"
#include "core/registry.hpp"
#include "core/screen.hpp"
#include "hal/config_store.hpp"
#include "hal/https.hpp"
#include "hal/network.hpp"
#include "hal/sht4x.hpp"

// Stage 1 firmware: shows the dashboards enabled in /device.json with live data. Left/Right
// switch pages and Refresh fetches now, by polling while awake. Data is fetched at boot, when
// a page with a passed scheduled update is shown, and at the current page's scheduled times.
// Phase 3 replaces the polling with the deep-sleep wake cycle described in DESIGN.md.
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
constexpr std::uint32_t kButtonSampleMs = 10;
constexpr std::size_t kButtonQueueDepth = 16;
constexpr unsigned kDefaultFullRefreshEvery = 10;
constexpr std::uint32_t kScheduleCheckMs = 1000;
constexpr unsigned kWifiTimeoutMs = 15000;
constexpr unsigned kNtpTimeoutMs = 10000;
// Schedules need a real date; until NTP succeeds, retry on a fixed monotonic interval.
constexpr std::uint32_t kRetryWithoutClockMs = 60000;

static_assert(ui::kScreenWidth == GxEPD2_750_GDEY075T7::WIDTH &&
                  ui::kScreenHeight == GxEPD2_750_GDEY075T7::HEIGHT,
              "The frame must match the panel geometry");

struct Page {
    const core::DashboardOps* ops;
    const core::DashboardConfig* config;
    core::PageStatus status;
    // next_update scans minute by minute, so the next due time is cached per attempt.
    bool due_known;
    bool due_has_tick;
    std::int64_t due_at;
    std::uint32_t attempted_ms;
    alignas(std::max_align_t) std::uint8_t model[core::kMaxModelBytes];
};

SPIClass panel_bus(HSPI);
GxEPD2_750_GDEY075T7 panel(kEpdCs, kEpdDc, kEpdReset, kEpdBusy);
ui::Frame frame;
core::DeviceConfig config;
Page pages[core::kMaxConfiguredDashboards];
int page_count = 0;
int current = 0;
ui::WifiState wifi_state = ui::WifiState::unknown;
std::uint32_t last_schedule_check = 0;
std::int64_t displayed_minute = -1;
unsigned partial_refreshes = 0;

enum class ButtonAction : std::uint8_t { left, right, refresh };
struct Button {
    int pin;
    ButtonAction action;
    bool raw_pressed = false;
    bool stable_pressed = false;
    std::uint32_t changed_at = 0;
};

Button buttons[] = {{kButtonLeft, ButtonAction::left}, {kButtonRight, ButtonAction::right},
                    {kButtonRefresh, ButtonAction::refresh}};
StaticQueue_t button_queue_storage;
std::uint8_t button_events[kButtonQueueDepth * sizeof(ButtonAction)];
QueueHandle_t button_queue;
StaticTimer_t button_timer_storage;

void sample_buttons(TimerHandle_t) {
    const std::uint32_t now = millis();
    for (Button& button : buttons) {
        const bool down = digitalRead(button.pin) == LOW;
        if (down != button.raw_pressed) {
            button.raw_pressed = down;
            button.changed_at = now;
        } else if (down != button.stable_pressed && now - button.changed_at >= kDebounceMs) {
            button.stable_pressed = down;
            if (down && xQueueSend(button_queue, &button.action, 0) != pdPASS) {
                ESP_LOGW("E1001", "Button queue full; press dropped");
            }
        }
    }
}

void push_frame(bool partial = false) {
    // The controller takes 0 for black; the shared frame uses 1.
    panel.writeImageForFullRefresh(frame.data(), 0, 0, ui::kScreenWidth, ui::kScreenHeight, true);
    panel.refresh(partial);
    panel.hibernate();
    partial_refreshes = partial ? partial_refreshes + 1 : 0;
}

bool is_local(const Page& page) {
    return page.ops->fetch_direct == nullptr;
}

const core::Schedule& schedule_of(const Page& page) {
    return core::effective_schedule(config, *page.config);
}

void show(int index, bool clock_tick = false) {
    Page& page = pages[index];
    const std::int64_t now = hal::now_epoch();
    // A local page such as the clock is meaningless without the time; show its error panel.
    const bool local_without_time = is_local(page) && !hal::clock_valid();
    const bool uses_sht4x = page.ops->update_sht4x != nullptr;
    core::ScreenState state{};
    state.page_index = index;
    state.page_count = page_count;
    if (local_without_time) {
        state.freshness = page.status.attempted ? ui::Freshness::failed : ui::Freshness::none;
    } else if (uses_sht4x) {
        state.freshness = core::freshness(page.status, now, schedule_of(page), hal::to_local, nullptr);
    } else if (is_local(page)) {
        state.freshness = ui::Freshness::fresh;
    } else {
        state.freshness = core::freshness(page.status, now, schedule_of(page), hal::to_local, nullptr);
    }
    state.last_status = page.status.last_status;
    state.has_update_time = page.status.has_update;
    state.updated_at = page.status.updated_local;
    state.now = hal::local_time(now);
    state.wifi = wifi_state;
    state.battery_percent = -1;  // battery measurement arrives with phase 3
    state.battery_low = false;
    const bool drawable = page.status.has_model && !local_without_time;
    const unsigned limit = config.display.present ? config.display.full_refresh_every
                                                  : kDefaultFullRefreshEvery;
    const bool partial = clock_tick && partial_refreshes < limit;
    if (partial) {
        // Hibernate can lose controller RAM; supply the frame still shown on the panel.
        panel.writeImageToPrevious(frame.data(), 0, 0, ui::kScreenWidth, ui::kScreenHeight, true);
    }
    core::render_dashboard(*page.ops, drawable ? page.model : nullptr, state, frame);
    Serial.printf("E1001: showing '%s' (%d/%d), status: %s\n", page.ops->info.id, index + 1,
                  page_count, core::to_text(page.status.last_status));
    push_frame(partial);
    displayed_minute = hal::clock_valid() ? now / 60 : -1;
}

// Connects only as long as needed: local pages use Wi-Fi only to set an invalid clock.
core::FetchStatus fetch(Page& page) {
    const bool local = is_local(page);
    const char* direct = page.ops->info.direct_source;
    if (!local && page.config->has_source &&
        (direct == nullptr || std::strcmp(page.config->source, direct) != 0)) {
        return core::FetchStatus::bad_settings;  // the server source arrives in phase 5
    }
    if (local) {
        if (!hal::clock_valid()) {
            if (!hal::wifi_connect(config.wifi, kWifiTimeoutMs)) {
                wifi_state = ui::WifiState::failed;
                return core::FetchStatus::no_network;
            }
            wifi_state = ui::WifiState::connected;
            const bool time_ready = hal::sync_time(config.time, kNtpTimeoutMs);
            hal::wifi_off();
            if (!time_ready) {
                return core::FetchStatus::no_time;
            }
        }
        if (page.ops->update_sht4x == nullptr) {
            return core::FetchStatus::ok;
        }
        core::sht4x::Reading reading{};
        if (!hal::read_sht4x(reading)) {
            return core::FetchStatus::sensor_error;
        }
        return page.ops->update_sht4x(reading, page.model);
    }
    if (!hal::wifi_connect(config.wifi, kWifiTimeoutMs)) {
        wifi_state = ui::WifiState::failed;
        return core::FetchStatus::no_network;
    }
    wifi_state = ui::WifiState::connected;
    core::FetchStatus result = core::FetchStatus::ok;
    if (!hal::sync_time(config.time, kNtpTimeoutMs)) {
        result = core::FetchStatus::no_time;
    } else if (!local) {
        result = page.ops->fetch_direct(page.config->settings_json, hal::https_transport(), page.model);
    }
    hal::wifi_off();
    return result;
}

void refresh(int index) {
    Page& page = pages[index];
    const core::FetchStatus result = fetch(page);
    const std::int64_t now = hal::now_epoch();
    core::record_fetch(page.status, result, now, hal::local_time(now));
    page.due_known = false;
    page.attempted_ms = millis();
    Serial.printf("E1001: fetched '%s': %s\n", page.ops->info.id, core::to_text(result));
}

// Same rule as core::fetch_due, with the next tick after the last attempt cached.
bool due(int index) {
    Page& page = pages[index];
    if (!page.status.attempted) {
        return true;
    }
    if (!hal::clock_valid()) {
        return millis() - page.attempted_ms >= kRetryWithoutClockMs;
    }
    if (!page.due_known) {
        const auto next = core::next_update(page.status.last_attempt, schedule_of(page),
                                            hal::to_local, nullptr);
        page.due_has_tick = next.has_value();
        page.due_at = next.value_or(0);
        page.due_known = true;
    }
    return page.due_has_tick && page.due_at <= hal::now_epoch();
}

// Shows the page at once (cached data or a waiting panel), then fetches if it is due.
void open(int index) {
    current = index;
    show(index);
    if (due(index)) {
        refresh(index);
        show(index);
    }
}

bool load_pages(char* problem, std::size_t size) {
    core::ConfigError error;
    if (!hal::load_config(config, error)) {
        std::snprintf(problem, size, "%s: %s", error.path, error.reason);
        return false;
    }
    for (std::size_t i = 0; i < config.enabled_dashboard_count; ++i) {
        const core::DashboardConfig& entry = config.dashboards[config.enabled_dashboard_order[i]];
        const core::DashboardOps* ops = core::find_dashboard(entry.id);
        if (ops == nullptr) {
            continue;  // parse_config already rejects unknown ids
        }
        Page& page = pages[page_count++];
        page.ops = ops;
        page.config = &entry;
        page.status = core::PageStatus{};
        page.due_known = false;
        page.attempted_ms = 0;
        ops->init_model(page.model);
        page.status.has_model = is_local(page);
    }
    if (page_count == 0) {
        std::snprintf(problem, size, "$.dashboards: no dashboard is enabled");
        return false;
    }
    return true;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("E1001 dashboard: stage 1 live data");

    // The unused microSD slot shares the panel's SPI bus.
    pinMode(kSdCs, OUTPUT);
    digitalWrite(kSdCs, HIGH);
    for (const Button& button : buttons) {
        pinMode(button.pin, INPUT_PULLUP);
    }
    panel_bus.begin(kEpdClock, -1, kEpdMosi, -1);
    panel.selectSPI(panel_bus, SPISettings(kPanelSpiHz, MSBFIRST, SPI_MODE0));
    panel.init(0);

    char problem[sizeof(core::ConfigError::path) + sizeof(core::ConfigError::reason) + 2];
    if (!load_pages(problem, sizeof problem)) {
        Serial.printf("E1001: setup needed: %s\n", problem);
        core::render_setup_screen(problem, frame);
        push_frame();
        page_count = 0;
        return;
    }
    button_queue = xQueueCreateStatic(kButtonQueueDepth, sizeof(ButtonAction), button_events,
                                     &button_queue_storage);
    TimerHandle_t timer = xTimerCreateStatic("Buttons", pdMS_TO_TICKS(kButtonSampleMs), pdTRUE,
                                             nullptr, sample_buttons, &button_timer_storage);
    if (button_queue == nullptr || timer == nullptr || xTimerStart(timer, 0) != pdPASS) {
        Serial.println("E1001: could not start button sampling");
        core::render_setup_screen("Could not start button sampling; restart the device.", frame);
        push_frame();
        page_count = 0;
        return;
    }
    open(0);
}

void loop() {
    if (page_count == 0) {
        delay(1000);
        return;
    }
    ButtonAction action;
    if (xQueueReceive(button_queue, &action, 0) == pdPASS) {
        switch (action) {
            case ButtonAction::left: open((current + page_count - 1) % page_count); break;
            case ButtonAction::right: open((current + 1) % page_count); break;
            case ButtonAction::refresh: refresh(current); show(current); break;
        }
    } else if (millis() - last_schedule_check >= kScheduleCheckMs) {
        last_schedule_check = millis();
        if (due(current)) {
            refresh(current);
            show(current);
        } else if (pages[current].ops->info.redraw_each_minute && hal::clock_valid() &&
                   displayed_minute != hal::now_epoch() / 60) {
            show(current, displayed_minute >= 0);
        }
    }
    delay(10);
}
