#include "core/dashboard.hpp"

namespace core {

const char* to_text(FetchStatus status) {
    switch (status) {
        case FetchStatus::ok: return "Up to date";
        case FetchStatus::no_network: return "No Wi-Fi connection";
        case FetchStatus::timeout: return "The data source timed out";
        case FetchStatus::http_error: return "The data source returned an error";
        case FetchStatus::parse_error: return "The data source sent unexpected data";
        case FetchStatus::bad_settings: return "The dashboard settings are invalid";
        case FetchStatus::no_time: return "The clock could not be set";
        case FetchStatus::sensor_error: return "The indoor sensor could not be read";
    }
    return "Unknown error";
}

}  // namespace core
