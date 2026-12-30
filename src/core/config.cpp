#include "core/config.hpp"

#include <ArduinoJson.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace core {
namespace {

constexpr std::size_t kMaxJsonAllocations = 128;
constexpr std::size_t kMaxJsonNesting = 12;

struct JsonAllocation {
    void* pointer = nullptr;
    std::size_t size = 0;
};

// ArduinoJson allocates from this bounded allocator only while boot configuration is parsed.
class BoundedJsonAllocator final : public ArduinoJson::Allocator {
 public:
    void* allocate(std::size_t size) override {
        return allocate_new(size);
    }

    void deallocate(void* pointer) override {
        const std::size_t index = find(pointer);
        if (index == kMaxJsonAllocations) {
            return;
        }
        std::free(allocations_[index].pointer);
        used_ -= allocations_[index].size;
        allocations_[index] = {};
    }

    void* reallocate(void* pointer, std::size_t new_size) override {
        if (pointer == nullptr) {
            return allocate_new(new_size);
        }
        if (new_size == 0) {
            deallocate(pointer);
            return nullptr;
        }

        const std::size_t index = find(pointer);
        if (index == kMaxJsonAllocations) {
            return nullptr;
        }
        const std::size_t old_size = allocations_[index].size;
        if (new_size > old_size && new_size - old_size > kMaxConfigDocumentBytes - used_) {
            return nullptr;
        }

        void* resized = std::realloc(pointer, new_size);
        if (resized == nullptr) {
            return nullptr;
        }
        used_ = used_ - old_size + new_size;
        allocations_[index] = {resized, new_size};
        return resized;
    }

 private:
    void* allocate_new(std::size_t size) {
        if (size == 0 || size > kMaxConfigDocumentBytes - used_) {
            return nullptr;
        }
        std::size_t index = 0;
        while (index < allocations_.size() && allocations_[index].pointer != nullptr) {
            ++index;
        }
        if (index == allocations_.size()) {
            return nullptr;
        }
        void* allocation = std::malloc(size);
        if (allocation == nullptr) {
            return nullptr;
        }
        allocations_[index] = {allocation, size};
        used_ += size;
        return allocation;
    }

    std::size_t find(void* pointer) const {
        for (std::size_t i = 0; i < allocations_.size(); ++i) {
            if (allocations_[i].pointer == pointer) {
                return i;
            }
        }
        return allocations_.size();
    }

    std::array<JsonAllocation, kMaxJsonAllocations> allocations_{};
    std::size_t used_ = 0;
};

bool fail(ConfigError& error, const char* path, const char* reason) {
    std::snprintf(error.path, sizeof(error.path), "%s", path);
    std::snprintf(error.reason, sizeof(error.reason), "%s", reason);
    return false;
}

void make_path(char (&path)[96], const char* parent, const char* field) {
    std::snprintf(path, sizeof(path), "%s.%s", parent, field);
}

bool starts_with_underscore(const char* text) {
    return text != nullptr && text[0] == '_';
}

bool contains(const char* const* names, std::size_t count, const char* name) {
    for (std::size_t i = 0; i < count; ++i) {
        if (std::strcmp(names[i], name) == 0) {
            return true;
        }
    }
    return false;
}

bool has_key(JsonObjectConst object, const char* key) {
    for (JsonPairConst pair : object) {
        if (std::strcmp(pair.key().c_str(), key) == 0) {
            return true;
        }
    }
    return false;
}

bool validate_keys(JsonObjectConst object, const char* path, const char* const* allowed,
                   std::size_t allowed_count, ConfigError& error) {
    for (JsonPairConst pair : object) {
        const char* key = pair.key().c_str();
        if (!starts_with_underscore(key) && !contains(allowed, allowed_count, key)) {
            // Diagnostics may be shown on the device or logged; keys are untrusted text.
            return fail(error, path, "unknown field");
        }
    }
    return true;
}

bool copy_string(JsonVariantConst value, char* destination, std::size_t capacity, const char* path,
                 bool allow_empty, ConfigError& error) {
    if (!value.is<const char*>()) {
        return fail(error, path, "must be a string");
    }
    const char* text = value.as<const char*>();
    const std::size_t length = std::strlen(text);
    if ((!allow_empty && length == 0) || length >= capacity) {
        return fail(error, path, !allow_empty && length == 0 ? "must not be empty" : "is too long");
    }
    std::memcpy(destination, text, length + 1);
    return true;
}

bool copy_required_string(JsonObjectConst object, const char* key, char* destination,
                          std::size_t capacity, const char* parent_path, bool allow_empty,
                          ConfigError& error) {
    char path[96]{};
    make_path(path, parent_path, key);
    if (!has_key(object, key)) {
        return fail(error, path, "is required");
    }
    return copy_string(object[key], destination, capacity, path, allow_empty, error);
}

bool read_u16(JsonObjectConst object, const char* key, std::uint32_t minimum, std::uint32_t maximum,
              std::uint16_t& out, const char* parent_path, ConfigError& error) {
    char path[96]{};
    make_path(path, parent_path, key);
    if (!has_key(object, key)) {
        return fail(error, path, "is required");
    }
    JsonVariantConst value = object[key];
    if (!value.is<std::uint32_t>()) {
        return fail(error, path, "must be an unsigned integer");
    }
    const std::uint32_t number = value.as<std::uint32_t>();
    if (number < minimum || number > maximum) {
        return fail(error, path, "is outside the allowed range");
    }
    out = static_cast<std::uint16_t>(number);
    return true;
}

bool is_comment_key(const char* key) {
    return starts_with_underscore(key);
}

bool valid_source_name(const char* source) {
    if (source == nullptr || source[0] == '\0') {
        return false;
    }
    for (const char* cursor = source; *cursor != '\0'; ++cursor) {
        const char ch = *cursor;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.')) {
            return false;
        }
    }
    return true;
}

