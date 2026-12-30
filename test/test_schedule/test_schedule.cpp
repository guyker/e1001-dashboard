#include <unity.h>

#include <cstdint>
#include <limits>

#include "core/schedule.hpp"

constexpr std::int64_t kSecondsPerMinute = 60;
constexpr std::int64_t kSecondsPerHour = 60 * kSecondsPerMinute;
constexpr std::int64_t kSecondsPerDay = 24 * kSecondsPerHour;

struct TestZone {
    std::int64_t spring_forward_at = std::numeric_limits<std::int64_t>::max();
    std::int64_t fall_back_at = std::numeric_limits<std::int64_t>::max();
};

std::int64_t days_from_civil(int year, unsigned month, unsigned day) {
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
    const unsigned adjusted_month = month > 2 ? month - 3 : month + 9;
    const unsigned day_of_year = (153 * adjusted_month + 2) / 5 + day - 1;
    const unsigned day_of_era =
        year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(day_of_era) - 719468;
}

void civil_from_days(std::int64_t days, int& year, unsigned& month, unsigned& day) {
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned day_of_era = static_cast<unsigned>(days - era * 146097);
    const unsigned year_of_era =
        (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    year = static_cast<int>(year_of_era) + static_cast<int>(era * 400);
    const unsigned day_of_year =
        day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const unsigned month_prime = (5 * day_of_year + 2) / 153;
    day = day_of_year - (153 * month_prime + 2) / 5 + 1;
    month = month_prime < 10 ? month_prime + 3 : month_prime - 9;
    year += month <= 2;
}

bool utc_to_local(void* context, std::int64_t epoch_seconds, core::LocalDateTime& out) {
    const TestZone& zone = *static_cast<const TestZone*>(context);
    std::int64_t offset = 0;
    if (zone.spring_forward_at <= epoch_seconds && epoch_seconds < zone.fall_back_at) {
        offset = kSecondsPerHour;
    }
    const std::int64_t local_seconds = epoch_seconds + offset;
    std::int64_t days = local_seconds / kSecondsPerDay;
    std::int64_t day_seconds = local_seconds % kSecondsPerDay;
    if (day_seconds < 0) {
        --days;
        day_seconds += kSecondsPerDay;
    }
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    civil_from_days(days, year, month, day);
    out.year = static_cast<std::int16_t>(year);
    out.month = static_cast<std::uint8_t>(month);
    out.day = static_cast<std::uint8_t>(day);
    out.hour = static_cast<std::uint8_t>(day_seconds / kSecondsPerHour);
    out.minute = static_cast<std::uint8_t>((day_seconds % kSecondsPerHour) / kSecondsPerMinute);
    return true;
}

std::int64_t utc(int year, unsigned month, unsigned day, unsigned hour, unsigned minute) {
    return days_from_civil(year, month, day) * kSecondsPerDay +
           static_cast<std::int64_t>(hour) * kSecondsPerHour +
           static_cast<std::int64_t>(minute) * kSecondsPerMinute;
}

core::Schedule one_window(unsigned from, unsigned to, unsigned every) {
    core::Schedule schedule{};
    schedule.count = 1;
    schedule.windows[0] = {static_cast<std::uint16_t>(from), static_cast<std::uint16_t>(to),
                           static_cast<std::uint16_t>(every)};
    return schedule;
}

std::optional<std::int64_t> next(const core::Schedule& schedule, std::int64_t now,
                                 TestZone* zone = nullptr) {
    TestZone utc_zone{};
    return core::next_update(now, schedule, utc_to_local, zone == nullptr ? &utc_zone : zone);
}

void test_scheduleParserAllows24HoursOnlyForWindowEnds() {
    std::uint16_t minute = 777;

    TEST_ASSERT_TRUE(core::parse_time_of_day("24:00", true, minute));
    TEST_ASSERT_EQUAL_UINT(1440, minute);
    TEST_ASSERT_FALSE(core::parse_time_of_day("24:00", false, minute));
    TEST_ASSERT_FALSE(core::parse_time_of_day("24:01", true, minute));
    TEST_ASSERT_FALSE(core::parse_time_of_day("12:60", true, minute));
    TEST_ASSERT_FALSE(core::parse_time_of_day("1:00", false, minute));
    TEST_ASSERT_FALSE(core::parse_time_of_day("12:00 ", false, minute));
}

void test_scheduleDateValidationHonorsLeapYearsAndCalendarBounds() {
    TEST_ASSERT_TRUE(core::valid_local_date_time({2024, 2, 29, 23, 59}));
    TEST_ASSERT_TRUE(core::valid_local_date_time({2024, 1, 31, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({2024, 1, 0, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({2024, 4, 31, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({2023, 2, 29, 12, 0}));
    TEST_ASSERT_TRUE(core::valid_local_date_time({2000, 2, 29, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({1900, 2, 29, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({2024, 13, 1, 0, 0}));
    TEST_ASSERT_FALSE(core::valid_local_date_time({2024, 1, 1, 24, 0}));
}

void test_scheduleRejectsZeroLengthAndOutOfRangeWindows() {
    core::ScheduleError error{};

    TEST_ASSERT_FALSE(core::validate_schedule(one_window(600, 600, 15), error));
    TEST_ASSERT_EQUAL_UINT(0, error.window_index);
    TEST_ASSERT_EQUAL_STRING("window must have a nonzero duration", error.reason);
    TEST_ASSERT_FALSE(core::validate_schedule(one_window(1440, 10, 15), error));
    TEST_ASSERT_EQUAL_STRING("from must be between 00:00 and 23:59", error.reason);
    TEST_ASSERT_FALSE(core::validate_schedule(one_window(10, 1441, 15), error));
    TEST_ASSERT_EQUAL_STRING("to must be between 00:00 and 24:00", error.reason);
    TEST_ASSERT_FALSE(core::validate_schedule(one_window(10, 20, 1441), error));
    TEST_ASSERT_EQUAL_STRING("every must be between 0 and 1440", error.reason);
}

void test_scheduleAcceptsDisabledAndMaximumCadenceValues() {
    core::Schedule schedule{};
    schedule.count = 2;
    schedule.windows[0] = {0, 60, 0};
    schedule.windows[1] = {60, 1440, 1440};
    core::ScheduleError error{};

    TEST_ASSERT_TRUE(core::validate_schedule(schedule, error));
    const auto result = next(one_window(9 * 60, 20 * 60, 1440), utc(2026, 12, 27, 9, 1));
    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 28, 9, 0), *result);
}

void test_scheduleRejectsMoreWindowsThanItsFixedCapacity() {
    core::Schedule schedule{};
    schedule.count = core::kMaxScheduleWindows + 1;
    core::ScheduleError error{};

    TEST_ASSERT_FALSE(core::validate_schedule(schedule, error));
    TEST_ASSERT_EQUAL_STRING("too many schedule windows", error.reason);
}

void test_scheduleAcceptsItsFullWindowCapacityAndTouchingMidnightBoundaries() {
    core::Schedule schedule{};
    schedule.count = core::kMaxScheduleWindows;
    for (std::size_t i = 0; i < core::kMaxScheduleWindows; ++i) {
        schedule.windows[i] = {static_cast<std::uint16_t>(i * 120),
                               static_cast<std::uint16_t>((i + 1) * 120), 0};
    }
    core::ScheduleError error{};

    TEST_ASSERT_TRUE(core::validate_schedule(schedule, error));
    schedule.count = 2;
    schedule.windows[0] = {1320, 0, 0};
    schedule.windows[1] = {0, 60, 15};
    TEST_ASSERT_TRUE(core::validate_schedule(schedule, error));
}

void test_scheduleRejectsNormalAndMidnightWrappedOverlapsButAllowsTouchingEdges() {
    core::Schedule schedule{};
    schedule.count = 2;
    schedule.windows[0] = {540, 660, 15};
    schedule.windows[1] = {659, 700, 0};
    core::ScheduleError error{};
    TEST_ASSERT_FALSE(core::validate_schedule(schedule, error));
    TEST_ASSERT_EQUAL_UINT(1, error.window_index);

    schedule.windows[0] = {1320, 120, 0};
    schedule.windows[1] = {60, 180, 15};
    TEST_ASSERT_FALSE(core::validate_schedule(schedule, error));

    schedule.windows[0] = {540, 600, 15};
    schedule.windows[1] = {600, 660, 15};
    TEST_ASSERT_TRUE(core::validate_schedule(schedule, error));
}

void test_scheduleReturnsFirstTickAtTheWindowStart() {
    const core::Schedule schedule = one_window(10 * 60, 11 * 60, 15);
    const auto result = next(schedule, utc(2026, 12, 27, 9, 59));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 27, 10, 0), *result);
}

void test_scheduleAdvancesFromWindowStartByTheConfiguredCadence() {
    const core::Schedule schedule = one_window(10 * 60, 12 * 60, 15);
    const auto result = next(schedule, utc(2026, 12, 27, 10, 1));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 27, 10, 15), *result);
}

void test_scheduleAtAnExactTickReturnsTheNextStrictlyFutureTick() {
    const core::Schedule schedule = one_window(10 * 60, 12 * 60, 15);
    const auto result = next(schedule, utc(2026, 12, 27, 10, 0));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 27, 10, 15), *result);
}

void test_scheduleTreatsTheEndAsExclusiveAndFindsTheNextDayStart() {
    const core::Schedule schedule = one_window(10 * 60, 10 * 60 + 2, 1);
    const auto result = next(schedule, utc(2026, 12, 27, 10, 1));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 28, 10, 0), *result);
}

void test_scheduleDoesNotWakeForDisabledIntervals() {
    const core::Schedule schedule = one_window(9 * 60, 20 * 60, 0);

    TEST_ASSERT_FALSE(next(schedule, utc(2026, 12, 27, 9, 0)).has_value());
}

void test_scheduleDoesNotWakeInGapsBetweenWindows() {
    core::Schedule schedule{};
    schedule.count = 2;
    schedule.windows[0] = {540, 600, 15};
    schedule.windows[1] = {660, 720, 30};
    const auto result = next(schedule, utc(2026, 12, 27, 10, 30));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 27, 11, 0), *result);
}

