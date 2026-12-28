#include "hal/network.hpp"

#include <Arduino.h>
#include <WiFi.h>

#include <ctime>

namespace hal {
namespace {

constexpr std::int64_t kPlausibleEpoch = 1735689600;  // 2025-01-01T00:00:00Z
constexpr char kDefaultZone[] = "UTC0";
constexpr char kDefaultNtp[] = "pool.ntp.org";
constexpr std::uint32_t kPollMs = 100;

}  // namespace

bool wifi_connect(const core::WifiConfig& wifi, unsigned timeout_ms) {
    if (!wifi.present) {
        return false;
    }
    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }
    WiFi.mode(WIFI_STA);
    WiFi.begin(wifi.ssid, wifi.password);
    const std::uint32_t started = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - started >= timeout_ms) {
            wifi_off();
            return false;
        }
        delay(kPollMs);
    }
    return true;
}

void wifi_off() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

bool sync_time(const core::TimeConfig& time, unsigned timeout_ms) {
    const bool configured = time.present;
    configTzTime(configured ? time.timezone : kDefaultZone,
                 configured ? time.ntp_server : kDefaultNtp);
    const std::uint32_t started = millis();
    while (!clock_valid()) {
        if (millis() - started >= timeout_ms) {
            return false;
        }
        delay(kPollMs);
    }
    return true;
}

bool clock_valid() {
    return now_epoch() >= kPlausibleEpoch;
}

std::int64_t now_epoch() {
    return static_cast<std::int64_t>(std::time(nullptr));
}

ui::LocalTime local_time(std::int64_t epoch) {
    const std::time_t t = static_cast<std::time_t>(epoch);
    std::tm local{};
    localtime_r(&t, &local);
    return ui::LocalTime{static_cast<std::int16_t>(local.tm_year + 1900),
                         static_cast<std::uint8_t>(local.tm_mon + 1),
                         static_cast<std::uint8_t>(local.tm_mday),
                         static_cast<std::uint8_t>(local.tm_wday),
                         static_cast<std::uint8_t>(local.tm_hour),
                         static_cast<std::uint8_t>(local.tm_min)};
}

bool to_local(void*, std::int64_t epoch, core::LocalDateTime& out) {
    const std::time_t t = static_cast<std::time_t>(epoch);
    std::tm local{};
    if (localtime_r(&t, &local) == nullptr) {
        return false;
    }
    out = core::LocalDateTime{static_cast<std::int16_t>(local.tm_year + 1900),
                              static_cast<std::uint8_t>(local.tm_mon + 1),
                              static_cast<std::uint8_t>(local.tm_mday),
                              static_cast<std::uint8_t>(local.tm_hour),
                              static_cast<std::uint8_t>(local.tm_min)};
    return true;
}

}  // namespace hal
