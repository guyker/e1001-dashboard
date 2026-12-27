#pragma once

#include "ui/canvas.hpp"

// Reusable building blocks for dashboard views. Prefer these over hand-drawn layouts so
// every dashboard shares one visual language.
namespace ui {

// Rounded card outline using the shared radius and border.
void draw_card_frame(const Canvas& canvas, Rect r);

// Icon + uppercase label in the top-left corner of a card; returns the y just below it.
int draw_card_header(const Canvas& canvas, Rect r, const Icon* icon, const char* label);

struct StatCard {
    const char* label;     // short, uppercase, e.g. "HUMIDITY"
    const Icon* icon;      // optional; 16 px icons fit the header
    const char* value;     // primary value, e.g. "64"
    const char* unit;      // optional, drawn smaller after the value, e.g. "%"
    const char* detail;    // optional bottom line, e.g. "Dew point 14"
    bool degree = false;   // draw a degree ring before `unit` (fonts have no degree glyph)
};

// Card with a header, one primary value, and an optional detail line.
void draw_stat_card(const Canvas& canvas, Rect r, const StatCard& card);

// Draws `value` in a number font followed by a drawn degree ring and an optional unit
// letter ('C' or 'F'; 0 for none). Returns the total width.
int draw_temperature(const Canvas& canvas, int x, int baseline, Font number_font, int value,
                     char unit, Font unit_font, Align align = Align::left,
                     Color color = Color::black);

// Battery outline 26 x 14 with a fill proportional to `percent` (clamped to 0..100).
void draw_battery_gauge(const Canvas& canvas, int x, int y, int percent,
                        Color color = Color::black);

// Row of page dots centred on `cx`: the current page filled, the others hollow.
void draw_page_dots(const Canvas& canvas, int cx, int cy, int count, int current,
                    Color color = Color::black);

}  // namespace ui
