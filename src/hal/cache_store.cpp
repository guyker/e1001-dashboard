#include "hal/cache_store.hpp"

#include <FS.h>
#include <LittleFS.h>
#include <esp_log.h>

#include <cstdio>
#include <cstring>

#include "core/dashboard.hpp"

namespace hal {
namespace {

constexpr char kDirectory[] = "/cache";
constexpr std::size_t kMaxRecordBytes = core::kCacheHeaderBytes + core::kMaxModelBytes;

std::uint8_t record_buffer[kMaxRecordBytes];
std::uint8_t candidate_model[core::kMaxModelBytes];

bool valid_key(const char* key) {
    if (key == nullptr || key[0] == '\0') {
        return false;
    }
    for (const char* cursor = key; *cursor != '\0'; ++cursor) {
        const char ch = *cursor;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
            return false;
        }
    }
    return true;
}

bool make_path(char (&path)[64], const char* key, int slot) {
    const int written = std::snprintf(path, sizeof(path), "%s/%s.%d", kDirectory, key, slot);
    return written > 0 && static_cast<std::size_t>(written) < sizeof(path);
}

enum class SlotReadResult : std::uint8_t { ok, missing, invalid, io_error };

bool sequence_newer(std::uint32_t left, std::uint32_t right) {
    const std::uint32_t difference = left - right;
    return difference != 0 && difference < 0x80000000U;
}

SlotReadResult read_slot(const char* key, int slot, std::uint16_t schema_version, void* model,
                         std::size_t model_size, core::CacheMetadata& metadata) {
    char path[64]{};
    if (!make_path(path, key, slot)) {
        return SlotReadResult::io_error;
    }
    if (!LittleFS.exists(path)) {
        return SlotReadResult::missing;
    }
    File file = LittleFS.open(path, "r");
    if (!file) {
        return SlotReadResult::io_error;
    }
    const std::size_t size = file.size();
    const std::size_t read =
        size <= sizeof(record_buffer) ? file.read(record_buffer, size) : 0;
    file.close();
    if (read != size ||
        !core::decode_cache_record(record_buffer, size, schema_version, model, model_size,
                                   metadata)) {
        return SlotReadResult::invalid;
    }
    return SlotReadResult::ok;
}

}  // namespace

CacheReadResult load_cache_record(const char* key, std::uint16_t schema_version, void* model,
                                  std::size_t model_size, core::CacheMetadata& metadata,
                                  int& active_slot) {
    if (!valid_key(key) || model == nullptr || model_size == 0 ||
        model_size > core::kMaxModelBytes || !LittleFS.begin(false)) {
        return CacheReadResult::io_error;
    }

    bool found = false;
    bool invalid = false;
    bool io_error = false;
    int selected = -1;
    core::CacheMetadata selected_metadata{};
    for (int slot = 0; slot < 2; ++slot) {
        core::CacheMetadata candidate_metadata{};
        const SlotReadResult result =
            read_slot(key, slot, schema_version, candidate_model, model_size, candidate_metadata);
        io_error = io_error || result == SlotReadResult::io_error;
        invalid = invalid || result == SlotReadResult::invalid;
        if (result != SlotReadResult::ok) {
            continue;
        }
        if (!found || sequence_newer(candidate_metadata.sequence, selected_metadata.sequence)) {
            std::memcpy(model, candidate_model, model_size);
            selected_metadata = candidate_metadata;
            selected = slot;
            found = true;
        }
    }
    LittleFS.end();
    if (found) {
        if (io_error || invalid) {
            ESP_LOGW("E1001", "Using the readable cache record for '%s'", key);
        }
        metadata = selected_metadata;
        active_slot = selected;
        return CacheReadResult::ok;
    }
    if (io_error) {
        return CacheReadResult::io_error;
    }
    return invalid ? CacheReadResult::invalid : CacheReadResult::missing;
}

CacheWriteResult save_cache_record(const char* key, std::uint16_t schema_version,
                                   const void* model, std::size_t model_size,
                                   const core::CacheMetadata& metadata, int active_slot,
                                   int& new_active_slot) {
    if (!valid_key(key) || model == nullptr || model_size == 0 ||
        model_size > core::kMaxModelBytes || active_slot < -1 || active_slot > 1 ||
        !LittleFS.begin(false)) {
        return CacheWriteResult::io_error;
    }
    if (!LittleFS.exists(kDirectory) && !LittleFS.mkdir(kDirectory)) {
        LittleFS.end();
        return CacheWriteResult::io_error;
    }
    const int target_slot = active_slot == 0 ? 1 : 0;
    char path[64]{};
    std::size_t encoded_size = 0;
    if (!make_path(path, key, target_slot) ||
        !core::encode_cache_record(schema_version, model, model_size, metadata, record_buffer,
                                   sizeof(record_buffer), encoded_size)) {
        LittleFS.end();
        return CacheWriteResult::io_error;
    }
    File file = LittleFS.open(path, "w");
    if (!file) {
        LittleFS.end();
        return CacheWriteResult::io_error;
    }
    const std::size_t written = file.write(record_buffer, encoded_size);
    file.flush();
    file.close();
    if (written != encoded_size) {
        LittleFS.end();
        return CacheWriteResult::io_error;
    }

    core::CacheMetadata verified{};
    const SlotReadResult read_result =
        read_slot(key, target_slot, schema_version, candidate_model, model_size, verified);
    LittleFS.end();
    if (read_result != SlotReadResult::ok || verified.sequence != metadata.sequence ||
        verified.fetched_at != metadata.fetched_at ||
        std::memcmp(model, candidate_model, model_size) != 0) {
        return CacheWriteResult::io_error;
    }
    new_active_slot = target_slot;
    return CacheWriteResult::ok;
}

}  // namespace hal
