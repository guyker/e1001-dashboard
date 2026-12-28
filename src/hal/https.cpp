#include "hal/https.hpp"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>

namespace hal {
namespace {

using core::HttpResult;

constexpr std::size_t kMaxBodyBytes = 8192;
constexpr std::size_t kMaxUrlBytes = 1600;
constexpr std::size_t kReadChunkBytes = 512;
constexpr unsigned kWorkerStackBytes = 8192;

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
    if (length == -ESP_ERR_HTTP_EAGAIN) {
        return HttpResult::timeout;
    }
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
        const int want = full ? 1 : static_cast<int>(std::min(capacity - used, kReadChunkBytes));
        const int n = esp_http_client_read(client, full ? &overflow : body + used, want);
        if (n == -ESP_ERR_HTTP_EAGAIN) {
            return HttpResult::timeout;
        }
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
    if (deadline.remaining() == 0) {
        return HttpResult::timeout;
    }
    size = used;
    return HttpResult::ok;
}

HttpResult request(const char* url, const Deadline& deadline, char* body, std::size_t capacity,
                   std::size_t& size) {
    const unsigned remaining = deadline.remaining();
    if (remaining == 0) {
        return HttpResult::timeout;
    }
    esp_http_client_config_t config{};
    config.url = url;
    config.timeout_ms = static_cast<int>(remaining);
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

// Only the worker touches the SDK client, and it never accesses the caller's buffers.
// A timed-out SDK call occupies this one slot until it returns and cleans up.
struct RequestSlot {
    char url[kMaxUrlBytes];
    char body[kMaxBodyBytes];
    Deadline deadline;
    std::size_t capacity;
    std::size_t size;
    HttpResult result;
};

RequestSlot slot;
StaticTask_t worker_storage;
StackType_t worker_stack[kWorkerStackBytes / sizeof(StackType_t)];
StaticSemaphore_t completion_storage;
SemaphoreHandle_t completion;
TaskHandle_t worker;
bool pending = false;

void https_worker(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        slot.result = request(slot.url, slot.deadline, slot.body, slot.capacity, slot.size);
        xSemaphoreGive(completion);
    }
}

HttpResult https_get(void*, const char* url, unsigned timeout_ms, char* body,
                     std::size_t capacity, std::size_t& size) {
    const Deadline deadline{millis(), timeout_ms};
    size = 0;
    if (WiFi.status() != WL_CONNECTED) {
        return HttpResult::no_network;
    }
    if (pending) {
        if (xSemaphoreTake(completion, 0) != pdTRUE) {
            return HttpResult::timeout;
        }
        pending = false;
    }
    const std::size_t length = std::strlen(url);
    if (length >= sizeof slot.url) {
        return HttpResult::failed;
    }
    if (worker == nullptr) {
        completion = xSemaphoreCreateBinaryStatic(&completion_storage);
        if (completion == nullptr) {
            return HttpResult::failed;
        }
        worker = xTaskCreateStatic(https_worker, "HTTPS", kWorkerStackBytes, nullptr,
                                   tskIDLE_PRIORITY + 1, worker_stack, &worker_storage);
        if (worker == nullptr) {
            return HttpResult::failed;
        }
    }
    std::memcpy(slot.url, url, length + 1);
    slot.capacity = std::min(capacity, sizeof slot.body);
    slot.size = 0;
    slot.deadline = deadline;
    pending = true;
    xTaskNotifyGive(worker);
    if (xSemaphoreTake(completion, pdMS_TO_TICKS(deadline.remaining())) != pdTRUE) {
        return HttpResult::timeout;
    }
    pending = false;
    if (deadline.remaining() == 0) {
        return HttpResult::timeout;
    }
    if (slot.result == HttpResult::ok) {
        std::memcpy(body, slot.body, slot.size);
        size = slot.size;
    }
    return slot.result;
}

}  // namespace

core::HttpTransport https_transport() {
    return {nullptr, [](void*) -> std::uint32_t { return millis(); }, https_get};
}

}  // namespace hal
