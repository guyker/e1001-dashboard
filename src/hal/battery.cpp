#include "hal/battery.hpp"

#include <Arduino.h>

namespace hal {
namespace {

constexpr int kSensePin = 1;
constexpr int kEnablePin = 21;
constexpr unsigned kSettleMs = 5;
constexpr unsigned kDividerRatio = 2;
constexpr unsigned kSamples = 5;
// Reject implausible readings, not low charge: these limits never control power.
constexpr unsigned kMinCellMv = 2500;
constexpr unsigned kMaxCellMv = 4500;

}  // namespace

std::optional<std::uint16_t> read_battery_millivolts() {
    pinMode(kEnablePin, OUTPUT);
    digitalWrite(kEnablePin, LOW);
    analogSetPinAttenuation(kSensePin, ADC_11db);
    digitalWrite(kEnablePin, HIGH);
    delay(kSettleMs);
    unsigned sum = 0;
    bool valid = true;
    for (unsigned i = 0; i < kSamples; ++i) {
        const auto pin_mv = analogReadMilliVolts(kSensePin);
        if (pin_mv < kMinCellMv / kDividerRatio || pin_mv > kMaxCellMv / kDividerRatio) {
            valid = false;
            break;
        }
        sum += pin_mv;
    }
    digitalWrite(kEnablePin, LOW);
    if (!valid) {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>((sum * kDividerRatio + kSamples / 2) / kSamples);
}

}  // namespace hal
