#include <unity.h>

#include <cstring>

#include "core/config.hpp"

constexpr char kValidConfig[] = R"json({
  "_comment": "template note",
  "wifi": { "ssid": "home", "password": "password123" },
  "time": { "tz": "UTC0", "ntp": "pool.ntp.org" },
  "schedule": [
    { "from": "00:00", "to": "06:00", "every": 0 },
    { "from": "09:00", "to": "20:00", "every": 15 }
  ],
  "display": { "full_refresh_every": 10 },
  "server": { "base_url": "https://dash.example.lan:8443/e1001", "token": "secret", "timeout_s": 10 },
  "dashboards": [
    {
      "id": "weather", "enabled": true,
      "schedule": [ { "from": "06:00", "to": "22:00", "every": 30 } ],
      "settings": {
        "source": "open-meteo",
        "query": { "calendar": "family", "_note": "also ignored recursively" },
        "lat": 32.08,
        "_note": "ignored"
      },
      "_settings_via_server": { "source": "server" }
    },
    { "id": "clock", "enabled": true }
  ]
})json";

bool parse(const char* json, core::DeviceConfig& out, core::ConfigError& error) {
    return core::parse_config(json, std::strlen(json), core::all_dashboards(), out, error);
}

void test_config_parsesTemplatePreservesSettingsAndConfiguredOrder() {
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(kValidConfig, config, error));
    TEST_ASSERT_EQUAL_STRING("", error.path);
    TEST_ASSERT_EQUAL_STRING("", error.reason);
    TEST_ASSERT_TRUE(config.wifi.present);
    TEST_ASSERT_EQUAL_STRING("home", config.wifi.ssid);
    TEST_ASSERT_TRUE(config.time.present);
    TEST_ASSERT_EQUAL_STRING("UTC0", config.time.timezone);
    TEST_ASSERT_TRUE(config.display.present);
    TEST_ASSERT_EQUAL_UINT16(10, config.display.full_refresh_every);
    TEST_ASSERT_FALSE(config.power.deep_sleep);
    TEST_ASSERT_EQUAL_UINT16(0, config.power.idle_check_minutes);
    TEST_ASSERT_EQUAL_INT(core::WritePolicy::interval, config.cache.dashboards.policy);
    TEST_ASSERT_EQUAL_UINT16(60, config.cache.dashboards.interval_minutes);
    TEST_ASSERT_EQUAL_INT(core::WritePolicy::interval, config.cache.selected_page.policy);
    TEST_ASSERT_EQUAL_UINT16(60, config.cache.selected_page.interval_minutes);
    TEST_ASSERT_EQUAL_INT(core::WriteFailurePolicy::warn_and_sleep, config.cache.write_failure);
    TEST_ASSERT_TRUE(config.server.present);
    TEST_ASSERT_EQUAL_STRING("https://dash.example.lan:8443/e1001", config.server.base_url);
    TEST_ASSERT_TRUE(config.has_default_schedule);
    TEST_ASSERT_FALSE(config.retry_failed_fetches);
    TEST_ASSERT_EQUAL_UINT(2, config.default_schedule.count);
    TEST_ASSERT_EQUAL_UINT(2, config.dashboard_count);
    TEST_ASSERT_EQUAL_UINT(2, config.enabled_dashboard_count);
    TEST_ASSERT_EQUAL_UINT(0, config.enabled_dashboard_order[0]);
    TEST_ASSERT_EQUAL_UINT(1, config.enabled_dashboard_order[1]);
    TEST_ASSERT_EQUAL_STRING("weather", config.dashboards[config.enabled_dashboard_order[0]].id);
    TEST_ASSERT_EQUAL_STRING("clock", config.dashboards[config.enabled_dashboard_order[1]].id);

    const core::DashboardConfig& weather = config.dashboards[0];
    TEST_ASSERT_TRUE(weather.has_schedule);
    TEST_ASSERT_TRUE(weather.has_settings);
    TEST_ASSERT_TRUE(weather.has_source);
    TEST_ASSERT_EQUAL_STRING("open-meteo", weather.source);
    TEST_ASSERT_EQUAL_UINT(1, weather.schedule.count);
    TEST_ASSERT_EQUAL_UINT16(30, weather.schedule.windows[0].every_minutes);
    TEST_ASSERT_EQUAL_STRING(
        "{\"source\":\"open-meteo\",\"query\":{\"calendar\":\"family\"},\"lat\":32.08}",
        weather.settings_json);
    TEST_ASSERT_EQUAL_UINT(1, core::effective_schedule(config, weather).count);
    TEST_ASSERT_EQUAL_UINT(2, core::effective_schedule(config, config.dashboards[1]).count);
    TEST_ASSERT_EQUAL_UINT(0, config.dashboards[1].display_schedule.count);
    TEST_ASSERT_EQUAL_UINT16(0, weather.stale_after_minutes);
}