bool valid_base_url(const char* url) {
    const char* authority = nullptr;
    if (std::strncmp(url, "https://", 8) == 0) {
        authority = url + 8;
    } else if (std::strncmp(url, "http://", 7) == 0) {
        authority = url + 7;
    } else {
        return false;
    }

    if (*authority == '\0' || *authority == '/' || *authority == '?' || *authority == '#') {
        return false;
    }
    for (const char* cursor = authority; *cursor != '\0' && *cursor != '/' && *cursor != '?' &&
                                            *cursor != '#';
         ++cursor) {
        if (*cursor <= ' ') {
            return false;
        }
    }
    return true;
}

void strip_comment_keys(JsonVariant value) {
    if (value.is<JsonObject>()) {
        JsonObject object = value.as<JsonObject>();
        for (;;) {
            bool removed = false;
            for (JsonPair pair : object) {
                const char* key = pair.key().c_str();
                if (is_comment_key(key)) {
                    object.remove(key);
                    removed = true;
                    break;
                }
                strip_comment_keys(pair.value());
            }
            if (!removed) {
                break;
            }
        }
    } else if (value.is<JsonArray>()) {
        for (JsonVariant item : value.as<JsonArray>()) {
            strip_comment_keys(item);
        }
    }
}

bool parse_schedule(JsonVariantConst value, const char* path, Schedule& out, ConfigError& error) {
    if (!value.is<JsonArrayConst>()) {
        return fail(error, path, "must be an array");
    }
    JsonArrayConst array = value.as<JsonArrayConst>();
    if (array.size() > kMaxScheduleWindows) {
        return fail(error, path, "contains more than the supported window limit");
    }

    Schedule parsed{};
    std::size_t index = 0;
    for (JsonVariantConst item : array) {
        char item_path[96]{};
        std::snprintf(item_path, sizeof(item_path), "%s[%u]", path, static_cast<unsigned>(index));
        if (!item.is<JsonObjectConst>()) {
            return fail(error, item_path, "must be an object");
        }
        JsonObjectConst object = item.as<JsonObjectConst>();
        constexpr const char* kFields[] = {"from", "to", "every", "every_seconds"};
        if (!validate_keys(object, item_path, kFields, 4, error)) {
            return false;
        }

        char from_path[96]{};
        make_path(from_path, item_path, "from");
        if (!has_key(object, "from")) {
            return fail(error, from_path, "is required");
        }
        const char* from_text = object["from"].as<const char*>();
        if (!object["from"].is<const char*>() ||
            !parse_time_of_day(from_text, false, parsed.windows[index].from_minute)) {
            return fail(error, from_path, "must be a valid time from 00:00 through 23:59");
        }

        char to_path[96]{};
        make_path(to_path, item_path, "to");
        if (!has_key(object, "to")) {
            return fail(error, to_path, "is required");
        }
        const char* to_text = object["to"].as<const char*>();
        if (!object["to"].is<const char*>() ||
            !parse_time_of_day(to_text, true, parsed.windows[index].to_minute)) {
            return fail(error, to_path, "must be a valid end time from 00:00 through 24:00");
        }

        const bool has_minutes = has_key(object, "every");
        const bool has_seconds = has_key(object, "every_seconds");
        if (has_minutes && has_seconds) {
            return fail(error, item_path, "use either every or every_seconds, not both");
        }
        char every_path[96]{};
        const char* every_key = has_seconds ? "every_seconds" : "every";
        make_path(every_path, item_path, every_key);
        if (!has_minutes && !has_seconds) {
            return fail(error, every_path, "is required");
        }
        JsonVariantConst every = object[every_key];
        if (!every.is<std::uint32_t>()) {
            return fail(error, every_path, "must be an unsigned integer");
        }
        const std::uint32_t cadence = every.as<std::uint32_t>();
        if (has_seconds && (cadence > 86400 || cadence % 60 != 0)) {
            return fail(error, every_path, "must be between 0 and 86400 and a multiple of 60");
        }
        if (!has_seconds && cadence > 1440) {
            return fail(error, every_path, "must be between 0 and 1440");
        }
        parsed.windows[index].every_minutes =
            static_cast<std::uint16_t>(has_seconds ? cadence / 60 : cadence);
        ++index;
    }
    parsed.count = index;

    ScheduleError schedule_error{};
    if (!validate_schedule(parsed, schedule_error)) {
        char failed_path[96]{};
        std::snprintf(failed_path, sizeof(failed_path), "%s[%u]", path,
                      static_cast<unsigned>(schedule_error.window_index));
        return fail(error, failed_path, schedule_error.reason);
    }
    out = parsed;
    return true;
}

