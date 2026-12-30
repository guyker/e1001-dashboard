#include <Arduino.h>
#include <SPI.h>
#include <esp_attr.h>
#include <gdey/GxEPD2_750_GDEY075T7.h>
#include <freertos/queue.h>
#include <freertos/timers.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <type_traits>

#include "core/alerts.hpp"
#include "core/cache.hpp"
#include "core/config.hpp"
#include "core/navigation.hpp"
#include "core/page_status.hpp"
#include "core/registry.hpp"
#include "core/screen.hpp"
#include "hal/battery.hpp"
#include "hal/cache_store.hpp"
#include "hal/config_store.hpp"
#include "hal/https.hpp"
#include "hal/network.hpp"
#include "hal/rtc.hpp"
#include "hal/sht4x.hpp"
#include "hal/sleep.hpp"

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
constexpr std::uint64_t kWakeButtonMask =
    (std::uint64_t{1} << kButtonLeft) | (std::uint64_t{1} << kButtonRight) |
    (std::uint64_t{1} << kButtonRefresh);
constexpr std::uint32_t kScheduleCheckMs = 1000;
constexpr unsigned kWifiTimeoutMs = 15000;
constexpr unsigned kNtpTimeoutMs = 10000;
constexpr std::uint32_t kRetainedVersion = 6;
constexpr std::uint16_t kSelectionSchemaVersion = 1;
constexpr char kSelectionKey[] = "selected_page";
constexpr char kAlertKey[] = "system_alerts";

enum class SystemPage : std::uint8_t { none, status, alerts };

static_assert(ui::kScreenWidth == GxEPD2_750_GDEY075T7::WIDTH &&
                  ui::kScreenHeight == GxEPD2_750_GDEY075T7::HEIGHT,
              "The frame must match the panel geometry");

struct CachedDeadline {
    bool known = false;
    std::optional<std::int64_t> at;
};

struct Page {
    const core::DashboardOps* ops;
    const core::DashboardConfig* config;
    core::PageStatus status;
    std::int64_t last_draw;
    CachedDeadline data_deadline;
    CachedDeadline display_deadline;
    core::CacheMetadata cache_metadata;
    int cache_slot;
    alignas(std::max_align_t) std::uint8_t model[core::kMaxModelBytes];
};

struct PersistedSelection {
    char dashboard_id[sizeof(core::DashboardConfig::id)];
};

struct RetainedPage {
    std::uint32_t version;
    PersistedSelection selection;
    core::PageStatus status;
    std::int64_t last_draw;
    core::TimeSource time_source;
    core::ConnectivitySnapshot connectivity;
    core::FetchStatus last_error;
    SystemPage system_page;
    std::optional<std::int64_t> last_failed_recovery;
    core::PageStatus indoor_status;
    std::optional<core::sht4x::Reading> indoor_reading;
    bool storage_warning;
    bool rtc_warning;
    bool alerts_dirty;
    core::AlertLog alerts;
    std::size_t model_record_size;
    std::uint8_t model_record[core::kCacheHeaderBytes + core::kMaxModelBytes];
};

static_assert(std::is_trivially_copyable<RetainedPage>::value, "RTC state must be trivially copyable");

RTC_DATA_ATTR RetainedPage retained{};
SPIClass panel_bus(HSPI);
GxEPD2_750_GDEY075T7 panel(kEpdCs, kEpdDc, kEpdReset, kEpdBusy);
ui::Frame frame;
core::DeviceConfig config;
Page pages[core::kMaxConfiguredDashboards];
int page_count = 0;
int current = 0;
SystemPage system_page = SystemPage::none;
core::NavigationLinger navigation;
Page* indoor_page = nullptr;
core::TimeSource time_source = core::TimeSource::unknown;
core::ConnectivitySnapshot connectivity;
core::BatterySnapshot battery;
core::FetchStatus last_error = core::FetchStatus::ok;
std::optional<std::int64_t> last_failed_recovery;
std::uint32_t last_schedule_check = 0;
bool panel_started = false;
bool sleep_unavailable = false;
bool storage_warning = false;
bool rtc_warning = false;
bool cache_write_failed = false;
core::AlertLog alerts;
bool alerts_dirty = false;
bool alert_write_blocked = false;
core::CacheMetadata alert_metadata{};
int alert_slot = -1;
core::CacheMetadata selected_page_metadata{};
int selected_page_slot = -1;
PersistedSelection saved_selection{};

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
std::atomic<bool> buttons_released{false};