void test_scheduleWrapsCadenceAcrossMidnight() {
    const core::Schedule schedule = one_window(22 * 60, 2 * 60, 60);
    const auto result = next(schedule, utc(2026, 12, 27, 23, 30));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 28, 0, 0), *result);
}

void test_scheduleCanTickInTheLatePartOfAMidnightWrappedWindow() {
    const core::Schedule schedule = one_window(22 * 60, 2 * 60, 60);
    const auto result = next(schedule, utc(2026, 12, 27, 22, 30));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 27, 23, 0), *result);
}

void test_scheduleReturnsNoUpdateForAnEmptySchedule() {
    const core::Schedule schedule{};

    TEST_ASSERT_FALSE(next(schedule, utc(2026, 12, 27, 9, 0)).has_value());
}

void test_scheduleAdvancesAcrossLocalYearRollover() {
    const core::Schedule schedule = one_window(0, 60, 30);
    const auto result = next(schedule, utc(2026, 12, 31, 23, 59));

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2027, 1, 1, 0, 0), *result);
}

void test_scheduleSkipsNonexistentSpringForwardCadenceTicks() {
    TestZone zone{};
    zone.spring_forward_at = utc(2026, 3, 29, 1, 0);
    zone.fall_back_at = std::numeric_limits<std::int64_t>::max();
    const core::Schedule schedule = one_window(60, 4 * 60, 40);
    const auto result = next(schedule, utc(2026, 3, 29, 0, 45), &zone);

    TEST_ASSERT_TRUE(result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 29, 1, 20), *result);  // Local time jumps to 02:20.
}

