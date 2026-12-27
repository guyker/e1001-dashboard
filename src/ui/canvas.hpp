#pragma once

#include <array>
#include <cstdint>

#include <clib/u8g2.h>

#include "ui/geometry.hpp"

namespace ui {

constexpr int kScreenWidth = 800;
constexpr int kScreenHeight = 480;
constexpr int kBytesPerRow = kScreenWidth / 8;

// Row-major, MSB first, 1 = black (PBM P4 convention). The device inverts it for the UC8179.
using Frame = std::array<std::uint8_t, kBytesPerRow * kScreenHeight>;

using Font = const std::uint8_t*;

enum class Color : std::uint8_t { black, white };
enum class Align : std::uint8_t { left, center, right };

// Open Iconic glyph: `size` is the square glyph size in pixels (8, 16, 32, 48, or 64).
struct Icon {
    Font font;
    std::uint16_t code;
    int size;
};

// Drawing surface for one area of the frame. Coordinates are relative to the area and
// every primitive is clipped to it, so a dashboard cannot draw outside its region.
class Canvas {
public:
    Canvas(u8g2_t& target, Rect area);

    int width() const { return area_.w; }
    int height() const { return area_.h; }
    Rect bounds() const { return {0, 0, area_.w, area_.h}; }
    Canvas sub(Rect local) const;

    void fill(Rect r, Color color = Color::black) const;
    void fill_rounded(Rect r, int radius, Color color = Color::black) const;
    void outline_rounded(Rect r, int radius, int thickness = 1, Color color = Color::black) const;
    void hline(int x, int y, int w, Color color = Color::black) const;
    void vline(int x, int y, int h, Color color = Color::black) const;
    void disc(int cx, int cy, int r, Color color = Color::black) const;
    void circle(int cx, int cy, int r, Color color = Color::black) const;

    // Draws text with its baseline at `baseline`; x is the left, centre, or right edge.
    // Returns the drawn width.
    int text(int x, int baseline, Font font, const char* value, Align align = Align::left,
             Color color = Color::black) const;
    // Like text(), but shortens the value with "..." so it fits within `max_width`.
    int text_fit(int x, int baseline, int max_width, Font font, const char* value,
                 Align align = Align::left, Color color = Color::black) const;
    int text_width(Font font, const char* value) const;
    int ascent(Font font) const;

    // Draws an icon with its top-left corner at (x, y).
    void icon(int x, int y, Icon glyph, Color color = Color::black) const;

private:
    void prepare(Color color) const;

    u8g2_t* target_;
    Rect area_;
};

// Owns the U8g2 state for one frame. Create one per render; it clears the frame.
class Surface {
public:
    explicit Surface(Frame& frame);
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;

    Canvas canvas() { return Canvas(u8g2_, {0, 0, kScreenWidth, kScreenHeight}); }

private:
    u8g2_t u8g2_{};
};

}  // namespace ui
