#pragma once

#include <cstddef>
#include <cstdint>

#include "core/cache.hpp"

namespace hal {

enum class CacheReadResult : std::uint8_t { ok, missing, invalid, io_error };
enum class CacheWriteResult : std::uint8_t { ok, io_error };

CacheReadResult load_cache_record(const char* key, std::uint16_t schema_version, void* model,
                                  std::size_t model_size, core::CacheMetadata& metadata,
                                  int& active_slot);

CacheWriteResult save_cache_record(const char* key, std::uint16_t schema_version,
                                   const void* model, std::size_t model_size,
                                   const core::CacheMetadata& metadata, int active_slot,
                                   int& new_active_slot);

}  // namespace hal
