#pragma once

#include <cstdint>
#include <optional>

namespace hal {

struct WakeEvent {
    bool from_sleep;
    std::uint64_t buttons;
};

enum class SleepResult : std::uint8_t { interrupted, unavailable };

WakeEvent wake_event();
// Drops the RTC pin mux/hold before the awake button sampler uses normal GPIO.
bool restore_wake_button(int pin);
// Returns only if sleep was rejected. An empty interval arms button wake only.
SleepResult sleep_until_wake(std::uint64_t buttons, std::optional<std::uint32_t> seconds);

}  // namespace hal