void test_scheduleFindsRepeatedFallBackWallTimeAsANewInstant() {
    TestZone zone{};
    zone.spring_forward_at = std::numeric_limits<std::int64_t>::max();
    zone.fall_back_at = utc(2026, 10, 25, 1, 0);
    const core::Schedule schedule = one_window(60, 120, 30);
    const auto first_result = next(schedule, utc(2026, 10, 25, 0, 45), &zone);
    const auto second_result = next(schedule, utc(2026, 10, 25, 1, 1), &zone);

    TEST_ASSERT_TRUE(first_result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 10, 25, 1, 0), *first_result);
    TEST_ASSERT_TRUE(second_result.has_value());
    TEST_ASSERT_EQUAL_INT64(utc(2026, 10, 25, 1, 30), *second_result);
}

void test_scheduleRejectsInvalidCalendarFromTimezoneConverter() {
    const core::Schedule schedule = one_window(10 * 60, 11 * 60, 15);
    const auto result = core::next_update(
        utc(2026, 12, 27, 9, 59), schedule,
        [](void*, std::int64_t, core::LocalDateTime& out) {
            out = {2023, 2, 29, 10, 0};
            return true;
        },
        nullptr);

    TEST_ASSERT_FALSE(result.has_value());
}

void test_scheduleReturnsNoUpdateWhenTimezoneConversionFails() {
    const core::Schedule schedule = one_window(10 * 60, 11 * 60, 15);
    const auto result = core::next_update(
        utc(2026, 12, 27, 9, 59), schedule,
        [](void*, std::int64_t, core::LocalDateTime&) { return false; }, nullptr);

    TEST_ASSERT_FALSE(result.has_value());
}

void test_scheduleRejectsInvalidScheduleBeforeSearching() {
    const core::Schedule invalid_schedule = one_window(10 * 60, 10 * 60, 15);
    const auto invalid_result = next(invalid_schedule, utc(2026, 12, 27, 9, 59));
    TEST_ASSERT_FALSE(invalid_result.has_value());
}

