#include "core/cache.hpp"

#include <cstring>

namespace core {
namespace {

constexpr std::uint32_t kMagic = 0x31433145;  // "E1C1", little-endian
constexpr std::uint16_t kFormatVersion = 1;
constexpr std::size_t kCrcOffset = 24;

void put_u16(std::uint8_t* out, std::uint16_t value) {
    out[0] = static_cast<std::uint8_t>(value);
    out[1] = static_cast<std::uint8_t>(value >> 8);
}

void put_u32(std::uint8_t* out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out[i] = static_cast<std::uint8_t>(value >> (i * 8));
    }
}

void put_u64(std::uint8_t* out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) {
        out[i] = static_cast<std::uint8_t>(value >> (i * 8));
    }
}

std::uint16_t get_u16(const std::uint8_t* in) {
    return static_cast<std::uint16_t>(in[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[1]) << 8);
}

std::uint32_t get_u32(const std::uint8_t* in) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(in[i]) << (i * 8);
    }
    return value;
}

std::uint64_t get_u64(const std::uint8_t* in) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) {
        value |= static_cast<std::uint64_t>(in[i]) << (i * 8);
    }
    return value;
}

std::uint32_t update_crc(std::uint32_t crc, const std::uint8_t* bytes, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) != 0 ? (crc >> 1) ^ 0xEDB88320U : crc >> 1;
        }
    }
    return crc;
}

std::uint32_t record_crc(const std::uint8_t* record, std::size_t model_size) {
    std::uint32_t crc = update_crc(0xFFFFFFFFU, record, kCrcOffset);
    crc = update_crc(crc, record + kCacheHeaderBytes, model_size);
    return crc ^ 0xFFFFFFFFU;
}

}  // namespace

bool cache_write_due(const PersistPolicyConfig& policy, std::int64_t last_write,
                     std::int64_t now) {
    if (policy.policy == WritePolicy::off) {
        return false;
    }
    if (policy.policy == WritePolicy::always) {
        return true;
    }
    if (now <= 0) {
        return false;
    }
    if (last_write <= 0) {
        return true;
    }
    return now >= last_write &&
           now - last_write >= static_cast<std::int64_t>(policy.interval_minutes) * 60;
}

bool encode_cache_record(std::uint16_t schema_version, const void* model,
                         std::size_t model_size, const CacheMetadata& metadata,
                         std::uint8_t* output, std::size_t output_capacity,
                         std::size_t& output_size) {
    output_size = 0;
    if (model == nullptr || model_size == 0 || model_size > UINT16_MAX || output == nullptr ||
        output_capacity < kCacheHeaderBytes ||
        model_size > output_capacity - kCacheHeaderBytes) {
        return false;
    }
    put_u32(output, kMagic);
    put_u16(output + 4, kFormatVersion);
    put_u16(output + 6, schema_version);
    put_u16(output + 8, static_cast<std::uint16_t>(model_size));
    put_u16(output + 10, 0);
    put_u32(output + 12, metadata.sequence);
    put_u64(output + 16, static_cast<std::uint64_t>(metadata.fetched_at));
    put_u32(output + kCrcOffset, 0);
    std::memcpy(output + kCacheHeaderBytes, model, model_size);
    put_u32(output + kCrcOffset, record_crc(output, model_size));
    output_size = kCacheHeaderBytes + model_size;
    return true;
}

bool decode_cache_record(const std::uint8_t* input, std::size_t input_size,
                         std::uint16_t expected_schema, void* model,
                         std::size_t expected_model_size, CacheMetadata& metadata) {
    if (input == nullptr || model == nullptr || input_size < kCacheHeaderBytes ||
        get_u32(input) != kMagic || get_u16(input + 4) != kFormatVersion ||
        get_u16(input + 6) != expected_schema) {
        return false;
    }
    const std::size_t model_size = get_u16(input + 8);
    if (model_size == 0 || model_size != expected_model_size ||
        input_size != kCacheHeaderBytes + model_size ||
        get_u32(input + kCrcOffset) != record_crc(input, model_size)) {
        return false;
    }
    metadata.sequence = get_u32(input + 12);
    metadata.fetched_at = static_cast<std::int64_t>(get_u64(input + 16));
    std::memcpy(model, input + kCacheHeaderBytes, model_size);
    return true;
}

}  // namespace core
