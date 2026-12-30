#include <unity.h>

#include "core/cache.hpp"

namespace {

struct TestModel {
    std::int16_t temperature;
    std::uint8_t humidity;
};

void cache_write_policies_respect_the_interval() {
    core::PersistPolicyConfig policy{};
    TEST_ASSERT_TRUE(core::cache_write_due(policy, 0, 1000));
    TEST_ASSERT_FALSE(core::cache_write_due(policy, 0, 0));
    TEST_ASSERT_FALSE(core::cache_write_due(policy, 1000, 4599));
    TEST_ASSERT_TRUE(core::cache_write_due(policy, 1000, 4600));

    policy.policy = core::WritePolicy::always;
    TEST_ASSERT_TRUE(core::cache_write_due(policy, 1000, 1001));
    policy.policy = core::WritePolicy::off;
    TEST_ASSERT_FALSE(core::cache_write_due(policy, 0, 1000));
}

void cache_record_round_trips_model_and_metadata() {
    const TestModel source{237, 43};
    std::uint8_t bytes[core::kCacheHeaderBytes + sizeof(TestModel)]{};
    std::size_t size = 0;
    const core::CacheMetadata expected{12, 1798473600};
    TEST_ASSERT_TRUE(core::encode_cache_record(2, &source, sizeof(source), expected, bytes,
                                               sizeof(bytes), size));
    TEST_ASSERT_EQUAL_UINT(sizeof(bytes), size);

    TestModel restored{};
    core::CacheMetadata actual{};
    TEST_ASSERT_TRUE(core::decode_cache_record(bytes, size, 2, &restored, sizeof(restored), actual));
    TEST_ASSERT_EQUAL_INT(source.temperature, restored.temperature);
    TEST_ASSERT_EQUAL_UINT8(source.humidity, restored.humidity);
    TEST_ASSERT_EQUAL_UINT32(expected.sequence, actual.sequence);
    TEST_ASSERT_EQUAL_INT64(expected.fetched_at, actual.fetched_at);
}

void cache_record_rejects_corruption_schema_and_size_without_mutation() {
    const TestModel source{237, 43};
    std::uint8_t bytes[core::kCacheHeaderBytes + sizeof(TestModel)]{};
    std::size_t size = 0;
    TEST_ASSERT_TRUE(core::encode_cache_record(2, &source, sizeof(source),
                                               core::CacheMetadata{1, 100}, bytes, sizeof(bytes),
                                               size));
    TestModel restored{1, 2};
    core::CacheMetadata metadata{3, 4};

    TEST_ASSERT_FALSE(core::decode_cache_record(bytes, size, 3, &restored, sizeof(restored), metadata));
    TEST_ASSERT_FALSE(
        core::decode_cache_record(bytes, size, 2, &restored, sizeof(restored) - 1, metadata));
    bytes[size - 1] ^= 0x01;
    TEST_ASSERT_FALSE(core::decode_cache_record(bytes, size, 2, &restored, sizeof(restored), metadata));
    TEST_ASSERT_EQUAL_INT(1, restored.temperature);
    TEST_ASSERT_EQUAL_UINT8(2, restored.humidity);
    TEST_ASSERT_EQUAL_UINT32(3, metadata.sequence);
    TEST_ASSERT_EQUAL_INT64(4, metadata.fetched_at);
}

void cache_record_rejects_too_small_output() {
    const TestModel source{237, 43};
    std::uint8_t bytes[core::kCacheHeaderBytes]{};
    std::size_t size = 99;
    TEST_ASSERT_FALSE(core::encode_cache_record(1, &source, sizeof(source),
                                                core::CacheMetadata{}, bytes, sizeof(bytes), size));
    TEST_ASSERT_EQUAL_UINT(0, size);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(cache_write_policies_respect_the_interval);
    RUN_TEST(cache_record_round_trips_model_and_metadata);
    RUN_TEST(cache_record_rejects_corruption_schema_and_size_without_mutation);
    RUN_TEST(cache_record_rejects_too_small_output);
    return UNITY_END();
}
