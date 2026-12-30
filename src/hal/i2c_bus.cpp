#include "hal/i2c_bus.hpp"

#include <Arduino.h>
#include <Wire.h>

#include <cstdint>

namespace hal {
namespace {

constexpr int kSdaPin = 19;
constexpr int kSclPin = 20;
constexpr std::uint16_t kBusTimeoutMs = 100;
constexpr std::uint32_t kI2cFrequencyHz = 100000;

bool bus_started = false;

}  // namespace

bool start_i2c_bus() {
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

}  // namespace hal