void test_configParsesOptionalDisplayCadenceRetryAndAgeThreshold() {
    constexpr char json[] =
        R"({"retry_failed_fetches":true,"dashboards":[{"id":"clock","enabled":true,"display_schedule":[{"from":"06:00","to":"24:00","every_seconds":300}]},{"id":"weather","enabled":true,"stale_after_minutes":90}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_TRUE(config.retry_failed_fetches);
    TEST_ASSERT_EQUAL_UINT(1, config.dashboards[0].display_schedule.count);
    TEST_ASSERT_EQUAL_UINT16(5, config.dashboards[0].display_schedule.windows[0].every_minutes);
    TEST_ASSERT_EQUAL_UINT(0, core::effective_schedule(config, config.dashboards[0]).count);
    TEST_ASSERT_EQUAL_UINT16(90, config.dashboards[1].stale_after_minutes);
}

void test_configRejectsInvalidDisplayCadenceRetryAndAgeThreshold() {
    constexpr char display_on_weather[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"display_schedule":[]}]})";
    constexpr char display_seconds[] =
        R"({"dashboards":[{"id":"clock","enabled":true,"display_schedule":[{"from":"06:00","to":"24:00","every_seconds":90}]}]})";
    constexpr char retry_type[] =
        R"({"retry_failed_fetches":1,"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char negative_age[] =
        R"({"dashboards":[{"id":"clock","enabled":true,"stale_after_minutes":-1}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(display_on_weather, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].display_schedule", error.path);
    TEST_ASSERT_FALSE(parse(display_seconds, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].display_schedule[0].every_seconds", error.path);
    TEST_ASSERT_FALSE(parse(retry_type, config, error));
    TEST_ASSERT_EQUAL_STRING("$.retry_failed_fetches", error.path);
    TEST_ASSERT_FALSE(parse(negative_age, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].stale_after_minutes", error.path);
}

void test_configParsesPowerAndCachePolicies() {
    constexpr char json[] =
        R"({"power":{"deep_sleep":true,"idle_check_minutes":30},"cache":{"dashboards":{"policy":"always"},"selected_page":{"policy":"off"},"write_failure":"warn_and_stay_awake"},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_TRUE(config.power.deep_sleep);
    TEST_ASSERT_EQUAL_UINT16(30, config.power.idle_check_minutes);
    TEST_ASSERT_EQUAL_INT(core::WritePolicy::always, config.cache.dashboards.policy);
    TEST_ASSERT_EQUAL_INT(core::WritePolicy::off, config.cache.selected_page.policy);
    TEST_ASSERT_EQUAL_INT(core::WriteFailurePolicy::warn_and_stay_awake,
                          config.cache.write_failure);
}

void test_configRejectsInvalidPowerAndCachePolicies() {
    constexpr char deep_sleep_type[] =
        R"({"power":{"deep_sleep":"true"},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char idle_check_type[] =
        R"({"power":{"idle_check_minutes":-1},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char write_policy[] =
        R"({"cache":{"dashboards":{"policy":"sometimes","interval_minutes":60}},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char missing_interval[] =
        R"({"cache":{"dashboards":{"policy":"interval"}},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char failure_policy[] =
        R"({"cache":{"write_failure":"ignore"},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(deep_sleep_type, config, error));
    TEST_ASSERT_EQUAL_STRING("$.power.deep_sleep", error.path);
    TEST_ASSERT_FALSE(parse(idle_check_type, config, error));
    TEST_ASSERT_EQUAL_STRING("$.power.idle_check_minutes", error.path);
    TEST_ASSERT_FALSE(parse(write_policy, config, error));
    TEST_ASSERT_EQUAL_STRING("$.cache.dashboards.policy", error.path);
    TEST_ASSERT_FALSE(parse(missing_interval, config, error));
    TEST_ASSERT_EQUAL_STRING("$.cache.dashboards.interval_minutes", error.path);
    TEST_ASSERT_FALSE(parse(failure_policy, config, error));
    TEST_ASSERT_EQUAL_STRING("$.cache.write_failure", error.path);
}

void test_configKeepsEmptyDashboardScheduleAsAnExplicitOverride() {
    constexpr char json[] =
        R"({"schedule":[{"from":"08:00","to":"09:00","every":15}],"dashboards":[{"id":"weather","enabled":true,"schedule":[]}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_TRUE(config.dashboards[0].has_schedule);
    TEST_ASSERT_EQUAL_UINT(0, config.dashboards[0].schedule.count);
    TEST_ASSERT_EQUAL_UINT(0, core::effective_schedule(config, config.dashboards[0]).count);
}

void test_configFiltersDisabledDashboardsWithoutChangingConfiguredOrder() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"clock","enabled":false},{"id":"weather","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_EQUAL_UINT(2, config.dashboard_count);
    TEST_ASSERT_EQUAL_UINT(1, config.enabled_dashboard_count);
    TEST_ASSERT_EQUAL_UINT(1, config.enabled_dashboard_order[0]);
    TEST_ASSERT_EQUAL_STRING("weather", config.dashboards[config.enabled_dashboard_order[0]].id);
}