void sample_buttons(TimerHandle_t) {
    const std::uint32_t now = millis();
    bool released = true;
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
        released = released && !down && !button.stable_pressed &&
                   now - button.changed_at >= kDebounceMs;
    }
    buttons_released.store(released, std::memory_order_release);
}

void push_frame() {
    if (!panel_started) {
        panel_bus.begin(kEpdClock, -1, kEpdMosi, -1);
        panel.selectSPI(panel_bus, SPISettings(kPanelSpiHz, MSBFIRST, SPI_MODE0));
        panel.init(0);
        panel_started = true;
    }
    // The controller takes 0 for black; the shared frame uses 1.
    panel.writeImageForFullRefresh(frame.data(), 0, 0, ui::kScreenWidth, ui::kScreenHeight, true);
    panel.refresh(false);
    panel.hibernate();
}

bool is_local(const Page& page) {
    return page.ops->fetch_direct == nullptr;
}

const core::Schedule& schedule_of(const Page& page) {
    return core::effective_schedule(config, *page.config);
}

void sample_battery() {
    battery.millivolts = hal::read_battery_millivolts();
    const auto now = hal::now_epoch();
    battery.sampled_at = battery.millivolts && hal::valid_epoch(now) ? now : 0;
    if (!battery.millivolts) {
        ESP_LOGW("E1001", "Battery voltage is unavailable");
    }
}

core::DeviceSnapshot device_snapshot(std::int64_t now, bool time_valid) {
    core::DeviceSnapshot snapshot{};
    if (time_valid) {
        snapshot.time = {hal::local_time(now), now, time_source};
    }
    if (indoor_page != nullptr) {
        snapshot.indoor = core::indoor_snapshot(*indoor_page->ops, indoor_page->model,
                                                indoor_page->status);
    }
    snapshot.connectivity = connectivity;
    snapshot.battery = battery;
    return snapshot;
}

void record_alert_change(bool changed) {
    if (changed) {
        alerts_dirty = true;
        alert_write_blocked = false;
    }
}

void set_alert(core::AlertKind kind, const char* dashboard_id, bool active,
               core::FetchStatus detail, std::int64_t timestamp) {
    record_alert_change(active ? core::raise_alert(alerts, kind, dashboard_id, detail, timestamp)
                               : core::resolve_alert(alerts, kind, dashboard_id, timestamp));
}

void load_alerts() {
    const auto result =
        hal::load_cache_record(kAlertKey, core::kAlertSchemaVersion, &alerts, sizeof alerts,
                               alert_metadata, alert_slot);
    if (result == hal::CacheReadResult::io_error || result == hal::CacheReadResult::invalid ||
        (result == hal::CacheReadResult::ok && !core::valid_alert_log(alerts))) {
        alerts = core::AlertLog{};
        storage_warning = true;
        Serial.println("E1001: alert history is unavailable");
    }
}

