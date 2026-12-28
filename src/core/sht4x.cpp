#include "core/sht4x.hpp"

#include <algorithm>
#include <cmath>

namespace core::sht4x {
namespace {

std::uint8_t crc8(const std::uint8_t* bytes) {
    std::uint8_t crc = 0xFF;
    for (int i = 0; i < 2; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) != 0 ? static_cast<std::uint8_t>((crc << 1) ^ 0x31)
                                    : static_cast<std::uint8_t>(crc << 1);
        }
    }
    return crc;
}

}  // namespace

bool decode_measurement(const std::uint8_t bytes[6], Reading& out) {
    if (bytes == nullptr || crc8(bytes) != bytes[2] || crc8(bytes + 3) != bytes[5]) {
        return false;
    }
    const std::uint16_t raw_temperature =
        static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes[0]) << 8) | bytes[1]);
    const std::uint16_t raw_humidity =
        static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes[3]) << 8) | bytes[4]);
    const long temperature_c10 =
        std::lround(-450.0 + 1750.0 * raw_temperature / 65535.0);
    if (temperature_c10 < -400 || temperature_c10 > 1250) {
        return false;
    }
    const long humidity = std::lround(-6.0 + 125.0 * raw_humidity / 65535.0);
    const Reading reading{static_cast<std::int16_t>(temperature_c10),
                          static_cast<std::uint8_t>(std::clamp(humidity, 0L, 100L))};
    out = reading;
    return true;
}

}  // namespace core::sht4x