void test_configRejectsMalformedJsonWithoutChangingOutput() {
    constexpr char json[] = R"({"dashboards":[)";
    core::DeviceConfig config{};
    config.dashboard_count = 3;
    std::strcpy(config.dashboards[0].id, "sentinel");
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$", error.path);
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(error.reason));
    TEST_ASSERT_EQUAL_UINT(3, config.dashboard_count);
    TEST_ASSERT_EQUAL_STRING("sentinel", config.dashboards[0].id);
}

void test_configPreservesOutputWhenLateValidationFails() {
    constexpr char json[] =
        R"({"wifi":{"ssid":"replacement","password":""},"dashboards":[{"id":"clock","enabled":false}]})";
    core::DeviceConfig config{};
    config.dashboard_count = 3;
    std::strcpy(config.wifi.ssid, "sentinel");
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards", error.path);
    TEST_ASSERT_EQUAL_STRING("at least one dashboard must be enabled", error.reason);
    TEST_ASSERT_EQUAL_UINT(3, config.dashboard_count);
    TEST_ASSERT_EQUAL_STRING("sentinel", config.wifi.ssid);
}

void test_configAcceptsHttpServerSourceWithoutOptionalToken() {
    constexpr char json[] =
        R"({"wifi":{"ssid":"home","password":""},"server":{"base_url":"http://server.local:8080/api","timeout_s":30},"dashboards":[{"id":"weather","enabled":true,"settings":{"source":"server","path":"/weather"}}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("", config.wifi.password);
    TEST_ASSERT_TRUE(config.server.present);
    TEST_ASSERT_FALSE(config.server.has_token);
    TEST_ASSERT_EQUAL_STRING("http://server.local:8080/api", config.server.base_url);
    TEST_ASSERT_EQUAL_UINT16(30, config.server.timeout_seconds);
    TEST_ASSERT_TRUE(config.dashboards[0].has_source);
    TEST_ASSERT_EQUAL_STRING("server", config.dashboards[0].source);
    TEST_ASSERT_EQUAL_STRING(
        "{\"source\":\"server\",\"path\":\"/weather\"}", config.dashboards[0].settings_json);
}

