#pragma once

#include <cstddef>
#include <cstdint>

#include "core/registry.hpp"
#include "core/schedule.hpp"

namespace core {

constexpr std::size_t kMaxConfigBytes = 8192;
constexpr std::size_t kMaxConfigDocumentBytes = 24576;
constexpr std::size_t kMaxConfiguredDashboards = 4;
constexpr std::size_t kMaxDashboardSettingsJsonBytes = 512;

struct WifiConfig {
    bool present = false;
    char ssid[33]{};
    char password[64]{};
};

struct TimeConfig {
    bool present = false;
    char timezone[65]{};
    char ntp_server[129]{};
};

struct DisplayConfig {
    bool present = false;
    std::uint16_t full_refresh_every = 0;
};

struct PowerConfig {
    bool deep_sleep = false;
    std::uint16_t idle_check_minutes = 0;
};

enum class WritePolicy : std::uint8_t { always, interval, off };

struct PersistPolicyConfig {
    WritePolicy policy = WritePolicy::interval;
    std::uint16_t interval_minutes = 60;
};

enum class WriteFailurePolicy : std::uint8_t { warn_and_sleep, warn_and_stay_awake };

struct CacheConfig {
    PersistPolicyConfig dashboards{};
    PersistPolicyConfig selected_page{};
    WriteFailurePolicy write_failure = WriteFailurePolicy::warn_and_sleep;
};

struct ServerConfig {
    bool present = false;
    bool has_token = false;
    char base_url[193]{};
    char token[129]{};
    std::uint16_t timeout_seconds = 0;
};

struct DashboardConfig {
    char id[33]{};
    bool enabled = false;
    bool has_schedule = false;
    bool has_settings = false;
    bool has_source = false;
    char source[33]{};
    Schedule schedule{};
    Schedule display_schedule{};
    std::uint16_t stale_after_minutes = 0;
    // Compact JSON keeps settings for future direct and server sources without heap-owned
    // strings or a schema that would discard dashboard-specific values.
    char settings_json[kMaxDashboardSettingsJsonBytes]{};
};

struct DeviceConfig {
    WifiConfig wifi{};
    TimeConfig time{};
    bool has_default_schedule = false;
    Schedule default_schedule{};
    bool retry_failed_fetches = false;
    DisplayConfig display{};
    PowerConfig power{};
    CacheConfig cache{};
    ServerConfig server{};
    DashboardConfig dashboards[kMaxConfiguredDashboards]{};
    std::size_t dashboard_count = 0;
    std::size_t enabled_dashboard_count = 0;
    // Indices into dashboards, retaining the configured order of enabled dashboards.
    std::uint8_t enabled_dashboard_order[kMaxConfiguredDashboards]{};
};

struct ConfigError {
    char path[96]{};
    char reason[112]{};
};

// Parsing is transactional: out is changed only after the entire document is valid.
bool parse_config(const char* json, std::size_t json_size, DashboardList compiled_dashboards,
                  DeviceConfig& out, ConfigError& error);

const Schedule& effective_schedule(const DeviceConfig& config, const DashboardConfig& dashboard);

}  // namespace core
