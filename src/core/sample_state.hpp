#pragma once

#include <cstddef>

#include "core/screen.hpp"

// Deterministic screen states shared by the Windows preview and the device demo mode, so
// both show the same pixels.
namespace core {

enum class SampleState : unsigned char { ok, stale, failed, error, low_battery };

constexpr SampleState kAllSampleStates[] = {SampleState::ok, SampleState::stale,
                                            SampleState::failed, SampleState::error,
                                            SampleState::low_battery};

const char* to_name(SampleState state);  // "ok", "stale", ... (used in preview file names)

// The fixed "now" used by sample data: Sunday 27 December 2026, 09:41.
ui::LocalTime sample_now();

ScreenState make_sample_state(SampleState state, int page_index, int page_count,
                              const DashboardOps& dashboard, const void* model);

// True when the sample state has no model to draw (the error panel is shown instead).
bool sample_has_model(SampleState state);

}  // namespace core