void test_configRejectsNonObjectRootAndMissingDashboardList() {
    constexpr char non_object[] = R"([{"id":"clock","enabled":true}])";
    constexpr char missing_dashboards[] = R"({"wifi":{"ssid":"home","password":"password123"}})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(non_object, config, error));
    TEST_ASSERT_EQUAL_STRING("$", error.path);
    TEST_ASSERT_EQUAL_STRING("root must be an object", error.reason);
    TEST_ASSERT_FALSE(parse(missing_dashboards, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards", error.path);
    TEST_ASSERT_EQUAL_STRING("is required", error.reason);
}

void test_configRejectsInputLargerThanTheBound() {
    char oversized[core::kMaxConfigBytes + 1]{};
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(core::parse_config(oversized, sizeof(oversized), core::all_dashboards(), config,
                                         error));
    TEST_ASSERT_EQUAL_STRING("$", error.path);
    TEST_ASSERT_EQUAL_STRING("input size is outside the supported range", error.reason);
}

void test_configRejectsNullEmptyAndRegistrylessInputsWithExplicitErrors() {
    constexpr char json[] = R"({"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(core::parse_config(nullptr, sizeof(json) - 1, core::all_dashboards(), config,
                                         error));
    TEST_ASSERT_EQUAL_STRING("$", error.path);
    TEST_ASSERT_EQUAL_STRING("input is null", error.reason);
    TEST_ASSERT_FALSE(core::parse_config("", 0, core::all_dashboards(), config, error));
    TEST_ASSERT_EQUAL_STRING("input size is outside the supported range", error.reason);
    TEST_ASSERT_FALSE(core::parse_config(json, sizeof(json) - 1, {}, config, error));
    TEST_ASSERT_EQUAL_STRING("compiled dashboard registry is empty", error.reason);
}

void test_configRejectsJsonWhoseDocumentExceedsTheMemoryBudget() {
    char json[core::kMaxConfigBytes]{};
    constexpr char prefix[] = R"({"dashboards":[{"id":"clock","enabled":true}],"_padding":[)";
    std::size_t offset = 0;
    std::memcpy(json + offset, prefix, sizeof(prefix) - 1);
    offset += sizeof(prefix) - 1;
    for (std::size_t i = 0; i < 2200; ++i) {
        json[offset++] = '0';
        json[offset++] = ',';
    }
    json[offset - 1] = ']';
    json[offset++] = '}';
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(offset < sizeof(json));
    TEST_ASSERT_FALSE(core::parse_config(json, offset, core::all_dashboards(), config, error));
    TEST_ASSERT_EQUAL_STRING("$", error.path);
    TEST_ASSERT_EQUAL_STRING("JSON exceeds the bounded document memory", error.reason);
}

void test_configRejectsDashboardAndWindowCountsBeyondFixedCapacities() {
    constexpr char too_many_dashboards[] =
        R"({"dashboards":[{"id":"clock","enabled":true},{"id":"clock","enabled":true},{"id":"clock","enabled":true},{"id":"clock","enabled":true},{"id":"clock","enabled":true}]})";
    constexpr char too_many_windows[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0},{"from":"00:00","to":"01:00","every":0}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(too_many_dashboards, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards", error.path);
    TEST_ASSERT_EQUAL_STRING("contains more than the supported dashboard limit", error.reason);
    TEST_ASSERT_FALSE(parse(too_many_windows, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule", error.path);
    TEST_ASSERT_EQUAL_STRING("contains more than the supported window limit", error.reason);
}

void test_configAccepts24HourEndAndBothCadenceRangeEndpoints() {
    constexpr char json[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every":0},{"from":"23:00","to":"24:00","every":1440}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_EQUAL_UINT16(0, config.default_schedule.windows[0].every_minutes);
    TEST_ASSERT_EQUAL_UINT16(1440, config.default_schedule.windows[1].to_minute);
    TEST_ASSERT_EQUAL_UINT16(1440, config.default_schedule.windows[1].every_minutes);
}

void test_configRejectsInvalidWifiDisplayAndServerFields() {
    constexpr char invalid_wifi[] =
        R"({"wifi":{"ssid":12,"password":""},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char invalid_display[] =
        R"({"display":{"full_refresh_every":0},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char invalid_server[] =
        R"({"server":{"base_url":"ftp://example.invalid","timeout_s":10},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char missing_host[] =
        R"({"server":{"base_url":"https://","timeout_s":10},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(invalid_wifi, config, error));
    TEST_ASSERT_EQUAL_STRING("$.wifi.ssid", error.path);
    TEST_ASSERT_EQUAL_STRING("must be a string", error.reason);

    TEST_ASSERT_FALSE(parse(invalid_display, config, error));
    TEST_ASSERT_EQUAL_STRING("$.display.full_refresh_every", error.path);
    TEST_ASSERT_EQUAL_STRING("is outside the allowed range", error.reason);

    TEST_ASSERT_FALSE(parse(invalid_server, config, error));
    TEST_ASSERT_EQUAL_STRING("$.server.base_url", error.path);
    TEST_ASSERT_EQUAL_STRING("must include a host after http:// or https://", error.reason);
    TEST_ASSERT_FALSE(parse(missing_host, config, error));
    TEST_ASSERT_EQUAL_STRING("$.server.base_url", error.path);
    TEST_ASSERT_EQUAL_STRING("must include a host after http:// or https://", error.reason);
}

void test_configRejectsMissingTimeFieldsAndInvalidServerTimeout() {
    constexpr char missing_ntp[] =
        R"({"time":{"tz":"UTC0"},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char invalid_timeout[] =
        R"({"server":{"base_url":"https://server.example","timeout_s":0},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(missing_ntp, config, error));
    TEST_ASSERT_EQUAL_STRING("$.time.ntp", error.path);
    TEST_ASSERT_EQUAL_STRING("is required", error.reason);
    TEST_ASSERT_FALSE(parse(invalid_timeout, config, error));
    TEST_ASSERT_EQUAL_STRING("$.server.timeout_s", error.path);
    TEST_ASSERT_EQUAL_STRING("is outside the allowed range", error.reason);
}

void test_configRejectsUnknownDashboardEvenWhenDisabled() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"not-compiled","enabled":false}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].id", error.path);
    TEST_ASSERT_EQUAL_STRING("dashboard is not compiled into this firmware", error.reason);
}

void test_configRejectsMissingDashboardIdentityAndEnablement() {
    constexpr char missing_id[] = R"({"dashboards":[{"enabled":true}]})";
    constexpr char missing_enabled[] = R"({"dashboards":[{"id":"clock"}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(missing_id, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].id", error.path);
    TEST_ASSERT_EQUAL_STRING("is required", error.reason);
    TEST_ASSERT_FALSE(parse(missing_enabled, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].enabled", error.path);
    TEST_ASSERT_EQUAL_STRING("is required", error.reason);
}

void test_configRejectsOversizedDashboardIdsAndWifiStrings() {
    constexpr char long_id[] =
        R"({"dashboards":[{"id":"abcdefghijklmnopqrstuvwxyzABCDEFG","enabled":true}]})";
    constexpr char long_ssid[] =
        R"({"wifi":{"ssid":"abcdefghijklmnopqrstuvwxyzABCDEFG","password":""},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(long_id, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].id", error.path);
    TEST_ASSERT_EQUAL_STRING("is too long", error.reason);
    TEST_ASSERT_FALSE(parse(long_ssid, config, error));
    TEST_ASSERT_EQUAL_STRING("$.wifi.ssid", error.path);
    TEST_ASSERT_EQUAL_STRING("is too long", error.reason);
}

void test_configRejectsDuplicateDashboardIds() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"clock","enabled":true},{"id":"clock","enabled":false}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[1].id", error.path);
    TEST_ASSERT_EQUAL_STRING("dashboard id is duplicated", error.reason);
}