bool parse_wifi(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"ssid", "password"};
    constexpr const char kPath[] = "$.wifi";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 2, error) ||
        !copy_required_string(object, "ssid", config.wifi.ssid, sizeof(config.wifi.ssid), kPath, false,
                              error) ||
        !copy_required_string(object, "password", config.wifi.password, sizeof(config.wifi.password),
                              kPath, true, error)) {
        return false;
    }
    config.wifi.present = true;
    return true;
}

bool parse_time(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"tz", "ntp"};
    constexpr const char kPath[] = "$.time";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 2, error) ||
        !copy_required_string(object, "tz", config.time.timezone, sizeof(config.time.timezone), kPath,
                              false, error) ||
        !copy_required_string(object, "ntp", config.time.ntp_server, sizeof(config.time.ntp_server),
                              kPath, false, error)) {
        return false;
    }
    config.time.present = true;
    return true;
}

bool parse_display(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"full_refresh_every"};
    constexpr const char kPath[] = "$.display";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 1, error) ||
        !read_u16(object, "full_refresh_every", 1, 65535, config.display.full_refresh_every, kPath,
                  error)) {
        return false;
    }
    config.display.present = true;
    return true;
}

bool parse_power(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"deep_sleep", "idle_check_minutes"};
    constexpr const char kPath[] = "$.power";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 2, error)) {
        return false;
    }
    if (has_key(object, "deep_sleep")) {
        if (!object["deep_sleep"].is<bool>()) {
            return fail(error, "$.power.deep_sleep", "must be a boolean");
        }
        config.power.deep_sleep = object["deep_sleep"].as<bool>();
    }
    if (has_key(object, "idle_check_minutes") &&
        !read_u16(object, "idle_check_minutes", 0, 65535, config.power.idle_check_minutes, kPath,
                  error)) {
        return false;
    }
    return true;
}

