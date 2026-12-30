#pragma once

#include <cstdint>
#include <optional>

namespace hal {

std::optional<std::uint16_t> read_battery_millivolts();

}  // namespace hal
