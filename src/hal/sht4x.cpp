#include "hal/sht4x.hpp"

#include <Arduino.h>
#include <Wire.h>

#include <cstddef>

namespace hal {
namespace {

constexpr int kSdaPin = 19;
constexpr int kSclPin = 20;
constexpr std::uint8_t kAddress = 0x44;
constexpr std::uint8_t kHighPrecisionMeasure = 0xFD;
constexpr std::uint16_t kBusTimeoutMs = 100;
constexpr std::uint32_t kI2cFrequencyHz = 100000;
constexpr unsigned kMeasurementWaitMs = 10;
constexpr std::size_t kResponseBytes = 6;

bool bus_started = false;

bool start_bus() {
    if (bus_started) {
        return true;
    }
    if (!Wire.begin(kSdaPin, kSclPin, kI2cFrequencyHz)) {
        return false;
    }
    Wire.setTimeOut(kBusTimeoutMs);
    bus_started = true;
    return true;
}

}  // namespace

bool read_sht4x(core::sht4x::Reading& out) {
    if (!start_bus()) {
        return false;
    }
    Wire.beginTransmission(kAddress);
    if (Wire.write(kHighPrecisionMeasure) != 1 || Wire.endTransmission() != 0) {
        return false;
    }

    delay(kMeasurementWaitMs);
    if (Wire.requestFrom(kAddress, static_cast<std::uint8_t>(kResponseBytes)) != kResponseBytes) {
        while (Wire.available()) {
            Wire.read();
        }
        return false;
    }
    std::uint8_t bytes[kResponseBytes];
    for (std::size_t i = 0; i < kResponseBytes; ++i) {
        const int value = Wire.read();
        if (value < 0) {
            return false;
        }
        bytes[i] = static_cast<std::uint8_t>(value);
    }
    return core::sht4x::decode_measurement(bytes, out);
}

}  // namespace hal
