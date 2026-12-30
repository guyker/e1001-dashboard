#include "core/sample_state.hpp"

#include "core/page_status.hpp"

namespace core {
namespace {

constexpr ui::LocalTime kNow{2026, 12, 27, 0, 9, 41};
constexpr std::int64_t kNowEpoch = 1798364460;
constexpr std::int64_t kOldAgeSeconds = (3 * 60 + 26) * 60;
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

ScreenState make_sample_state(SampleState state, int page_index, int page_count,
                              const DashboardOps& dashboard, const void* model) {
    ScreenState s{};
    s.page_index = page_index;
    s.page_count = page_count;
    s.freshness = ui::Freshness::fresh;
    s.last_status = FetchStatus::ok;
    s.has_data = true;
    s.data_age_seconds = 0;
    s.device.time = {kNow, kNowEpoch, TimeSource::system};
    s.device.connectivity = {WifiResult::success, kNowEpoch, kNowEpoch, true};
    s.device.battery = {kNormalBattery, false, kNowEpoch};

    switch (state) {
        case SampleState::ok:
            break;
        case SampleState::stale:
            s.freshness = ui::Freshness::stale;
            s.data_age_seconds = kOldAgeSeconds;
            break;
        case SampleState::failed:
            s.freshness = ui::Freshness::failed;
            s.last_status = FetchStatus::timeout;
            s.data_age_seconds = kOldAgeSeconds;
            s.device.connectivity = {WifiResult::failed, kNowEpoch, kNowEpoch - kOldAgeSeconds, true};
            break;
        case SampleState::error:
            s.freshness = ui::Freshness::failed;
            s.last_status = FetchStatus::no_network;
            s.has_data = false;
            s.data_age_seconds.reset();
            s.device.connectivity = {WifiResult::failed, kNowEpoch, 0};
            break;
        case SampleState::low_battery:
            s.device.battery = {kLowBattery, true, kNowEpoch};
            break;
    }
    PageStatus status{};
    status.has_model = model != nullptr;
    status.has_update = s.has_data;
    status.updated = s.data_age_seconds ? kNowEpoch - *s.data_age_seconds : 0;
    s.device.indoor = indoor_snapshot(dashboard, model, status);
    return s;
}

}  // namespace core
