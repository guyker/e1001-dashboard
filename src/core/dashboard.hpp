#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <type_traits>

#include "core/http.hpp"
#include "core/sht4x.hpp"
#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

// The contract between the framework and a dashboard. See DESIGN.md "Dashboard contract".
namespace core {

constexpr std::size_t kMaxModelBytes = 4096;

enum class FetchStatus : std::uint8_t {
    ok, no_network, timeout, http_error, parse_error, bad_settings, no_time, sensor_error
};

// Short user-facing reason, e.g. "Timed out".
const char* to_text(FetchStatus status);

struct DashboardInfo {
    const char* id;     // stable key for config, cache files, and server URLs, e.g. "weather"
    const char* title;  // shown in the top bar
    ui::Icon icon;      // 16 px icon shown in the top bar
    std::size_t model_size;
    std::uint16_t schema_version;
    const char* direct_source;  // `settings.source` served by fetch_direct, or nullptr
};

// Function table so the framework can treat every dashboard alike without virtual dispatch
// or heap. The server source (`parse`) arrives in a later phase.
struct DashboardOps {
    DashboardInfo info;
    void (*init_model)(void* storage);  // starts the model's lifetime in aligned storage
    void (*draw)(const void* model, const ui::Canvas& content, const ui::ViewContext& context);
    void (*sample)(void* model);  // realistic sample data for the preview
    // Fetches from a public API. Writes `model` only when it returns ok, so a failure keeps
    // the last good data. nullptr for dashboards without a direct source.
    FetchStatus (*fetch_direct)(const char* settings_json, const HttpTransport& http, void* model);
    // Applies a fresh on-board SHT4x reading. nullptr when the dashboard does not use it.
    // Implementations should preserve the model if the reading is invalid.
    FetchStatus (*update_sht4x)(const sht4x::Reading& reading, void* model);
    // Projects a last-good reading from a drawable model, including a restored cache.
    std::optional<sht4x::Reading> (*cached_sht4x)(const void* model);
};

// Builds the function table for one dashboard from its typed functions, and checks the
// model rules at compile time.
template <typename Model, void (*Draw)(const Model&, const ui::Canvas&, const ui::ViewContext&),
          void (*Sample)(Model&)>
DashboardOps make_ops(const char* id, const char* title, ui::Icon icon) {
    static_assert(std::is_trivially_copyable<Model>::value,
                  "Model must be trivially copyable: fixed-size fields only, no pointers");
    static_assert(sizeof(Model) <= kMaxModelBytes, "Model must fit kMaxModelBytes");
    static_assert(alignof(Model) <= alignof(std::max_align_t), "Model must fit storage alignment");
    return DashboardOps{
        {id, title, icon, sizeof(Model), Model::kSchemaVersion, nullptr},
        [](void* storage) { ::new (storage) Model{}; },
        [](const void* model, const ui::Canvas& content, const ui::ViewContext& context) {
            Draw(*static_cast<const Model*>(model), content, context);
        },
        [](void* model) { Sample(*static_cast<Model*>(model)); },
        nullptr,
        nullptr,
        nullptr,
    };
}

// Like make_ops, for a dashboard that fetches from the public API named `source`.
template <typename Model, void (*Draw)(const Model&, const ui::Canvas&, const ui::ViewContext&),
          void (*Sample)(Model&),
          FetchStatus (*Fetch)(const char*, const HttpTransport&, Model&)>
DashboardOps make_direct_ops(const char* id, const char* title, ui::Icon icon, const char* source) {
    DashboardOps ops = make_ops<Model, Draw, Sample>(id, title, icon);
    ops.info.direct_source = source;
    ops.fetch_direct = [](const char* settings, const HttpTransport& http, void* model) {
        return Fetch(settings, http, *static_cast<Model*>(model));
    };
    return ops;
}

template <typename Model, void (*Draw)(const Model&, const ui::Canvas&, const ui::ViewContext&),
          void (*Sample)(Model&),
          FetchStatus (*Update)(const sht4x::Reading&, Model&),
          std::optional<sht4x::Reading> (*Read)(const Model&)>
DashboardOps make_sht4x_ops(const char* id, const char* title, ui::Icon icon) {
    DashboardOps ops = make_ops<Model, Draw, Sample>(id, title, icon);
    ops.update_sht4x = [](const sht4x::Reading& reading, void* model) {
        return Update(reading, *static_cast<Model*>(model));
    };
    ops.cached_sht4x = [](const void* model) { return Read(*static_cast<const Model*>(model)); };
    return ops;
}

}  // namespace core