bool maintain_alerts(std::int64_t now) {
    const bool time_valid = hal::valid_epoch(now);
    const auto timestamp = time_valid ? now : 0;
    bool changed = false;
    if (time_valid || last_failed_recovery || rtc_warning) {
        changed = !time_valid || rtc_warning
                      ? core::raise_alert(alerts, core::AlertKind::time, "",
                                          core::FetchStatus::no_time, timestamp)
                      : core::resolve_alert(alerts, core::AlertKind::time, "", timestamp);
    }
    changed |= storage_warning
                   ? core::raise_alert(alerts, core::AlertKind::storage, "", core::FetchStatus::ok,
                                       timestamp)
                   : core::resolve_alert(alerts, core::AlertKind::storage, "", timestamp);
    changed |= core::expire_alerts(alerts, timestamp);
    record_alert_change(changed);
    if (!alerts_dirty || alert_write_blocked) {
        return changed;
    }
    const core::CacheMetadata metadata{alert_metadata.sequence + 1U, timestamp};
    int new_slot = alert_slot;
    if (hal::save_cache_record(kAlertKey, core::kAlertSchemaVersion, &alerts, sizeof alerts,
                               metadata, alert_slot, new_slot) == hal::CacheWriteResult::ok) {
        alert_metadata = metadata;
        alert_slot = new_slot;
        alerts_dirty = false;
    } else {
        storage_warning = true;
        cache_write_failed = true;
        changed |= core::raise_alert(alerts, core::AlertKind::storage, "", core::FetchStatus::ok,
                                     timestamp);
        alert_write_blocked = true;
        Serial.println("E1001: could not persist alert history");
    }
    return changed;
}

core::ScreenState screen_state(int index, std::int64_t now) {
    maintain_alerts(now);
    core::ScreenState state{};
    state.page_index = index;
    state.page_count = page_count + core::kSystemPageCount;
    state.device = device_snapshot(now, hal::valid_epoch(now));
    state.storage_warning = storage_warning;
    state.rtc_warning = rtc_warning;
    state.unread_alerts = core::unread_alert_count(alerts);
    return state;
}

void show(int index) {
    Page& page = pages[index];
    const std::int64_t now = hal::now_epoch();
    const bool time_valid = hal::valid_epoch(now);
    // A local page such as the clock is meaningless without the time; show its error panel.
    const bool local_without_time = is_local(page) && !time_valid;
    auto state = screen_state(index, now);
    if (local_without_time) {
        state.freshness = page.status.attempted || last_failed_recovery
                              ? ui::Freshness::failed
                              : ui::Freshness::none;
    } else {
        state.freshness = core::freshness(page.status, time_valid ? now : 0, schedule_of(page),
                                          hal::to_local, nullptr, page.config->stale_after_minutes);
    }
    state.last_status = local_without_time && page.status.last_status == core::FetchStatus::ok
                            ? core::FetchStatus::no_time
                            : page.status.last_status;
    state.has_data = page.status.has_update && !local_without_time;
    state.data_age_seconds = core::data_age_seconds(page.status, time_valid ? now : 0);
    const bool drawable = page.status.has_model && !local_without_time;
    core::render_dashboard(*page.ops, drawable ? page.model : nullptr, state, frame);
    page.last_draw = now;
    page.display_deadline.known = false;
    Serial.printf("E1001: showing '%s' (%d/%d), status: %s\n", page.ops->info.id, index + 1,
                  page_count, core::to_text(page.status.last_status));
    push_frame();
}

bool synchronize_time() {
    bool synchronized_now = false;
    if (!hal::sync_time(config.time, kNtpTimeoutMs, synchronized_now)) {
        return false;
    }
    if (synchronized_now) {
        time_source = core::TimeSource::ntp;
        rtc_warning = !hal::write_rtc_time(hal::now_epoch());
        if (rtc_warning) {
            Serial.println("E1001: could not update PCF8563 RTC after NTP sync");
        }
    }
    return true;
}

bool connect_wifi() {
    const bool connected = hal::wifi_connect(config.wifi, kWifiTimeoutMs);
    const auto now = hal::now_epoch();
    connectivity.last_attempt_at = hal::valid_epoch(now) ? now : 0;
    connectivity.last_result = connected ? core::WifiResult::success : core::WifiResult::failed;
    if (connected) {
        connectivity.last_success_at = connectivity.last_attempt_at;
        connectivity.has_success = true;
    }
    return connected;
}

core::FetchStatus connect_with_valid_time() {
    const bool connected = connect_wifi();
    const bool time_ready = connected && synchronize_time();
    const auto now = hal::now_epoch();
    if (hal::valid_epoch(now)) {
        last_failed_recovery.reset();
    } else {
        last_failed_recovery = now;
    }
    if (!connected) {
        return core::FetchStatus::no_network;
    }
    if (!time_ready) {
        hal::wifi_off();
        return core::FetchStatus::no_time;
    }
    return core::FetchStatus::ok;
}

