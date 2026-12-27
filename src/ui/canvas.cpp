#include "ui/canvas.hpp"

#include <algorithm>
#include <cstring>

namespace ui {
namespace {

constexpr int kTileSize = 8;
constexpr std::size_t kMaxFitChars = 127;

static_assert(kScreenWidth % kTileSize == 0 && kScreenHeight % kTileSize == 0,
              "U8g2 requires whole tiles");

// Display callback that only describes the geometry; drawing goes to the frame in memory.
std::uint8_t frame_display(u8x8_t* display, std::uint8_t message, std::uint8_t, void*) {
    static const auto geometry = [] {
        u8x8_display_info_t info{};
        info.tile_width = kScreenWidth / kTileSize;
        info.tile_height = kScreenHeight / kTileSize;
        info.pixel_width = kScreenWidth;
        info.pixel_height = kScreenHeight;
        return info;
    }();
    if (message != U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        return 0;
    }
    u8x8_d_helper_display_setup_memory(display, &geometry);
    return 1;
}

Rect intersect(Rect a, Rect b) {
    const int x0 = std::max(a.x, b.x);
    const int y0 = std::max(a.y, b.y);
    const int x1 = std::min(a.right(), b.right());
    const int y1 = std::min(a.bottom(), b.bottom());
    return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

}  // namespace

Surface::Surface(Frame& frame) {
    u8g2_SetupDisplay(&u8g2_, frame_display, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(&u8g2_, frame.data(), kScreenHeight / kTileSize,
                     u8g2_ll_hvline_horizontal_right_lsb, U8G2_R0);
    u8g2_ClearBuffer(&u8g2_);
    u8g2_SetFontMode(&u8g2_, 1);
    u8g2_SetFontPosBaseline(&u8g2_);
}

Canvas::Canvas(u8g2_t& target, Rect area) : target_(&target), area_(area) {}

Canvas Canvas::sub(Rect local) const {
    const Rect absolute{area_.x + local.x, area_.y + local.y, local.w, local.h};
    return Canvas(*target_, intersect(area_, absolute));
}

void Canvas::prepare(Color color) const {
    u8g2_SetClipWindow(target_, area_.x, area_.y, area_.right(), area_.bottom());
    u8g2_SetDrawColor(target_, color == Color::black ? 1 : 0);
}

void Canvas::fill(Rect r, Color color) const {
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    prepare(color);
    u8g2_DrawBox(target_, area_.x + r.x, area_.y + r.y, r.w, r.h);
}

void Canvas::fill_rounded(Rect r, int radius, Color color) const {
    if (r.w <= 2 * (radius + 1) || r.h <= 2 * (radius + 1)) {
        fill(r, color);
        return;
    }
    prepare(color);
    u8g2_DrawRBox(target_, area_.x + r.x, area_.y + r.y, r.w, r.h, radius);
}

void Canvas::outline_rounded(Rect r, int radius, int thickness, Color color) const {
    prepare(color);
    for (int i = 0; i < thickness; ++i) {
        const Rect ring = r.inset(i);
        const int ring_radius = std::max(0, radius - i);
        if (ring_radius == 0 || ring.w <= 2 * (ring_radius + 1) ||
            ring.h <= 2 * (ring_radius + 1)) {
            u8g2_DrawFrame(target_, area_.x + ring.x, area_.y + ring.y, ring.w, ring.h);
        } else {
            u8g2_DrawRFrame(target_, area_.x + ring.x, area_.y + ring.y, ring.w, ring.h,
                            ring_radius);
        }
    }
}

void Canvas::hline(int x, int y, int w, Color color) const {
    prepare(color);
    u8g2_DrawHLine(target_, area_.x + x, area_.y + y, w);
}

void Canvas::vline(int x, int y, int h, Color color) const {
    prepare(color);
    u8g2_DrawVLine(target_, area_.x + x, area_.y + y, h);
}

void Canvas::disc(int cx, int cy, int r, Color color) const {
    prepare(color);
    u8g2_DrawDisc(target_, area_.x + cx, area_.y + cy, r, U8G2_DRAW_ALL);
}

void Canvas::circle(int cx, int cy, int r, Color color) const {
    prepare(color);
    u8g2_DrawCircle(target_, area_.x + cx, area_.y + cy, r, U8G2_DRAW_ALL);
}

int Canvas::text_width(Font font, const char* value) const {
    u8g2_SetFont(target_, font);
    return u8g2_GetStrWidth(target_, value);
}

int Canvas::ascent(Font font) const {
    u8g2_SetFont(target_, font);
    return u8g2_GetAscent(target_);
}

int Canvas::text(int x, int baseline, Font font, const char* value, Align align,
                 Color color) const {
    const int w = text_width(font, value);
    const int left = align == Align::left ? x : align == Align::center ? x - w / 2 : x - w;
    prepare(color);
    u8g2_DrawStr(target_, area_.x + left, area_.y + baseline, value);
    return w;
}

int Canvas::text_fit(int x, int baseline, int max_width, Font font, const char* value,
                     Align align, Color color) const {
    if (text_width(font, value) <= max_width) {
        return text(x, baseline, font, value, align, color);
    }
    char shortened[kMaxFitChars + 1];
    std::size_t length = std::min(std::strlen(value), kMaxFitChars - 3);
    while (length > 0) {
        std::memcpy(shortened, value, length);
        std::memcpy(shortened + length, "...", 4);
        if (text_width(font, shortened) <= max_width) {
            return text(x, baseline, font, shortened, align, color);
        }
        --length;
    }
    return 0;
}

void Canvas::icon(int x, int y, Icon glyph, Color color) const {
    u8g2_SetFont(target_, glyph.font);
    prepare(color);
    u8g2_DrawGlyph(target_, area_.x + x, area_.y + y + glyph.size, glyph.code);
}

}  // namespace ui
