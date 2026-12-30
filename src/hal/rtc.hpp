#pragma once

#include <cstdint>

namespace hal {

bool restore_time_from_rtc();
bool write_rtc_time(std::int64_t epoch_seconds);

}  // namespace hal