core::FetchStatus recover_time() {
    if (hal::clock_valid()) {
        return core::FetchStatus::ok;
    }
    const auto result = connect_with_valid_time();
    if (result == core::FetchStatus::ok) {
        hal::wifi_off();
    }
    return result;
}

// Connects only as long as needed: local pages use Wi-Fi only to set an invalid clock.
core::FetchStatus fetch(Page& page) {
    const bool local = is_local(page);
    const char* direct = page.ops->info.direct_source;
    const bool unsupported_source = !local && page.config->has_source &&
                                    (direct == nullptr || std::strcmp(page.config->source, direct) != 0);
    if (local || unsupported_source) {
        const auto result = recover_time();
        if (result != core::FetchStatus::ok) {
            return result;
        }
        if (unsupported_source) {
            return core::FetchStatus::bad_settings;  // the server source arrives in phase 5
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
    const auto connected = connect_with_valid_time();
    if (connected != core::FetchStatus::ok) {
        return connected;
    }
    const auto result =
        page.ops->fetch_direct(page.config->settings_json, hal::https_transport(), page.model);
    hal::wifi_off();
    return result;
}

void refresh(int index, bool retry = false) {
    Page& page = pages[index];
    const core::FetchStatus result = fetch(page);
    const std::int64_t now = hal::now_epoch();
    if (result != core::FetchStatus::ok) {
        last_error = result;
    }
    const std::int64_t timestamp = hal::valid_epoch(now) ? now : 0;
    core::record_fetch(page.status, result, now, retry);
    if (result == core::FetchStatus::ok) {
        page.status.updated = timestamp;
    }
    if (result == core::FetchStatus::sensor_error ||
        (result == core::FetchStatus::ok && page.ops->update_sht4x != nullptr)) {
        set_alert(core::AlertKind::indoor, "", result == core::FetchStatus::sensor_error,
                  result, timestamp);
    }
    set_alert(core::AlertKind::update, page.ops->info.id,
              result != core::FetchStatus::ok && result != core::FetchStatus::sensor_error,
              result, timestamp);
    if (result == core::FetchStatus::ok &&
        core::cache_write_due(config.cache.dashboards, page.cache_metadata.fetched_at, timestamp)) {
        const core::CacheMetadata metadata{page.cache_metadata.sequence + 1U, timestamp};
        int new_slot = page.cache_slot;
        if (hal::save_cache_record(page.ops->info.id, page.ops->info.schema_version, page.model,
                                   page.ops->info.model_size, metadata, page.cache_slot,
                                   new_slot) == hal::CacheWriteResult::ok) {
            page.cache_metadata = metadata;
            page.cache_slot = new_slot;
        } else {
            storage_warning = true;
            cache_write_failed = true;
            Serial.printf("E1001: could not persist '%s' dashboard cache\n",
                          page.ops->info.id);
        }
    }
    if (!retry) {
        page.data_deadline.known = false;
    }
    Serial.printf("E1001: %s '%s': %s\n", retry ? "retried" : "fetched", page.ops->info.id,
                  core::to_text(result));
}

std::optional<std::int64_t> data_due(Page& page, std::int64_t now) {
    if (!page.status.attempted || page.status.last_attempt > now) {
        return now;
    }
    if (!hal::valid_epoch(page.status.last_regular_attempt) || page.status.last_regular_attempt > now) {
        return now;
    }
    if (!page.data_deadline.known) {
        page.data_deadline.at = core::next_data_update(page.status, schedule_of(page), hal::to_local,
                                                       nullptr);
        page.data_deadline.known = true;
    }
    return page.data_deadline.at;
}

std::int64_t recovery_due(std::int64_t now) {
    return core::clock_recovery_due(now, last_failed_recovery);
}

std::optional<core::ScheduledUpdate> next_due(Page& page, std::int64_t now) {
    if (!hal::valid_epoch(now)) {
        return core::ScheduledUpdate{recovery_due(now), core::UpdateKind::data};
    }
    const auto data = data_due(page, now);
    if (data && *data <= now) {
        return core::choose_update(now, data, std::nullopt, std::nullopt);
    }
    const auto& display_schedule = page.config->display_schedule;
    auto& display = page.display_deadline;
    if (!display.known) {
        const auto since = hal::valid_epoch(page.last_draw) && page.last_draw <= now
                               ? page.last_draw
                               : now;
        display.at = core::next_update(since, display_schedule, hal::to_local, nullptr);
        display.known = true;
    }
    if (display.at && *display.at <= now &&
        !core::in_schedule_window(now, display_schedule, hal::to_local, nullptr)) {
        display.at = core::next_update(now, display_schedule, hal::to_local, nullptr);
    }
    const auto retry = config.retry_failed_fetches
                           ? core::retry_deadline(page.status, now, schedule_of(page), hal::to_local,
                                                  nullptr)
                           : std::nullopt;
    return core::choose_update(now, data, retry, display.at);
}

void show_status() {
    const auto now = hal::now_epoch();
    const bool valid = hal::valid_epoch(now);
    const auto state = screen_state(page_count, now);

    char last_success[20] = "Never";
    if (connectivity.has_success) {
        core::format_local_stamp(last_success, sizeof last_success, connectivity.last_success_at,
                                 hal::to_local, nullptr);
    }
    char next[20] = "Not scheduled";
    const auto deadline = valid ? next_due(pages[current], now) : std::nullopt;
    if (!valid) {
        std::snprintf(next, sizeof next, "%s",
                      recovery_due(now) <= now ? "Due" : "Hourly recovery");
    } else if (deadline) {
        if (deadline->at <= now) {
            std::snprintf(next, sizeof next, "Due on return");
        } else {
            core::format_local_stamp(next, sizeof next, deadline->at, hal::to_local, nullptr);
        }
    }
    core::render_status_screen(state,
                               {valid ? pages[current].ops->info.title : "System time",
                                next, last_success, last_error},
                               frame);
    push_frame();
}

void show_alerts() {
    const auto state = screen_state(page_count + 1, hal::now_epoch());
    core::render_alerts_screen(state, alerts, hal::to_local, nullptr, frame);
    push_frame();
}

void recover_system_time() {
    if (!hal::clock_valid()) {
        const auto result = recover_time();
        if (result != core::FetchStatus::ok) {
            last_error = result;
        }
        Serial.printf("E1001: system clock recovery: %s\n", core::to_text(result));
    }
}

void run_due() {
    const std::int64_t now = hal::now_epoch();
    if (system_page != SystemPage::none) {
        if (!hal::valid_epoch(now) && recovery_due(now) <= now) {
            recover_system_time();
            if (system_page == SystemPage::status) {
                show_status();
            } else {
                show_alerts();
            }
        }
        return;
    }
    if (navigation.waiting(millis())) {
        return;
    }
    navigation.cancel();
    const auto update = next_due(pages[current], now);
    if (update && update->at <= now) {
        if (update->kind != core::UpdateKind::display) {
            refresh(current, update->kind == core::UpdateKind::retry);
        }
        show(current);
    }
}

void persist_selection(int index) {
    const core::PersistPolicyConfig& policy = config.cache.selected_page;
    if (std::strcmp(saved_selection.dashboard_id, pages[index].ops->info.id) == 0) {
        return;
    }
    const std::int64_t now = hal::clock_valid() ? hal::now_epoch() : 0;
    if (!core::cache_write_due(policy, selected_page_metadata.fetched_at, now)) {
        return;
    }
    PersistedSelection selection{};
    std::snprintf(selection.dashboard_id, sizeof(selection.dashboard_id), "%s",
                  pages[index].ops->info.id);
    const core::CacheMetadata metadata{selected_page_metadata.sequence + 1U, now};
    int new_slot = selected_page_slot;
    if (hal::save_cache_record(kSelectionKey, kSelectionSchemaVersion, &selection,
                               sizeof(selection), metadata, selected_page_slot,
                               new_slot) == hal::CacheWriteResult::ok) {
        selected_page_metadata = metadata;
        selected_page_slot = new_slot;
        saved_selection = selection;
    } else {
        storage_warning = true;
        cache_write_failed = true;
        Serial.println("E1001: could not persist selected dashboard");
    }
}

void open_dashboard(int index) {
    const bool changed = index != current;
    current = index;
    if (changed) {
        persist_selection(index);
    }
    show(index);
    navigation.begin(millis());
}

void navigate(int step) {
    const int count = page_count + core::kSystemPageCount;
    const int visible = system_page == SystemPage::none
                            ? current
                            : page_count + (system_page == SystemPage::alerts ? 1 : 0);
    const int target = (visible + step + count) % count;
    if (target == page_count) {
        system_page = SystemPage::status;
        navigation.cancel();
        show_status();
    } else if (target == page_count + 1) {
        system_page = SystemPage::alerts;
        navigation.cancel();
        show_alerts();
    } else {
        system_page = SystemPage::none;
        open_dashboard(target);
    }
}

bool load_pages(char* problem, std::size_t size) {
    core::ConfigError error;
    if (!hal::load_config(config, error)) {
        std::snprintf(problem, size, "%s: %s", error.path, error.reason);
        return false;
    }
    hal::configure_timezone(config.time);
    if (hal::clock_valid()) {
        time_source = core::TimeSource::system;
    } else if (hal::restore_time_from_rtc()) {
        time_source = core::TimeSource::rtc;
    } else {
        Serial.println("E1001: PCF8563 has no valid time; network sync will be required");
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
        if (ops->cached_sht4x != nullptr) {
            indoor_page = &page;
        }
        page.status = core::PageStatus{};
        page.cache_metadata = {};
        page.cache_slot = -1;
        ops->init_model(page.model);
        page.status.has_model = is_local(page);
        if (config.cache.dashboards.policy != core::WritePolicy::off) {
            const hal::CacheReadResult cached =
                hal::load_cache_record(ops->info.id, ops->info.schema_version, page.model,
                                       ops->info.model_size, page.cache_metadata, page.cache_slot);
            if (cached == hal::CacheReadResult::ok) {
                page.status.has_model = true;
                page.status.attempted = hal::valid_epoch(page.cache_metadata.fetched_at) &&
                                        hal::clock_valid();
                page.status.last_status = core::FetchStatus::ok;
                page.status.last_attempt = page.cache_metadata.fetched_at;
                page.status.last_regular_attempt = page.cache_metadata.fetched_at;
                page.status.has_update = true;
                page.status.updated = hal::valid_epoch(page.cache_metadata.fetched_at)
                                          ? page.cache_metadata.fetched_at
                                          : 0;
            } else if (cached == hal::CacheReadResult::invalid ||
                       cached == hal::CacheReadResult::io_error) {
                storage_warning = true;
                Serial.printf("E1001: dashboard cache for '%s' is unavailable\n",
                              ops->info.id);
            }
        }
    }
    if (page_count == 0) {
        std::snprintf(problem, size, "$.dashboards: no dashboard is enabled");
        return false;
    }
    return true;
}

int find_page(const PersistedSelection& selection) {
    if (std::memchr(selection.dashboard_id, '\0', sizeof(selection.dashboard_id)) == nullptr) {
        return -1;
    }
    for (int i = 0; i < page_count; ++i) {
        if (std::strcmp(selection.dashboard_id, pages[i].ops->info.id) == 0) {
            return i;
        }
    }
    return -1;
}

void load_selection() {
    if (config.cache.selected_page.policy != core::WritePolicy::off) {
        PersistedSelection selection{};
        const hal::CacheReadResult cached =
            hal::load_cache_record(kSelectionKey, kSelectionSchemaVersion, &selection,
                                   sizeof(selection), selected_page_metadata, selected_page_slot);
        if (cached == hal::CacheReadResult::ok &&
            std::memchr(selection.dashboard_id, '\0', sizeof(selection.dashboard_id)) != nullptr) {
            saved_selection = selection;
            const int index = find_page(selection);
            current = index >= 0 ? index : 0;
        } else if (cached == hal::CacheReadResult::invalid ||
                   cached == hal::CacheReadResult::io_error || cached == hal::CacheReadResult::ok) {
            storage_warning = true;
            Serial.println("E1001: selected-dashboard cache is unavailable");
        }
    }
}

bool restore_retained_state() {
    if (retained.version != kRetainedVersion) {
        ESP_LOGW("E1001", "No retained state after deep sleep");
        return false;
    }
    if (time_source == core::TimeSource::system && retained.time_source != core::TimeSource::unknown) {
        time_source = retained.time_source;
    }
    connectivity = retained.connectivity;
    last_error = retained.last_error;
    if (!hal::clock_valid()) {
        last_failed_recovery = retained.last_failed_recovery;
    }
    storage_warning = storage_warning || retained.storage_warning;
    rtc_warning = retained.rtc_warning;
    if (retained.alerts_dirty && core::valid_alert_log(retained.alerts)) {
        alerts = retained.alerts;
        alerts_dirty = true;
    }
    if (indoor_page != nullptr && retained.indoor_reading) {
        if (indoor_page->ops->update_sht4x(*retained.indoor_reading, indoor_page->model) ==
            core::FetchStatus::ok) {
            indoor_page->status = retained.indoor_status;
        } else {
            ESP_LOGW("E1001", "Discarding invalid retained indoor reading");
        }
    } else if (indoor_page != nullptr && !indoor_page->status.has_update &&
               !retained.indoor_status.has_update) {
        indoor_page->status = retained.indoor_status;
    }

    const int index = find_page(retained.selection);
    if (index < 0) {
        ESP_LOGW("E1001", "Retained dashboard is not available");
        return false;
    }
    Page& page = pages[index];
    if (retained.model_record_size != 0) {
        core::CacheMetadata metadata{};
        if (retained.model_record_size > sizeof(retained.model_record) ||
            !core::decode_cache_record(retained.model_record, retained.model_record_size,
                                       page.ops->info.schema_version, page.model,
                                       page.ops->info.model_size, metadata)) {
            ESP_LOGW("E1001", "Discarding invalid retained dashboard");
            return false;
        }
    }
    current = index;
    if (retained.system_page <= SystemPage::alerts) {
        system_page = retained.system_page;
    }
    page.status = retained.status;
    page.last_draw = retained.last_draw;
    return true;
}

bool retain_current_page() {
    const Page& page = pages[current];
    retained.version = 0;
    std::snprintf(retained.selection.dashboard_id, sizeof(retained.selection.dashboard_id), "%s",
                  page.ops->info.id);
    retained.status = page.status;
    retained.last_draw = page.last_draw;
    retained.time_source = time_source;
    retained.connectivity = connectivity;
    retained.last_error = last_error;
    retained.system_page = system_page;
    retained.last_failed_recovery = last_failed_recovery;
    if (indoor_page != nullptr) {
        retained.indoor_status = indoor_page->status;
        retained.indoor_reading = indoor_page->ops->cached_sht4x(indoor_page->model);
    } else {
        retained.indoor_status = {};
        retained.indoor_reading.reset();
    }
    retained.storage_warning = storage_warning;
    retained.rtc_warning = rtc_warning;
    retained.alerts_dirty = alerts_dirty;
    if (alerts_dirty) {
        retained.alerts = alerts;
    }
    retained.model_record_size = 0;
    if (page.status.has_model &&
        !core::encode_cache_record(page.ops->info.schema_version, page.model, page.ops->info.model_size,
                                   {}, retained.model_record, sizeof(retained.model_record),
                                   retained.model_record_size)) {
        ESP_LOGE("E1001", "Cannot retain current dashboard for deep sleep");
        return false;
    }
    retained.version = kRetainedVersion;
    return true;
}

void handle_button(ButtonAction action, bool from_wake = false) {
    switch (action) {
        case ButtonAction::left: navigate(-1); break;
        case ButtonAction::right: navigate(1); break;
        case ButtonAction::refresh:
            navigation.cancel();
            if (system_page == SystemPage::status) {
                recover_system_time();
                if (!from_wake) {
                    sample_battery();
                }
                show_status();
            } else if (system_page == SystemPage::alerts) {
                const auto now = hal::now_epoch();
                record_alert_change(core::acknowledge_alerts(alerts, hal::valid_epoch(now) ? now : 0));
                show_alerts();
            } else {
                refresh(current);
                show(current);
            }
            break;
    }
}

void try_sleep() {
    if (!config.power.deep_sleep || sleep_unavailable ||
        (cache_write_failed && config.cache.write_failure == core::WriteFailurePolicy::warn_and_stay_awake) ||
        navigation.waiting(millis()) ||
        !buttons_released.load(std::memory_order_acquire) || uxQueueMessagesWaiting(button_queue) != 0) {
        return;
    }
    const std::int64_t now = hal::now_epoch();
    std::optional<std::int64_t> deadline;
    if (!hal::valid_epoch(now)) {
        deadline = recovery_due(now);
    } else if (system_page == SystemPage::none) {
        if (const auto update = next_due(pages[current], now)) {
            deadline = update->at;
        }
    }
    const auto delay_seconds =
        core::wake_delay_seconds(now, deadline, config.power.idle_check_minutes);
    if (delay_seconds && *delay_seconds == 0) {
        return;
    }
    if (!retain_current_page()) {
        sleep_unavailable = true;
        return;
    }
    sleep_unavailable =
        hal::sleep_until_wake(kWakeButtonMask, delay_seconds) == hal::SleepResult::unavailable;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    const hal::WakeEvent wake = hal::wake_event();

    // The unused microSD slot shares the panel's SPI bus.
    pinMode(kSdCs, OUTPUT);
    digitalWrite(kSdCs, HIGH);
    for (Button& button : buttons) {
        if (wake.from_sleep) {
            sleep_unavailable = !hal::restore_wake_button(button.pin) || sleep_unavailable;
        } else {
            pinMode(button.pin, INPUT_PULLUP);
        }
        if ((wake.buttons & (std::uint64_t{1} << button.pin)) != 0) {
            button.stable_pressed = true;
            button.raw_pressed = digitalRead(button.pin) == LOW;
            button.changed_at = millis();
        }
    }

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
        core::render_startup_error(frame);
        push_frame();
        page_count = 0;
        return;
    }
    load_selection();
    load_alerts();
    const bool resumed = config.power.deep_sleep && wake.from_sleep && restore_retained_state();
    sample_battery();
    if (maintain_alerts(hal::now_epoch()) && resumed && wake.buttons == 0 &&
        system_page == SystemPage::alerts) {
        show_alerts();
    }
    if (wake.buttons != 0 && config.power.deep_sleep) {
        for (const Button& button : buttons) {
            if ((wake.buttons & (std::uint64_t{1} << button.pin)) != 0) {
                handle_button(button.action, true);
            }
        }
    } else if (!resumed) {
        show(current);
        if (uxQueueMessagesWaiting(button_queue) == 0) {
            run_due();
        }
    } else if (uxQueueMessagesWaiting(button_queue) == 0) {
        run_due();
    }
}

void loop() {
    if (page_count == 0) {
        delay(1000);
        return;
    }
    ButtonAction action;
    if (xQueueReceive(button_queue, &action, 0) == pdPASS) {
        handle_button(action);
    } else if (const auto now = millis(); now - last_schedule_check >= kScheduleCheckMs ||
                                         navigation.ready(now)) {
        last_schedule_check = now;
        run_due();
        if (maintain_alerts(hal::now_epoch()) && system_page == SystemPage::alerts) {
            show_alerts();
        }
    }
    try_sleep();
    delay(10);
}
