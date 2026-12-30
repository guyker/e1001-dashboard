#include <unity.h>

#include <cstring>

#include "core/alerts.hpp"
#include "core/cache.hpp"

namespace {

using core::AlertKind;
using core::FetchStatus;
constexpr std::int64_t kNow = 1798364460;
constexpr std::int64_t kWeek = 7 * 24 * 60 * 60;

void duplicate_failure_does_not_reopen_acknowledged_alert_but_a_changed_reason_does() {
    core::AlertLog log;
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::update, "weather", FetchStatus::timeout, kNow));
    TEST_ASSERT_TRUE(core::acknowledge_alerts(log, kNow + 1));
    TEST_ASSERT_FALSE(core::raise_alert(log, AlertKind::update, "weather", FetchStatus::timeout,
                                       kNow + 2));
    TEST_ASSERT_EQUAL_UINT(0, core::unread_alert_count(log));
    TEST_ASSERT_TRUE(core::alert_active(log.entries[0]));
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::update, "weather", FetchStatus::no_network,
                                      kNow + 3));
    TEST_ASSERT_EQUAL_UINT(1, log.count);
    TEST_ASSERT_EQUAL_UINT(1, core::unread_alert_count(log));
    TEST_ASSERT_EQUAL_INT64(kNow, log.entries[0].first_seen);
}

void resolved_unread_expires_but_active_unread_does_not() {
    core::AlertLog log;
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::time, "", FetchStatus::no_time, kNow));
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::indoor, "", FetchStatus::sensor_error, kNow));
    TEST_ASSERT_TRUE(core::resolve_alert(log, AlertKind::time, "", kNow + 1));
    TEST_ASSERT_EQUAL_UINT(2, core::unread_alert_count(log));
    TEST_ASSERT_FALSE(core::expire_alerts(log, kNow + kWeek));
    TEST_ASSERT_TRUE(core::expire_alerts(log, kNow + kWeek + 1));
    TEST_ASSERT_EQUAL_UINT(1, log.count);
    TEST_ASSERT_EQUAL_INT(AlertKind::indoor, log.entries[0].kind);
    TEST_ASSERT_TRUE(core::alert_unread(log.entries[0]));
}

void an_expired_active_alert_stays_hidden_until_the_fault_clears() {
    core::AlertLog log;
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::time, "", FetchStatus::no_time, 0));
    TEST_ASSERT_TRUE(core::acknowledge_alerts(log, 0));
    TEST_ASSERT_FALSE(core::expire_alerts(log, 0));
    TEST_ASSERT_TRUE(core::expire_alerts(log, kNow));
    TEST_ASSERT_TRUE(core::alert_visible(log.entries[0]));
    TEST_ASSERT_EQUAL_INT64(0, log.entries[0].first_seen);
    TEST_ASSERT_TRUE(core::expire_alerts(log, kNow + kWeek));
    TEST_ASSERT_FALSE(core::alert_visible(log.entries[0]));
    TEST_ASSERT_FALSE(core::raise_alert(log, AlertKind::time, "", FetchStatus::no_time, kNow + kWeek));
    TEST_ASSERT_TRUE(core::resolve_alert(log, AlertKind::time, "", kNow + kWeek));
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::time, "", FetchStatus::no_time, kNow + kWeek));
    TEST_ASSERT_EQUAL_UINT(1, core::unread_alert_count(log));
}

void full_log_evicts_resolved_before_active_unread() {
    core::AlertLog log;
    for (const auto* id : {"a", "b", "c", "d", "e", "f", "g", "h"}) {
        TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::update, id, FetchStatus::timeout, kNow));
    }
    TEST_ASSERT_TRUE(core::resolve_alert(log, AlertKind::update, "c", kNow + 1));
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::storage, "", FetchStatus::ok, kNow + 2));
    TEST_ASSERT_EQUAL_UINT(core::kAlertCapacity, log.count);
    TEST_ASSERT_EQUAL_STRING("a", log.entries[0].dashboard_id);
    TEST_ASSERT_FALSE(core::resolve_alert(log, AlertKind::update, "c", kNow + 3));
}

void versioned_record_restores_state_and_rejects_unterminated_source() {
    core::AlertLog log;
    TEST_ASSERT_TRUE(core::raise_alert(log, AlertKind::update, "weather", FetchStatus::no_network,
                                      kNow));
    TEST_ASSERT_TRUE(core::acknowledge_alerts(log, kNow + 1));
    std::uint8_t record[core::kCacheHeaderBytes + sizeof log]{};
    std::size_t size = 0;
    TEST_ASSERT_TRUE(core::encode_cache_record(core::kAlertSchemaVersion, &log, sizeof log,
                                              {1, kNow + 1}, record, sizeof record, size));
    core::AlertLog restored{};
    core::CacheMetadata metadata{};
    TEST_ASSERT_TRUE(core::decode_cache_record(record, size, core::kAlertSchemaVersion, &restored,
                                              sizeof restored, metadata));
    TEST_ASSERT_TRUE(core::valid_alert_log(restored));
    TEST_ASSERT_EQUAL_STRING("weather", restored.entries[0].dashboard_id);
    TEST_ASSERT_TRUE(core::alert_active(restored.entries[0]));
    TEST_ASSERT_EQUAL_UINT(0, core::unread_alert_count(restored));
    TEST_ASSERT_TRUE(core::raise_alert(restored, AlertKind::update, "clock", FetchStatus::timeout,
                                      kNow + 2));
    auto& bad_source = restored.entries[1].dashboard_id;
    std::memset(bad_source, 'w', sizeof bad_source);
    TEST_ASSERT_FALSE(core::valid_alert_log(restored));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(duplicate_failure_does_not_reopen_acknowledged_alert_but_a_changed_reason_does);
    RUN_TEST(resolved_unread_expires_but_active_unread_does_not);
    RUN_TEST(an_expired_active_alert_stays_hidden_until_the_fault_clears);
    RUN_TEST(full_log_evicts_resolved_before_active_unread);
    RUN_TEST(versioned_record_restores_state_and_rejects_unterminated_source);
    return UNITY_END();
}
