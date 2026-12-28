#include "hal/https.hpp"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <algorithm>
#include <climits>

namespace hal {
namespace {

using core::HttpResult;

struct Deadline {
    std::uint32_t start_ms;
    unsigned timeout_ms;

    unsigned remaining() const {
        const std::uint32_t elapsed = millis() - start_ms;
        return elapsed >= timeout_ms ? 0 : timeout_ms - elapsed;
    }
    HttpResult failure() const { return remaining() == 0 ? HttpResult::timeout : HttpResult::failed; }
};

// Streams the body with esp_http_client_read so the deadline and size cap are enforced
// here: perform()'s event callback cannot abort a slow or oversized response.
HttpResult read_response(esp_http_client_handle_t client, const Deadline& deadline, char* body,
                         std::size_t capacity, std::size_t& size) {
    if (esp_http_client_open(client, 0) != ESP_OK) {
        return deadline.failure();
    }
    if (deadline.remaining() == 0) {
        return HttpResult::timeout;
    }
    esp_http_client_set_timeout_ms(client, static_cast<int>(deadline.remaining()));
    const std::int64_t length = esp_http_client_fetch_headers(client);
    if (length < 0) {
        return deadline.failure();
    }
    if (esp_http_client_get_status_code(client) != 200) {
        return HttpResult::failed;
    }
    if (static_cast<std::uint64_t>(length) > capacity) {
        return HttpResult::too_large;
    }
    const bool unsized = length == 0 && !esp_http_client_is_chunked_response(client);
    std::size_t used = 0;
    while (!esp_http_client_is_complete_data_received(client)) {
        const unsigned left = deadline.remaining();
        if (left == 0) {
            return HttpResult::timeout;
        }
        esp_http_client_set_timeout_ms(client, static_cast<int>(left));
        char overflow;
        const bool full = used == capacity;
        const int want = full ? 1 : static_cast<int>(std::min<std::size_t>(capacity - used, INT_MAX));
        const int n = esp_http_client_read(client, full ? &overflow : body + used, want);
        if (n < 0) {
            return deadline.failure();
        }
        if (n == 0) {
            if (unsized) {
                break;  // the server closed the connection to end an unsized body
            }
            delay(1);
            continue;
        }
        if (full) {
            return HttpResult::too_large;
        }
        used += static_cast<std::size_t>(n);
    }
    size = used;
    return HttpResult::ok;
}

HttpResult https_get(void*, const char* url, unsigned timeout_ms, char* body,
                     std::size_t capacity, std::size_t& size) {
    if (WiFi.status() != WL_CONNECTED) {
        return HttpResult::no_network;
    }
    const Deadline deadline{millis(), timeout_ms};
    esp_http_client_config_t config{};
    config.url = url;
    config.timeout_ms = static_cast<int>(timeout_ms);
    config.disable_auto_redirect = true;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        return HttpResult::failed;
    }
    const HttpResult result = read_response(client, deadline, body, capacity, size);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return result;
}

}  // namespace

core::HttpTransport https_transport() {
    return {nullptr, [](void*) -> std::uint32_t { return millis(); }, https_get};
}

}  // namespace hal
