#include <unity.h>

#include "core/registry.hpp"
#include "core/sht4x.hpp"
#include "dashboards/clock/model.hpp"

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

void add_crc(std::uint8_t bytes[6]) {
    bytes[2] = crc8(bytes);
    bytes[5] = crc8(bytes + 3);
}

void decodes_sht4x_measurement_and_clamps_humidity() {
    std::uint8_t bytes[6] = {0x80, 0x00, 0, 0x80, 0x00, 0};
    add_crc(bytes);
    core::sht4x::Reading reading{};
    TEST_ASSERT_TRUE(core::sht4x::decode_measurement(bytes, reading));
    TEST_ASSERT_EQUAL_INT(425, reading.temperature_c10);
    TEST_ASSERT_EQUAL_UINT8(57, reading.humidity_pct);

    bytes[3] = 0xFF;
    bytes[4] = 0xFF;
    add_crc(bytes);
    TEST_ASSERT_TRUE(core::sht4x::decode_measurement(bytes, reading));
    TEST_ASSERT_EQUAL_UINT8(100, reading.humidity_pct);
}

void rejects_bad_crc_or_out_of_range_temperature_without_changing_output() {
    std::uint8_t bytes[6] = {0x80, 0x00, 0, 0x80, 0x00, 0};
    add_crc(bytes);
    core::sht4x::Reading reading{123, 45};
    bytes[2] ^= 0x01;
    TEST_ASSERT_FALSE(core::sht4x::decode_measurement(bytes, reading));
    TEST_ASSERT_EQUAL_INT(123, reading.temperature_c10);
    TEST_ASSERT_EQUAL_UINT8(45, reading.humidity_pct);

    bytes[0] = 0;
    bytes[1] = 0;
    add_crc(bytes);
    TEST_ASSERT_FALSE(core::sht4x::decode_measurement(bytes, reading));
    TEST_ASSERT_EQUAL_INT(123, reading.temperature_c10);
}

void applies_valid_reading_and_preserves_model_on_invalid_values() {
    dashboards::clock::Model model{};
    model.has_sensor = true;
    model.indoor_temp_c10 = 221;
    model.humidity_pct = 51;

    TEST_ASSERT_EQUAL_INT(
        core::FetchStatus::ok,
        dashboards::clock::update_sht4x(core::sht4x::Reading{237, 43}, model));
    TEST_ASSERT_TRUE(model.has_sensor);
    TEST_ASSERT_EQUAL_INT(237, model.indoor_temp_c10);
    TEST_ASSERT_EQUAL_UINT8(43, model.humidity_pct);

    const auto updated = model;
    TEST_ASSERT_EQUAL_INT(
        core::FetchStatus::sensor_error,
        dashboards::clock::update_sht4x(core::sht4x::Reading{237, 101}, model));
    TEST_ASSERT_EQUAL_INT(updated.indoor_temp_c10, model.indoor_temp_c10);
    TEST_ASSERT_EQUAL_UINT8(updated.humidity_pct, model.humidity_pct);
    TEST_ASSERT_EQUAL_INT(updated.has_sensor, model.has_sensor);
}

void constructs_clock_model_in_framework_storage_before_sensor_updates() {
    const auto* ops = core::find_dashboard("clock");
    TEST_ASSERT_NOT_NULL(ops);
    alignas(std::max_align_t) unsigned char storage[core::kMaxModelBytes];
    ops->init_model(storage);
    const auto* model = reinterpret_cast<const dashboards::clock::Model*>(storage);
    TEST_ASSERT_FALSE(model->has_sensor);
    TEST_ASSERT_EQUAL_INT(core::FetchStatus::ok, ops->update_sht4x({237, 43}, storage));
    TEST_ASSERT_TRUE(model->has_sensor);
    TEST_ASSERT_EQUAL_INT(237, model->indoor_temp_c10);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(decodes_sht4x_measurement_and_clamps_humidity);
    RUN_TEST(rejects_bad_crc_or_out_of_range_temperature_without_changing_output);
    RUN_TEST(applies_valid_reading_and_preserves_model_on_invalid_values);
    RUN_TEST(constructs_clock_model_in_framework_storage_before_sensor_updates);
    return UNITY_END();
}
