#include "hal/weather_https.hpp"

#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <cstring>

namespace hal {
namespace {

using dashboards::weather::WeatherStatus;

struct Download {
    char* body;
    std::size_t capacity;
    std::size_t size = 0;
    std::uint32_t start_ms;
    unsigned timeout_ms;
    WeatherStatus failure = WeatherStatus::ok;
};

esp_err_t on_http_event(esp_http_client_event_t* event) {
    auto& download = *static_cast<Download*>(event->user_data);
    if (download.failure != WeatherStatus::ok) {
        return ESP_FAIL;
    }
    const auto elapsed = millis() - download.start_ms;
    if (elapsed >= download.timeout_ms) {
        download.failure = WeatherStatus::timeout;
        return ESP_FAIL;
    }
    esp_http_client_set_timeout_ms(event->client, download.timeout_ms - elapsed);
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        const auto bytes = static_cast<std::size_t>(event->data_len);
        if (bytes > download.capacity - download.size) {
            download.failure = WeatherStatus::response_too_large;
            return ESP_FAIL;
        }
        std::memcpy(download.body + download.size, event->data, bytes);
        download.size += bytes;
    }
    return ESP_OK;
}

WeatherStatus https_get(void*, const char* url, unsigned timeout_ms, char* body,
                        std::size_t capacity, std::size_t& size) {
    if (WiFi.status() != WL_CONNECTED) {
        return WeatherStatus::no_network;
    }
    Download download{body, capacity, 0, millis(), timeout_ms};
    esp_http_client_config_t config{};
    config.url = url;
    config.timeout_ms = static_cast<int>(timeout_ms);
    config.disable_auto_redirect = true;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.user_data = &download;
    config.event_handler = on_http_event;
    auto client = esp_http_client_init(&config);
    if (client == nullptr) {
        return WeatherStatus::http_error;
    }
    const auto result = esp_http_client_perform(client);
    const bool complete = esp_http_client_is_complete_data_received(client);
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (millis() - download.start_ms >= timeout_ms || result == ESP_ERR_HTTP_CONNECTING ||
        result == ESP_ERR_HTTP_EAGAIN) {
        return WeatherStatus::timeout;
    }
    if (download.failure != WeatherStatus::ok) {
        return download.failure;
    }
    if (result != ESP_OK || status != 200 || !complete) {
        return WeatherStatus::http_error;
    }
    size = download.size;
    return WeatherStatus::ok;
}

}  // namespace

dashboards::weather::WeatherTransport weather_https_transport() {
    return {nullptr, [](void*) -> std::uint32_t { return millis(); }, https_get};
}

}  // namespace hal
