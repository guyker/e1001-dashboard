#pragma once

#include <cstdint>

namespace core::sht4x {

struct Reading {
    std::int16_t temperature_c10;
    std::uint8_t humidity_pct;
};

// Decodes the six bytes returned by SHT4x's high-precision measurement command,
// validating both Sensirion CRC bytes. `out` is unchanged on failure.
bool decode_measurement(const std::uint8_t bytes[6], Reading& out);

}  // namespace core::sht4x