bool parse_persist_policy(JsonVariantConst value, PersistPolicyConfig& out, const char* path,
                          ConfigError& error) {
    constexpr const char* kFields[] = {"policy", "interval_minutes"};
    if (!value.is<JsonObjectConst>()) {
        return fail(error, path, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, path, kFields, 2, error)) {
        return false;
    }
    char policy_path[96]{};
    make_path(policy_path, path, "policy");
    if (!has_key(object, "policy")) {
        return fail(error, policy_path, "is required");
    }
    if (!object["policy"].is<const char*>()) {
        return fail(error, policy_path, "must be a string");
    }
    const char* policy = object["policy"].as<const char*>();
    if (std::strcmp(policy, "always") == 0) {
        out.policy = WritePolicy::always;
    } else if (std::strcmp(policy, "interval") == 0) {
        out.policy = WritePolicy::interval;
    } else if (std::strcmp(policy, "off") == 0) {
        out.policy = WritePolicy::off;
    } else {
        return fail(error, policy_path, "must be always, interval, or off");
    }
    if (out.policy == WritePolicy::interval) {
        if (!read_u16(object, "interval_minutes", 1, 65535, out.interval_minutes, path, error)) {
            return false;
        }
    } else if (has_key(object, "interval_minutes") &&
               !read_u16(object, "interval_minutes", 1, 65535, out.interval_minutes, path, error)) {
        return false;
    }
    return true;
}

bool parse_cache(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"dashboards", "selected_page", "write_failure"};
    constexpr const char kPath[] = "$.cache";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 3, error)) {
        return false;
    }
    if (has_key(object, "dashboards") &&
        !parse_persist_policy(object["dashboards"], config.cache.dashboards,
                              "$.cache.dashboards", error)) {
        return false;
    }
    if (has_key(object, "selected_page") &&
        !parse_persist_policy(object["selected_page"], config.cache.selected_page,
                              "$.cache.selected_page", error)) {
        return false;
    }
    if (has_key(object, "write_failure")) {
        if (!object["write_failure"].is<const char*>()) {
            return fail(error, "$.cache.write_failure", "must be a string");
        }
        const char* policy = object["write_failure"].as<const char*>();
        if (std::strcmp(policy, "warn_and_sleep") == 0) {
            config.cache.write_failure = WriteFailurePolicy::warn_and_sleep;
        } else if (std::strcmp(policy, "warn_and_stay_awake") == 0) {
            config.cache.write_failure = WriteFailurePolicy::warn_and_stay_awake;
        } else {
            return fail(error, "$.cache.write_failure",
                        "must be warn_and_sleep or warn_and_stay_awake");
        }
    }
    return true;
}

bool parse_server(JsonVariantConst value, DeviceConfig& config, ConfigError& error) {
    constexpr const char* kFields[] = {"base_url", "token", "timeout_s"};
    constexpr const char kPath[] = "$.server";
    if (!value.is<JsonObjectConst>()) {
        return fail(error, kPath, "must be an object");
    }
    JsonObjectConst object = value.as<JsonObjectConst>();
    if (!validate_keys(object, kPath, kFields, 3, error) ||
        !copy_required_string(object, "base_url", config.server.base_url,
                              sizeof(config.server.base_url), kPath, false, error)) {
        return false;
    }
    if (!valid_base_url(config.server.base_url)) {
        return fail(error, "$.server.base_url", "must include a host after http:// or https://");
    }
    if (has_key(object, "token")) {
        if (!copy_string(object["token"], config.server.token, sizeof(config.server.token),
                         "$.server.token", true, error)) {
            return false;
        }
        config.server.has_token = true;
    }
    if (!read_u16(object, "timeout_s", 1, 65535, config.server.timeout_seconds, kPath, error)) {
        return false;
    }
    config.server.present = true;
    return true;
}

const DashboardOps* find_compiled_dashboard(DashboardList compiled, const char* id) {
    if (id == nullptr || compiled.items == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < compiled.count; ++i) {
        const DashboardOps* ops = compiled.items[i];
        if (ops != nullptr && ops->info.id != nullptr && std::strcmp(ops->info.id, id) == 0) {
            return ops;
        }
    }
    return nullptr;
}

