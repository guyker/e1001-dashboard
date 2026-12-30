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
constexpr std::int64_t kMinute = 60;
constexpr std::int64_t kHour = 60 * kMinute;

core::Schedule every_15_minutes() {
    core::Schedule schedule;
    schedule.windows[0] = {0, 1440, 15};
    schedule.count = 1;
    return schedule;
}

void success_is_fresh_until_the_next_tick() {
    const auto schedule = every_15_minutes();
    core::PageStatus status;
    const std::int64_t at = kMidnight + 9 * 3600 + 41 * 60;
    TEST_ASSERT_EQUAL_INT(ui::Freshness::none, core::freshness(status, at, schedule, utc, nullptr));
    status.has_model = true;
    TEST_ASSERT_EQUAL_INT(ui::Freshness::none, core::freshness(status, at, schedule, utc, nullptr));

    core::record_fetch(status, core::FetchStatus::ok, at);
    TEST_ASSERT_EQUAL_INT(ui::Freshness::fresh,
                          core::freshness(status, at + 3 * 60, schedule, utc, nullptr));
    // The next tick is 09:45.
    const auto next = core::next_data_update(status, schedule, utc, nullptr);
    TEST_ASSERT_TRUE(next.has_value());
    TEST_ASSERT_EQUAL_INT64(at + 4 * 60, *next);
    TEST_ASSERT_EQUAL_INT(ui::Freshness::stale,
                          core::freshness(status, at + 4 * 60, schedule, utc, nullptr));
}

void failure_keeps_data_and_waits_for_the_next_tick() {
    const auto schedule = every_15_minutes();
    core::PageStatus status;
    const std::int64_t at = kMidnight + 9 * 3600;
    core::record_fetch(status, core::FetchStatus::ok, at);
    core::record_fetch(status, core::FetchStatus::timeout, at + 15 * 60);
    TEST_ASSERT_TRUE(status.has_model);
    TEST_ASSERT_EQUAL_INT64(at, status.updated);
    TEST_ASSERT_EQUAL_INT(ui::Freshness::failed,
                          core::freshness(status, at + 16 * 60, schedule, utc, nullptr));
    const auto next = core::next_data_update(status, schedule, utc, nullptr);
    TEST_ASSERT_TRUE(next.has_value());
    TEST_ASSERT_EQUAL_INT64(at + 30 * 60, *next);
}

void no_ticks_means_never_due_or_stale() {
    core::Schedule paused;
    paused.windows[0] = {0, 1440, 0};
    paused.count = 1;
    core::PageStatus status;
    core::record_fetch(status, core::FetchStatus::ok, kMidnight);
    TEST_ASSERT_FALSE(core::next_data_update(status, paused, utc, nullptr).has_value());
    TEST_ASSERT_EQUAL_INT(ui::Freshness::fresh,
                          core::freshness(status, kMidnight + 86400, paused, utc, nullptr));
}

void backoff_stops_after_three_retries_and_does_not_consume_the_data_tick() {
    core::Schedule schedule;
    schedule.windows[0] = {0, 1440, 60};
    schedule.count = 1;
    core::PageStatus status;
    const auto at = kMidnight + 9 * kHour + 9 * kMinute;
    core::record_fetch(status, core::FetchStatus::timeout, at);

    auto finished_at = at;
    for (const auto wait : {5 * kMinute, 15 * kMinute, 30 * kMinute}) {
        const auto retry = core::retry_deadline(status, finished_at, schedule, utc, nullptr);
        TEST_ASSERT_TRUE(retry.has_value());
        TEST_ASSERT_EQUAL_INT64(finished_at + wait, *retry);
        finished_at = *retry;
        if (wait == 30 * kMinute) {
            finished_at += 2 * kMinute;  // The retry started before the 10:00 tick.
        }
        core::record_fetch(status, core::FetchStatus::timeout, finished_at, true);
    }
    TEST_ASSERT_FALSE(core::retry_deadline(status, finished_at, schedule, utc, nullptr).has_value());
    const auto next = core::next_data_update(status, schedule, utc, nullptr);
    TEST_ASSERT_TRUE(next.has_value());
    TEST_ASSERT_EQUAL_INT64(kMidnight + 10 * kHour, *next);
    const auto due = core::choose_update(finished_at, next, std::nullopt, std::nullopt);
    TEST_ASSERT_TRUE(due.has_value());
    TEST_ASSERT_EQUAL_INT(core::UpdateKind::data, due->kind);
    core::record_fetch(status, core::FetchStatus::timeout, finished_at);
    const auto restarted = core::retry_deadline(status, finished_at, schedule, utc, nullptr);
    TEST_ASSERT_TRUE(restarted.has_value());
    TEST_ASSERT_EQUAL_INT64(finished_at + 5 * kMinute, *restarted);
}

