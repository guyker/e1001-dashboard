#include "core/sample_state.hpp"

namespace core {
namespace {

constexpr ui::LocalTime kNow{2026, 12, 27, 0, 9, 41};
constexpr ui::LocalTime kRecentUpdate = kNow;
constexpr ui::LocalTime kOldUpdate{2026, 12, 27, 0, 6, 15};
constexpr int kNormalBattery = 82;
constexpr int kLowBattery = 12;

}  // namespace

const char* to_name(SampleState state) {
    switch (state) {
        case SampleState::ok: return "ok";
        case SampleState::stale: return "stale";
        case SampleState::failed: return "failed";
        case SampleState::error: return "error";
        case SampleState::low_battery: return "low_battery";
    }
    return "unknown";
}

ui::LocalTime sample_now() {
    return kNow;
}

bool sample_has_model(SampleState state) {
    return state != SampleState::error;
}

ScreenState make_sample_state(SampleState state, int page_index, int page_count) {
    ScreenState s{};
    s.page_index = page_index;
    s.page_count = page_count;
    s.freshness = ui::Freshness::fresh;
    s.last_status = FetchStatus::ok;
    s.has_update_time = true;
    s.updated_at = kRecentUpdate;
    s.now = kNow;
    s.wifi = ui::WifiState::connected;
    s.battery_percent = kNormalBattery;
    s.battery_low = false;

    switch (state) {
        case SampleState::ok:
            break;
        case SampleState::stale:
            s.freshness = ui::Freshness::stale;
            s.updated_at = kOldUpdate;
            break;
        case SampleState::failed:
            s.freshness = ui::Freshness::failed;
            s.last_status = FetchStatus::timeout;
            s.updated_at = kOldUpdate;
            s.wifi = ui::WifiState::failed;
            break;
        case SampleState::error:
            s.freshness = ui::Freshness::failed;
            s.last_status = FetchStatus::no_network;
            s.has_update_time = false;
            s.wifi = ui::WifiState::failed;
            break;
        case SampleState::low_battery:
            s.battery_percent = kLowBattery;
            s.battery_low = true;
            break;
    }
    return s;
}

}  // namespace core