bool parse_dashboards(JsonVariant value, DashboardList compiled, DeviceConfig& config,
                      ConfigError& error) {
    constexpr const char kPath[] = "$.dashboards";
    if (!value.is<JsonArray>()) {
        return fail(error, kPath, "must be an array");
    }
    JsonArray array = value.as<JsonArray>();
    if (array.size() > kMaxConfiguredDashboards) {
        return fail(error, kPath, "contains more than the supported dashboard limit");
    }
    if (array.size() == 0) {
        return fail(error, kPath, "must contain at least one dashboard");
    }

    std::size_t index = 0;
    for (JsonVariant item : array) {
        char item_path[96]{};
        std::snprintf(item_path, sizeof(item_path), "$.dashboards[%u]", static_cast<unsigned>(index));
        if (!item.is<JsonObject>()) {
            return fail(error, item_path, "must be an object");
        }
        JsonObject object = item.as<JsonObject>();
        JsonObjectConst const_object = object;
        constexpr const char* kFields[] = {"id", "enabled", "schedule", "display_schedule",
                                           "stale_after_minutes", "settings"};
        if (!validate_keys(const_object, item_path, kFields, 6, error)) {
            return false;
        }

        DashboardConfig& dashboard = config.dashboards[index];
        char id_path[96]{};
        make_path(id_path, item_path, "id");
        if (!has_key(const_object, "id") ||
            !copy_string(const_object["id"], dashboard.id, sizeof(dashboard.id), id_path, false,
                         error)) {
            if (!has_key(const_object, "id")) {
                return fail(error, id_path, "is required");
            }
            return false;
        }
        if (find_compiled_dashboard(compiled, dashboard.id) == nullptr) {
            return fail(error, id_path, "dashboard is not compiled into this firmware");
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (std::strcmp(config.dashboards[previous].id, dashboard.id) == 0) {
                return fail(error, id_path, "dashboard id is duplicated");
            }
        }

        char enabled_path[96]{};
        make_path(enabled_path, item_path, "enabled");
        if (!has_key(const_object, "enabled")) {
            return fail(error, enabled_path, "is required");
        }
        if (!const_object["enabled"].is<bool>()) {
            return fail(error, enabled_path, "must be a boolean");
        }
        dashboard.enabled = const_object["enabled"].as<bool>();
        if (dashboard.enabled) {
            config.enabled_dashboard_order[config.enabled_dashboard_count++] =
                static_cast<std::uint8_t>(index);
        }

        if (has_key(const_object, "schedule")) {
            char schedule_path[96]{};
            make_path(schedule_path, item_path, "schedule");
            if (!parse_schedule(const_object["schedule"], schedule_path, dashboard.schedule, error)) {
                return false;
            }
            dashboard.has_schedule = true;
        }
        if (has_key(const_object, "display_schedule")) {
            char path[96]{};
            make_path(path, item_path, "display_schedule");
            if (std::strcmp(dashboard.id, "clock") != 0) {
                return fail(error, path, "is supported only by the Clock dashboard");
            }
            if (!parse_schedule(const_object["display_schedule"], path, dashboard.display_schedule,
                                error)) {
                return false;
            }
        }
        if (has_key(const_object, "stale_after_minutes") &&
            !read_u16(const_object, "stale_after_minutes", 0, 65535, dashboard.stale_after_minutes,
                      item_path, error)) {
            return false;
        }

        if (has_key(const_object, "settings")) {
            char settings_path[96]{};
            make_path(settings_path, item_path, "settings");
            if (!object["settings"].is<JsonObjectConst>()) {
                return fail(error, settings_path, "must be an object");
            }
            JsonVariant mutable_settings = object["settings"];
            strip_comment_keys(mutable_settings);
            JsonObjectConst settings = mutable_settings.as<JsonObjectConst>();
            if (has_key(settings, "source")) {
                char source_path[96]{};
                make_path(source_path, settings_path, "source");
                if (!copy_string(settings["source"], dashboard.source, sizeof(dashboard.source),
                                 source_path, false, error)) {
                    return false;
                }
                if (!valid_source_name(dashboard.source)) {
                    return fail(error, source_path, "must be a source token using letters, digits, dot, underscore or hyphen");
                }
                dashboard.has_source = true;
            }
            const std::size_t required_size = measureJson(settings);
            if (required_size >= sizeof(dashboard.settings_json)) {
                return fail(error, settings_path, "serialized settings exceed the supported limit");
            }
            const std::size_t serialized_size =
                serializeJson(settings, dashboard.settings_json, sizeof(dashboard.settings_json));
            if (serialized_size != required_size) {
                return fail(error, settings_path, "serialized settings exceed the supported limit");
            }
            dashboard.has_settings = true;
        }
        ++index;
    }

    config.dashboard_count = index;
    if (config.enabled_dashboard_count == 0) {
        return fail(error, kPath, "at least one dashboard must be enabled");
    }
    return true;
}

}  // namespace