void retries_do_not_run_in_quiet_hours() {
    core::Schedule schedule;
    schedule.windows[0] = {22 * 60, 2 * 60, 60};
    schedule.count = 1;
    core::PageStatus status;
    const auto close = kMidnight + 2 * kHour;
    core::record_fetch(status, core::FetchStatus::sensor_error, close - 10 * kMinute);
    const auto retry = core::retry_deadline(status, close - 10 * kMinute, schedule, utc, nullptr);
    TEST_ASSERT_TRUE(retry.has_value());
    TEST_ASSERT_EQUAL_INT64(close - 5 * kMinute, *retry);
    TEST_ASSERT_FALSE(core::retry_deadline(status, close, schedule, utc, nullptr).has_value());
    core::record_fetch(status, core::FetchStatus::sensor_error, close - 5 * kMinute);
    TEST_ASSERT_FALSE(
        core::retry_deadline(status, close - 5 * kMinute, schedule, utc, nullptr).has_value());
    core::record_fetch(status, core::FetchStatus::sensor_error, close + kMinute);
    TEST_ASSERT_FALSE(
        core::retry_deadline(status, close + kMinute, schedule, utc, nullptr).has_value());
}

void display_tick_wakes_on_its_own_but_loses_to_a_due_fetch() {
    auto display_schedule = every_15_minutes();
    display_schedule.windows[0] = {6 * 60, 23 * 60, 5};
    const auto at = kMidnight + 5 * kHour;
    const auto display = core::next_update(at, display_schedule, utc, nullptr);
    TEST_ASSERT_TRUE(display.has_value());
    TEST_ASSERT_EQUAL_INT64(kMidnight + 6 * kHour, *display);
    const auto data = *display + kHour;
    const auto retry = *display + 5 * kMinute;

    const auto wake = core::choose_update(at, data, retry, display);
    TEST_ASSERT_TRUE(wake.has_value());
    TEST_ASSERT_EQUAL_INT(core::UpdateKind::display, wake->kind);
    TEST_ASSERT_EQUAL_INT64(*display, wake->at);
    const auto due_retry = core::choose_update(retry, data, retry, display);
    TEST_ASSERT_TRUE(due_retry.has_value());
    TEST_ASSERT_EQUAL_INT(core::UpdateKind::retry, due_retry->kind);
    const auto due_data = core::choose_update(data, data, retry, display);
    TEST_ASSERT_TRUE(due_data.has_value());
    TEST_ASSERT_EQUAL_INT(core::UpdateKind::data, due_data->kind);
}

void absolute_staleness_and_unknown_age_do_not_discard_good_data() {
    const core::Schedule paused{};
    core::PageStatus status;
    core::record_fetch(status, core::FetchStatus::ok, kMidnight);
    const auto cutoff = kMidnight + 90 * kMinute;
    TEST_ASSERT_EQUAL_INT(ui::Freshness::fresh,
                          core::freshness(status, cutoff - 1, paused, utc, nullptr, 90));
    TEST_ASSERT_EQUAL_INT(ui::Freshness::stale,
                          core::freshness(status, cutoff, paused, utc, nullptr, 90));
    TEST_ASSERT_FALSE(core::data_age_seconds(status, kMidnight - 1).has_value());
    core::record_fetch(status, core::FetchStatus::timeout, cutoff);
    const auto age = core::data_age_seconds(status, cutoff);
    TEST_ASSERT_TRUE(age.has_value());
    TEST_ASSERT_EQUAL_INT64(90 * kMinute, *age);
    TEST_ASSERT_EQUAL_INT(ui::Freshness::failed,
                          core::freshness(status, cutoff, paused, utc, nullptr, 90));
    core::record_fetch(status, core::FetchStatus::ok, 0);
    TEST_ASSERT_FALSE(core::data_age_seconds(status, cutoff).has_value());
    TEST_ASSERT_EQUAL_INT(ui::Freshness::stale,
                          core::freshness(status, cutoff, paused, utc, nullptr, 90));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(success_is_fresh_until_the_next_tick);
    RUN_TEST(failure_keeps_data_and_waits_for_the_next_tick);
    RUN_TEST(no_ticks_means_never_due_or_stale);
    RUN_TEST(backoff_stops_after_three_retries_and_does_not_consume_the_data_tick);
    RUN_TEST(retries_do_not_run_in_quiet_hours);
    RUN_TEST(display_tick_wakes_on_its_own_but_loses_to_a_due_fetch);
    RUN_TEST(absolute_staleness_and_unknown_age_do_not_discard_good_data);
    return UNITY_END();
}
