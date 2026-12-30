#include "hal/sleep.hpp"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace hal {
namespace {

void clear_wake_sources() {
    esp_sleep_disable_ext1_wakeup_io(0);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
}

}  // namespace

WakeEvent wake_event() {
    const auto cause = esp_sleep_get_wakeup_cause();
    return {cause == ESP_SLEEP_WAKEUP_EXT1 || cause == ESP_SLEEP_WAKEUP_TIMER,
            cause == ESP_SLEEP_WAKEUP_EXT1 ? esp_sleep_get_ext1_wakeup_status() : 0};
}

bool restore_wake_button(int pin) {
    const auto gpio = static_cast<gpio_num_t>(pin);
    const esp_err_t result = rtc_gpio_deinit(gpio);
    if (result != ESP_OK) {
        ESP_LOGE("E1001", "Cannot restore button GPIO %d: %s", pin, esp_err_to_name(result));
        return false;
    }
    pinMode(pin, INPUT_PULLUP);
    return true;
}

SleepResult sleep_until_wake(std::uint64_t buttons, std::optional<std::uint32_t> seconds) {
    esp_err_t result = ESP_OK;
    for (int pin = 0; pin < GPIO_NUM_MAX && result == ESP_OK; ++pin) {
        if ((buttons & (std::uint64_t{1} << pin)) != 0) {
            const auto gpio = static_cast<gpio_num_t>(pin);
            result = rtc_gpio_pullup_en(gpio);
            if (result == ESP_OK) {
                result = rtc_gpio_pulldown_dis(gpio);
            }
        }
    }
    if (result == ESP_OK) {
        result = esp_sleep_enable_ext1_wakeup_io(buttons, ESP_EXT1_WAKEUP_ANY_LOW);
    }
    if (result == ESP_OK && seconds.has_value()) {
        result = esp_sleep_enable_timer_wakeup(std::uint64_t{*seconds} * 1000000);
    }
    if (result != ESP_OK) {
        clear_wake_sources();
        ESP_LOGE("E1001", "Cannot arm deep sleep: %s", esp_err_to_name(result));
        return SleepResult::unavailable;
    }

    result = esp_deep_sleep_try_to_start();
    clear_wake_sources();
    bool pressed = false;
    bool restored = true;
    for (int pin = 0; pin < GPIO_NUM_MAX; ++pin) {
        if ((buttons & (std::uint64_t{1} << pin)) != 0) {
            restored = restore_wake_button(pin) && restored;
            pressed = digitalRead(pin) == LOW || pressed;
        }
    }
    if (result == ESP_ERR_SLEEP_REJECT && restored && pressed) {
        return SleepResult::interrupted;
    }
    ESP_LOGE("E1001", "Cannot enter deep sleep: %s", esp_err_to_name(result));
    return SleepResult::unavailable;
}

}  // namespace hal