bool parse_config(const char* json, std::size_t json_size, DashboardList compiled_dashboards,
                  DeviceConfig& out, ConfigError& error) {
    error = {};
    if (json == nullptr) {
        return fail(error, "$", "input is null");
    }
    if (json_size == 0 || json_size > kMaxConfigBytes) {
        return fail(error, "$", "input size is outside the supported range");
    }
    if (compiled_dashboards.items == nullptr || compiled_dashboards.count == 0) {
        return fail(error, "$", "compiled dashboard registry is empty");
    }

    BoundedJsonAllocator allocator;
    JsonDocument document(&allocator);
    const DeserializationError parse_error =
        deserializeJson(document, json, json_size, DeserializationOption::NestingLimit(kMaxJsonNesting));
    if (parse_error) {
        return fail(error, "$", parse_error == DeserializationError::NoMemory
                                    ? "JSON exceeds the bounded document memory"
                                    : "invalid JSON syntax");
    }
    if (document.overflowed()) {
        return fail(error, "$", "JSON exceeds the bounded document memory");
    }
    if (!document.is<JsonObjectConst>()) {
        return fail(error, "$", "root must be an object");
    }

    constexpr const char* kFields[] = {"wifi", "time", "schedule", "retry_failed_fetches",
                                        "display", "power", "cache", "server", "dashboards"};
    JsonObjectConst root = document.as<JsonObjectConst>();
    if (!validate_keys(root, "$", kFields, 9, error)) {
        return false;
    }

    DeviceConfig parsed{};
    if (has_key(root, "wifi") && !parse_wifi(root["wifi"], parsed, error)) {
        return false;
    }
    if (has_key(root, "time") && !parse_time(root["time"], parsed, error)) {
        return false;
    }
    if (has_key(root, "schedule")) {
        if (!parse_schedule(root["schedule"], "$.schedule", parsed.default_schedule, error)) {
            return false;
        }
        parsed.has_default_schedule = true;
    }
    if (has_key(root, "retry_failed_fetches")) {
        if (!root["retry_failed_fetches"].is<bool>()) {
            return fail(error, "$.retry_failed_fetches", "must be a boolean");
        }
        parsed.retry_failed_fetches = root["retry_failed_fetches"].as<bool>();
    }
    if (has_key(root, "display") && !parse_display(root["display"], parsed, error)) {
        return false;
    }
    if (has_key(root, "power") && !parse_power(root["power"], parsed, error)) {
        return false;
    }
    if (has_key(root, "cache") && !parse_cache(root["cache"], parsed, error)) {
        return false;
    }
    if (has_key(root, "server") && !parse_server(root["server"], parsed, error)) {
        return false;
    }
    if (!has_key(root, "dashboards")) {
        return fail(error, "$.dashboards", "is required");
    }
    if (!parse_dashboards(document["dashboards"], compiled_dashboards, parsed, error)) {
        return false;
    }
    for (std::size_t i = 0; i < parsed.dashboard_count; ++i) {
        const DashboardConfig& dashboard = parsed.dashboards[i];
        if (dashboard.enabled && dashboard.has_source && std::strcmp(dashboard.source, "server") == 0 &&
            !parsed.server.present) {
            char path[96]{};
            std::snprintf(path, sizeof(path), "$.dashboards[%u].settings.source",
                          static_cast<unsigned>(i));
            return fail(error, path, "requires a top-level server configuration");
        }
    }

    out = parsed;
    return true;
}

const Schedule& effective_schedule(const DeviceConfig& config, const DashboardConfig& dashboard) {
    return dashboard.has_schedule ? dashboard.schedule : config.default_schedule;
}

}  // namespace core
