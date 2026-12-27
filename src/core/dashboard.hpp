#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

// The contract between the framework and a dashboard. See DESIGN.md "Dashboard contract".
namespace core {

constexpr std::size_t kMaxModelBytes = 4096;

enum class FetchStatus : std::uint8_t { ok, no_network, timeout, http_error, parse_error, bad_settings };

// Short user-facing reason, e.g. "Timed out".
const char* to_text(FetchStatus status);

struct DashboardInfo {
    const char* id;     // stable key for config, cache files, and server URLs, e.g. "weather"
    const char* title;  // shown in the top bar
    ui::Icon icon;      // 16 px icon shown in the top bar
    std::size_t model_size;
    std::uint16_t schema_version;
};

// Function table so the framework can treat every dashboard alike without virtual dispatch
// or heap. Data-source functions (fetch_direct, parse, local) arrive in phases 4 and 5.
struct DashboardOps {
    DashboardInfo info;
    void (*draw)(const void* model, const ui::Canvas& content, const ui::ViewContext& context);
    void (*sample)(void* model);  // realistic sample data for the preview and demo mode
};

// Builds the function table for one dashboard from its typed functions, and checks the
// model rules at compile time.
template <typename Model, void (*Draw)(const Model&, const ui::Canvas&, const ui::ViewContext&),
          void (*Sample)(Model&)>
DashboardOps make_ops(const char* id, const char* title, ui::Icon icon) {
    static_assert(std::is_trivially_copyable<Model>::value,
                  "Model must be trivially copyable: fixed-size fields only, no pointers");
    static_assert(sizeof(Model) <= kMaxModelBytes, "Model must fit kMaxModelBytes");
    return DashboardOps{
        {id, title, icon, sizeof(Model), Model::kSchemaVersion},
        [](const void* model, const ui::Canvas& content, const ui::ViewContext& context) {
            Draw(*static_cast<const Model*>(model), content, context);
        },
        [](void* model) { Sample(*static_cast<Model*>(model)); },
    };
}

}  // namespace core
