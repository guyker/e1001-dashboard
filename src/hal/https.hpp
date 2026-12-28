#pragma once

#include "core/http.hpp"

namespace hal {

// esp_http_client with the certificate bundle. Requires connected Wi-Fi and a clock set to
// valid UTC for certificate validation.
core::HttpTransport https_transport();

}  // namespace hal