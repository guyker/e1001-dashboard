#pragma once

#include <cstddef>
#include <cstdint>

namespace core {

enum class HttpResult : std::uint8_t { ok, no_network, timeout, failed, too_large };

// Bounded HTTPS GET supplied by the host, so portable data sources can be tested on
// Windows with a mock. `get` must give up within `timeout_ms`, return `too_large` instead
// of truncating, and report `ok` only for a complete 200 response.
struct HttpTransport {
    void* context;
    std::uint32_t (*now_ms)(void* context);
    HttpResult (*get)(void* context, const char* url, unsigned timeout_ms, char* body,
                      std::size_t capacity, std::size_t& size);
};

}  // namespace core
