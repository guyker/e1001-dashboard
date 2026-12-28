#include <unity.h>

#include "core/page_status.hpp"

namespace {

// UTC as local time (Howard Hinnant's civil_from_days); the schedule tests cover time zones.
bool utc(void*, std::int64_t epoch, core::LocalDateTime& out) {
    const std::int64_t days = epoch / 86400 + 719468;
    const std::int64_t era = days / 146097;
    const auto doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned month = mp < 10 ? mp + 3 : mp - 9;
    const auto year = static_cast<std::int64_t>(yoe) + era * 400 + (month <= 2);
    const std::int64_t minute_of_day = (epoch / 60) % 1440;
    out = {static_cast<std::int16_t>(year), static_cast<std::uint8_t>(month),
           static_cast<std::uint8_t>(doy - (153 * mp + 2) / 5 + 1),
           static_cast<std::uint8_t>(minute_of_day / 60),
           static_cast<std::uint8_t>(minute_of_day % 60)};
    return true;
}

constexpr std::int64_t kMidnight = 1798329600;  // 2026-12-27T00:00:00Z
constexpr ui::LocalTime kLocal{2026, 12, 27, 0, 9, 41};

core::Schedule every_15_minutes() {
    core::Schedule schedule;
    schedule.windows[0] = {0, 1440, 15};
    schedule.count = 1;
    return schedule;
}

void first_fetch_is_due_and_success_is_fresh_until_the_next_tick() {
    const auto schedule = every_15_minutes();
    core::PageStatus status;
    const std::int64_t at = kMidnight + 9 * 3600 + 41 * 60;
    TEST_ASSERT_TRUE(core::fetch_due(status, at, schedule, utc, nullptr));
    TEST_ASSERT_EQUAL_INT(ui::Freshness::none, core::freshness(status, at, schedule, utc, nullptr));
    status.has_model = true;
    TEST_ASSERT_EQUAL_INT(ui::Freshness::none, core::freshness(status, at, schedule, utc, nullptr));

    core::record_fetch(status, core::FetchStatus::ok, at, kLocal);
    TEST_ASSERT_FALSE(core::fetch_due(status, at + 3 * 60, schedule, utc, nullptr));
    TEST_ASSERT_EQUAL_INT(ui::Freshness::fresh,
                          core::freshness(status, at + 3 * 60, schedule, utc, nullptr));
    // The next tick is 09:45.
    TEST_ASSERT_TRUE(core::fetch_due(status, at + 4 * 60, schedule, utc, nullptr));
    TEST_ASSERT_EQUAL_INT(ui::Freshness::stale,
                          core::freshness(status, at + 4 * 60, schedule, utc, nullptr));
}

void failure_keeps_data_and_waits_for_the_next_tick() {
    const auto schedule = every_15_minutes();
    core::PageStatus status;
    const std::int64_t at = kMidnight + 9 * 3600;
    core::record_fetch(status, core::FetchStatus::ok, at, kLocal);
    core::record_fetch(status, core::FetchStatus::timeout, at + 15 * 60, kLocal);
    TEST_ASSERT_TRUE(status.has_model);
    TEST_ASSERT_EQUAL_INT64(at, status.updated);
    TEST_ASSERT_EQUAL_INT(ui::Freshness::failed,
                          core::freshness(status, at + 16 * 60, schedule, utc, nullptr));
    TEST_ASSERT_FALSE(core::fetch_due(status, at + 16 * 60, schedule, utc, nullptr));
    TEST_ASSERT_TRUE(core::fetch_due(status, at + 30 * 60, schedule, utc, nullptr));
}

void no_ticks_means_never_due_or_stale() {
    core::Schedule paused;
    paused.windows[0] = {0, 1440, 0};
    paused.count = 1;
    core::PageStatus status;
    core::record_fetch(status, core::FetchStatus::ok, kMidnight, kLocal);
    TEST_ASSERT_FALSE(core::fetch_due(status, kMidnight + 86400, paused, utc, nullptr));
    TEST_ASSERT_EQUAL_INT(ui::Freshness::fresh,
                          core::freshness(status, kMidnight + 86400, paused, utc, nullptr));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(first_fetch_is_due_and_success_is_fresh_until_the_next_tick);
    RUN_TEST(failure_keeps_data_and_waits_for_the_next_tick);
    RUN_TEST(no_ticks_means_never_due_or_stale);
    return UNITY_END();
}