void test_configRejectsInvalidDashboardFieldTypes() {
    constexpr char json[] = R"({"dashboards":[{"id":"clock","enabled":"true"}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].enabled", error.path);
    TEST_ASSERT_EQUAL_STRING("must be a boolean", error.reason);
}

void test_configRejectsUnknownFieldsInsteadOfSilentlyIgnoringThem() {
    constexpr char json[] =
        R"({"wifi":{"ssid":"home","password":"","unexpected":1},"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.wifi", error.path);
    TEST_ASSERT_EQUAL_STRING("unknown field", error.reason);
}

void test_configRejectsScheduleWithInvalidWindowAndReportsItsPath() {
    constexpr char json[] =
        R"({"schedule":[{"from":"24:00","to":"06:00","every":15}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].from", error.path);
    TEST_ASSERT_EQUAL_STRING("must be a valid time from 00:00 through 23:59", error.reason);
}

void test_configRejectsInvalidScheduleTypesAndCadenceRanges() {
    constexpr char wrong_array_type[] =
        R"({"schedule":{},"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char negative_every[] =
        R"({"schedule":[{"from":"09:00","to":"10:00","every":-1}],"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char excessive_every[] =
        R"({"schedule":[{"from":"09:00","to":"10:00","every":1441}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(wrong_array_type, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule", error.path);
    TEST_ASSERT_EQUAL_STRING("must be an array", error.reason);
    TEST_ASSERT_FALSE(parse(negative_every, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every", error.path);
    TEST_ASSERT_EQUAL_STRING("must be an unsigned integer", error.reason);
    TEST_ASSERT_FALSE(parse(excessive_every, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every", error.path);
    TEST_ASSERT_EQUAL_STRING("must be between 0 and 1440", error.reason);
}

void test_configRejectsMalformedScheduleEntriesAndMissingCadence() {
    constexpr char non_object[] =
        R"({"schedule":["09:00"],"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char missing_every[] =
        R"({"schedule":[{"from":"09:00","to":"10:00"}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(non_object, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0]", error.path);
    TEST_ASSERT_EQUAL_STRING("must be an object", error.reason);
    TEST_ASSERT_FALSE(parse(missing_every, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every", error.path);
    TEST_ASSERT_EQUAL_STRING("is required", error.reason);
}

void test_configAcceptsSecondCadencesAndLegacyMinutes() {
    constexpr char json[] =
        R"({"schedule":[{"from":"00:00","to":"06:00","every_seconds":0},{"from":"06:00","to":"12:00","every_seconds":3600},{"from":"12:00","to":"18:00","every":15},{"from":"18:00","to":"00:00","every_seconds":86400}],"dashboards":[{"id":"weather","enabled":true,"schedule":[{"from":"00:00","to":"00:01","every_seconds":60}]}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_EQUAL_UINT16(0, config.default_schedule.windows[0].every_minutes);
    TEST_ASSERT_EQUAL_UINT16(60, config.default_schedule.windows[1].every_minutes);
    TEST_ASSERT_EQUAL_UINT16(15, config.default_schedule.windows[2].every_minutes);
    TEST_ASSERT_EQUAL_UINT16(1440, config.default_schedule.windows[3].every_minutes);
    TEST_ASSERT_EQUAL_UINT16(1, config.dashboards[0].schedule.windows[0].every_minutes);
}

void test_configRejectsInvalidOrAmbiguousSecondCadences() {
    constexpr char both[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every":1,"every_seconds":60}],"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char fractional_minute[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every_seconds":90}],"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char excessive[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every_seconds":86460}],"dashboards":[{"id":"clock","enabled":true}]})";
    constexpr char negative[] =
        R"({"schedule":[{"from":"00:00","to":"01:00","every_seconds":-60}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(both, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0]", error.path);
    TEST_ASSERT_FALSE(parse(fractional_minute, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every_seconds", error.path);
    TEST_ASSERT_FALSE(parse(excessive, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every_seconds", error.path);
    TEST_ASSERT_FALSE(parse(negative, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[0].every_seconds", error.path);
}

void test_configRejectsOverlappingDefaultAndDashboardWindows() {
    constexpr char json[] =
        R"({"schedule":[{"from":"22:00","to":"02:00","every":15},{"from":"01:00","to":"03:00","every":0}],"dashboards":[{"id":"clock","enabled":true}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.schedule[1]", error.path);
    TEST_ASSERT_EQUAL_STRING("window overlaps window 0", error.reason);
}

void test_configRejectsInvalidSettingsSourceAndRequiresServerConfig() {
    constexpr char wrong_type[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"settings":{"source":17}}]})";
    constexpr char missing_server[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"settings":{"source":"server"}}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(wrong_type, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings.source", error.path);
    TEST_ASSERT_EQUAL_STRING("must be a string", error.reason);

    TEST_ASSERT_FALSE(parse(missing_server, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings.source", error.path);
    TEST_ASSERT_EQUAL_STRING("requires a top-level server configuration", error.reason);
}

void test_configRejectsMalformedSourceTokens() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"settings":{"source":"open meteo"}}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings.source", error.path);
    TEST_ASSERT_EQUAL_STRING(
        "must be a source token using letters, digits, dot, underscore or hyphen", error.reason);
}

void test_configRequiresServerOnlyWhenAnEnabledDashboardUsesIt() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"clock","enabled":true},{"id":"weather","enabled":false,"settings":{"source":"server"}}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_TRUE(parse(json, config, error));
    TEST_ASSERT_FALSE(config.server.present);
    TEST_ASSERT_EQUAL_UINT(1, config.enabled_dashboard_count);
    TEST_ASSERT_EQUAL_STRING("clock", config.dashboards[config.enabled_dashboard_order[0]].id);
}

void test_configRejectsSettingsThatAreNotObjectsOrHaveEmptySource() {
    constexpr char wrong_shape[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"settings":[]}]})";
    constexpr char empty_source[] =
        R"({"dashboards":[{"id":"weather","enabled":true,"settings":{"source":""}}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(wrong_shape, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings", error.path);
    TEST_ASSERT_EQUAL_STRING("must be an object", error.reason);
    TEST_ASSERT_FALSE(parse(empty_source, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings.source", error.path);
    TEST_ASSERT_EQUAL_STRING("must not be empty", error.reason);
}

void test_configRejectsConfigurationWithoutEnabledDashboard() {
    constexpr char json[] =
        R"({"dashboards":[{"id":"clock","enabled":false},{"id":"weather","enabled":false}]})";
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(parse(json, config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards", error.path);
    TEST_ASSERT_EQUAL_STRING("at least one dashboard must be enabled", error.reason);
}

void test_configRejectsSettingsThatExceedFixedPreservationCapacity() {
    char json[core::kMaxConfigBytes]{};
    constexpr char prefix[] = R"({"dashboards":[{"id":"weather","enabled":true,"settings":{"blob":")";
    constexpr char suffix[] = R"("}}]})";
    std::size_t offset = 0;
    std::memcpy(json + offset, prefix, sizeof(prefix) - 1);
    offset += sizeof(prefix) - 1;
    for (std::size_t i = 0; i < core::kMaxDashboardSettingsJsonBytes; ++i) {
        json[offset++] = 'x';
    }
    std::memcpy(json + offset, suffix, sizeof(suffix));
    offset += sizeof(suffix) - 1;
    core::DeviceConfig config{};
    core::ConfigError error{};

    TEST_ASSERT_FALSE(core::parse_config(json, offset, core::all_dashboards(), config, error));
    TEST_ASSERT_EQUAL_STRING("$.dashboards[0].settings", error.path);
    TEST_ASSERT_EQUAL_STRING("serialized settings exceed the supported limit", error.reason);
}

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_config_parsesTemplatePreservesSettingsAndConfiguredOrder);
    RUN_TEST(test_configParsesOptionalDisplayCadenceRetryAndAgeThreshold);
    RUN_TEST(test_configRejectsInvalidDisplayCadenceRetryAndAgeThreshold);
    RUN_TEST(test_configParsesPowerAndCachePolicies);
    RUN_TEST(test_configRejectsInvalidPowerAndCachePolicies);
    RUN_TEST(test_configKeepsEmptyDashboardScheduleAsAnExplicitOverride);
    RUN_TEST(test_configFiltersDisabledDashboardsWithoutChangingConfiguredOrder);
    RUN_TEST(test_configRejectsMalformedJsonWithoutChangingOutput);
    RUN_TEST(test_configPreservesOutputWhenLateValidationFails);
    RUN_TEST(test_configAcceptsHttpServerSourceWithoutOptionalToken);
    RUN_TEST(test_configRejectsNonObjectRootAndMissingDashboardList);
    RUN_TEST(test_configRejectsInputLargerThanTheBound);
    RUN_TEST(test_configRejectsNullEmptyAndRegistrylessInputsWithExplicitErrors);
    RUN_TEST(test_configRejectsJsonWhoseDocumentExceedsTheMemoryBudget);
    RUN_TEST(test_configRejectsDashboardAndWindowCountsBeyondFixedCapacities);
    RUN_TEST(test_configAccepts24HourEndAndBothCadenceRangeEndpoints);
    RUN_TEST(test_configRejectsInvalidWifiDisplayAndServerFields);
    RUN_TEST(test_configRejectsMissingTimeFieldsAndInvalidServerTimeout);
    RUN_TEST(test_configRejectsUnknownDashboardEvenWhenDisabled);
    RUN_TEST(test_configRejectsMissingDashboardIdentityAndEnablement);
    RUN_TEST(test_configRejectsOversizedDashboardIdsAndWifiStrings);
    RUN_TEST(test_configRejectsDuplicateDashboardIds);
    RUN_TEST(test_configRejectsInvalidDashboardFieldTypes);
    RUN_TEST(test_configRejectsUnknownFieldsInsteadOfSilentlyIgnoringThem);
    RUN_TEST(test_configRejectsScheduleWithInvalidWindowAndReportsItsPath);
    RUN_TEST(test_configRejectsInvalidScheduleTypesAndCadenceRanges);
    RUN_TEST(test_configRejectsMalformedScheduleEntriesAndMissingCadence);
    RUN_TEST(test_configAcceptsSecondCadencesAndLegacyMinutes);
    RUN_TEST(test_configRejectsInvalidOrAmbiguousSecondCadences);
    RUN_TEST(test_configRejectsOverlappingDefaultAndDashboardWindows);
    RUN_TEST(test_configRejectsInvalidSettingsSourceAndRequiresServerConfig);
    RUN_TEST(test_configRejectsMalformedSourceTokens);
    RUN_TEST(test_configRequiresServerOnlyWhenAnEnabledDashboardUsesIt);
    RUN_TEST(test_configRejectsSettingsThatAreNotObjectsOrHaveEmptySource);
    RUN_TEST(test_configRejectsConfigurationWithoutEnabledDashboard);
    RUN_TEST(test_configRejectsSettingsThatExceedFixedPreservationCapacity);
    return UNITY_END();
}
