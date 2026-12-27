#pragma once

#include "ui/canvas.hpp"

// Standard full-area states drawn by the framework, never by a dashboard.
namespace ui {

// Centred error panel for a dashboard with no usable data. `reason` is the short status
// text (e.g. "Timed out"), `hint` tells the user what to do next.
void draw_error_panel(const Canvas& content, const char* title, const char* reason,
                      const char* hint);

// Whole-screen "please charge" page shown when the battery is critical.
void draw_charge_screen(const Canvas& screen, int battery_percent);

}  // namespace ui
