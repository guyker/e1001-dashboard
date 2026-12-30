#include "hal/network.hpp"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_attr.h>
#include <esp_sntp.h>

#include <atomic>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>

namespace hal {
namespace {

constexpr std::int64_t kPlausibleEpoch = 1735689600;  // 2025-01-01T00:00:00Z
constexpr char kDefaultZone[] = "UTC0";
constexpr char kDefaultNtp[] = "pool.ntp.org";
constexpr std::uint32_t kPollMs = 100;
constexpr std::int64_t kSecondsPerDay = 24 * 60 * 60;

RTC_DATA_ATTR std::int64_t last_ntp_sync_epoch = 0;
std::atomic<bool> ntp_sync_received{false};

void on_time_sync(struct timeval*) {
    ntp_sync_received.store(true, std::memory_order_relaxed);
}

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

void configure_timezone(const core::TimeConfig& time) {
    setenv("TZ", time.present ? time.timezone : kDefaultZone, 1);
    tzset();
}

bool sync_time(const core::TimeConfig& time, unsigned timeout_ms, bool& synchronized_now) {
    synchronized_now = false;
    configure_timezone(time);
    const std::int64_t now = now_epoch();
    if (clock_valid() && last_ntp_sync_epoch > 0 && now >= last_ntp_sync_epoch &&
        now - last_ntp_sync_epoch < kSecondsPerDay) {
        return true;
    }

    ntp_sync_received.store(false, std::memory_order_relaxed);
    esp_sntp_set_time_sync_notification_cb(on_time_sync);
    configTzTime(time.present ? time.timezone : kDefaultZone,
                 time.present ? time.ntp_server : kDefaultNtp);
    const std::uint32_t started = millis();
    while (!ntp_sync_received.load(std::memory_order_relaxed) && millis() - started < timeout_ms) {
        delay(kPollMs);
    }
    esp_sntp_stop();
    synchronized_now = ntp_sync_received.load(std::memory_order_relaxed) && clock_valid();
    if (synchronized_now) {
        last_ntp_sync_epoch = now_epoch();
    } else {
        ESP_LOGW("E1001", "No usable SNTP response; retaining system time if valid");
    }
    return clock_valid();
}

bool clock_valid() {
    return valid_epoch(now_epoch());
}

bool valid_epoch(std::int64_t epoch) {
    return epoch >= kPlausibleEpoch;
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