void test_wakeDelayUsesDueUpdateBeforeAnyIdleCheck() {
    TEST_ASSERT_EQUAL_UINT32(3600, core::wake_delay_seconds(100, 3700, 10).value());
    TEST_ASSERT_EQUAL_UINT32(1, core::wake_delay_seconds(3699, 3700, 0).value());
    TEST_ASSERT_EQUAL_UINT32(0, core::wake_delay_seconds(3700, 3700, 10).value());
    TEST_ASSERT_EQUAL_UINT32(0, core::wake_delay_seconds(3800, 3700, 10).value());
}

void test_wakeDelayUsesButtonOnlyOrConfiguredIdleTimerWithoutAnUpdate() {
    TEST_ASSERT_FALSE(core::wake_delay_seconds(100, std::nullopt, 0).has_value());
    TEST_ASSERT_EQUAL_UINT32(1800, core::wake_delay_seconds(100, std::nullopt, 30).value());
}

void test_clockRecoveryIsDueImmediatelyWithoutAComparableFailure() {
    TEST_ASSERT_EQUAL_INT64(100, core::clock_recovery_due(100, std::nullopt));
    TEST_ASSERT_EQUAL_INT64(100, core::clock_recovery_due(100, 101));
}

void test_clockRecoveryKeepsTheSameDeadlineAfterAnEarlyWake() {
    constexpr std::int64_t kFailedAt = 0;
    constexpr std::int64_t kDueAt = 3600;
    const auto deadline = core::clock_recovery_due(100, kFailedAt);
    TEST_ASSERT_EQUAL_INT64(kDueAt, deadline);
    TEST_ASSERT_EQUAL_UINT32(3500, core::wake_delay_seconds(100, deadline, 0).value());
    TEST_ASSERT_EQUAL_INT64(kDueAt, core::clock_recovery_due(kDueAt - 1, kFailedAt));
    TEST_ASSERT_EQUAL_INT64(kDueAt, core::clock_recovery_due(kDueAt, kFailedAt));
    TEST_ASSERT_EQUAL_UINT32(0, core::wake_delay_seconds(kDueAt, deadline, 0).value());
}

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_scheduleParserAllows24HoursOnlyForWindowEnds);
    RUN_TEST(test_scheduleDateValidationHonorsLeapYearsAndCalendarBounds);
    RUN_TEST(test_scheduleRejectsZeroLengthAndOutOfRangeWindows);
    RUN_TEST(test_scheduleAcceptsDisabledAndMaximumCadenceValues);
    RUN_TEST(test_scheduleRejectsMoreWindowsThanItsFixedCapacity);
    RUN_TEST(test_scheduleAcceptsItsFullWindowCapacityAndTouchingMidnightBoundaries);
    RUN_TEST(test_scheduleRejectsNormalAndMidnightWrappedOverlapsButAllowsTouchingEdges);
    RUN_TEST(test_scheduleReturnsFirstTickAtTheWindowStart);
    RUN_TEST(test_scheduleAdvancesFromWindowStartByTheConfiguredCadence);
    RUN_TEST(test_scheduleAtAnExactTickReturnsTheNextStrictlyFutureTick);
    RUN_TEST(test_scheduleTreatsTheEndAsExclusiveAndFindsTheNextDayStart);
    RUN_TEST(test_scheduleDoesNotWakeForDisabledIntervals);
    RUN_TEST(test_scheduleDoesNotWakeInGapsBetweenWindows);
    RUN_TEST(test_scheduleWrapsCadenceAcrossMidnight);
    RUN_TEST(test_scheduleCanTickInTheLatePartOfAMidnightWrappedWindow);
    RUN_TEST(test_scheduleReturnsNoUpdateForAnEmptySchedule);
    RUN_TEST(test_scheduleAdvancesAcrossLocalYearRollover);
    RUN_TEST(test_scheduleSkipsNonexistentSpringForwardCadenceTicks);
    RUN_TEST(test_scheduleFindsRepeatedFallBackWallTimeAsANewInstant);
    RUN_TEST(test_scheduleRejectsInvalidCalendarFromTimezoneConverter);
    RUN_TEST(test_scheduleReturnsNoUpdateWhenTimezoneConversionFails);
    RUN_TEST(test_scheduleRejectsInvalidScheduleBeforeSearching);
    RUN_TEST(test_wakeDelayUsesDueUpdateBeforeAnyIdleCheck);
    RUN_TEST(test_wakeDelayUsesButtonOnlyOrConfiguredIdleTimerWithoutAnUpdate);
    RUN_TEST(test_clockRecoveryIsDueImmediatelyWithoutAComparableFailure);
    RUN_TEST(test_clockRecoveryKeepsTheSameDeadlineAfterAnEarlyWake);
    return UNITY_END();
}
