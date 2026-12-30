#pragma once

#include <cstdint>
#include <optional>

#include "core/dashboard.hpp"
#include "core/sht4x.hpp"
#include "ui/canvas.hpp"
#include "ui/view_context.hpp"

// Clock: large time and date from the device clock, plus the on-board SHT4x indoor sensor.
// Local data only; never uses the network.
namespace dashboards::clock {

struct Model {
    static constexpr std::uint16_t kSchemaVersion = 1;

    bool has_sensor;
    std::int16_t indoor_temp_c10;  // tenths of a degree Celsius
    std::uint8_t humidity_pct;
};

// Implemented in view.cpp and sample.cpp.
void draw(const Model& model, const ui::Canvas& content, const ui::ViewContext& context);
void sample(Model& model);
core::FetchStatus update_sht4x(const core::sht4x::Reading& reading, Model& model);
std::optional<core::sht4x::Reading> cached_sht4x(const Model& model);

}  // namespace dashboards::clock
