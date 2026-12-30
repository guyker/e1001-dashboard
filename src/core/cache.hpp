#pragma once

#include <cstddef>
#include <cstdint>

#include "core/config.hpp"

namespace core {

constexpr std::size_t kCacheHeaderBytes = 28;

struct CacheMetadata {
    std::uint32_t sequence = 0;
    std::int64_t fetched_at = 0;
};

bool cache_write_due(const PersistPolicyConfig& policy, std::int64_t last_write,
                     std::int64_t now);

bool encode_cache_record(std::uint16_t schema_version, const void* model,
                         std::size_t model_size, const CacheMetadata& metadata,
                         std::uint8_t* output, std::size_t output_capacity,
                         std::size_t& output_size);

bool decode_cache_record(const std::uint8_t* input, std::size_t input_size,
                         std::uint16_t expected_schema, void* model,
                         std::size_t expected_model_size, CacheMetadata& metadata);

}  // namespace core
