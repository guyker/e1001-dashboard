#pragma once

#include "core/sht4x.hpp"

namespace hal {

// Reads one high-precision SHT4x measurement over the board's shared I2C bus.
// Returns false for bus, short-read, or CRC failures; `out` is unchanged.
bool read_sht4x(core::sht4x::Reading& out);

}  // namespace hal
