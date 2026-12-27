#include "ui/widgets.hpp"

#include <algorithm>
#include <cstdio>

#include "ui/style.hpp"

namespace ui {
namespace {

constexpr int kHeaderIconSize = 16;
constexpr int kHeaderIconGap = 8;
constexpr int kUnitGap = 4;
constexpr int kDegreeRing = 4;
constexpr int kBatteryBodyWidth = 24;
constexpr int kBatteryHeight = 14;
constexpr int kBatteryNubWidth = 2;
constexpr int kBatteryNubHeight = 6;
constexpr int kDotRadius = 4;
constexpr int kDotSpacing = 16;

}  // namespace

void draw_card_frame(const Canvas& canvas, Rect r) {
    canvas.outline_rounded(r, style::kCardRadius, style::kCardBorder);
}

int draw_card_header(const Canvas& canvas, Rect r, const Icon* icon, const char* label) {
    const int pad = style::kCardPadding;
    int x = r.x + pad;
    if (icon != nullptr) {
        canvas.icon(x, r.y + pad, *icon);
        x += icon->size + kHeaderIconGap;
    }
    const int baseline = r.y + pad + (kHeaderIconSize + canvas.ascent(font::kLabel)) / 2;
    canvas.text_fit(x, baseline, r.right() - pad - x, font::kLabel, label);
    return r.y + pad + kHeaderIconSize;
}

void draw_stat_card(const Canvas& canvas, Rect r, const StatCard& card) {
    const int pad = style::kCardPadding;
    draw_card_frame(canvas, r);
    const int header_bottom = draw_card_header(canvas, r, card.icon, card.label);

    int value_bottom = r.bottom() - pad;
    if (card.detail != nullptr) {
        canvas.text_fit(r.x + pad, r.bottom() - pad, r.w - 2 * pad, font::kCaption, card.detail);
        value_bottom -= canvas.ascent(font::kCaption) + style::kStep;
    }

    const int value_ascent = canvas.ascent(font::kValue);
    const int baseline = header_bottom + (value_bottom - header_bottom + value_ascent) / 2;
    const int ring = card.degree ? kDegreeRing : 0;
    const int ring_width = card.degree ? 2 * ring + kUnitGap / 2 : 0;
    const int unit_width =
        card.unit != nullptr ? canvas.text_width(font::kBody, card.unit) + kUnitGap + ring_width
                             : 0;
    const int value_width = canvas.text_fit(r.x + pad, baseline, r.w - 2 * pad - unit_width,
                                            font::kValue, card.value);
    if (card.unit != nullptr) {
        int x = r.x + pad + value_width + kUnitGap;
        if (card.degree) {
            const int cy = baseline - value_ascent + ring;
            canvas.circle(x + ring, cy, ring);
            canvas.circle(x + ring, cy, ring - 1);
            x += ring_width;
        }
        canvas.text(x, baseline - value_ascent + canvas.ascent(font::kBody), font::kBody,
                    card.unit);
    }
}

int draw_temperature(const Canvas& canvas, int x, int baseline, Font number_font, int value,
                     char unit, Font unit_font, Align align, Color color) {
    char number[8];
    std::snprintf(number, sizeof number, "%d", value);
    const char unit_text[2] = {unit, '\0'};

    const int number_width = canvas.text_width(number_font, number);
    const int ascent = canvas.ascent(number_font);
    const int ring = std::max(3, ascent / 10);
    const int ring_gap = std::max(2, ring / 2);
    const int unit_width = unit != 0 ? canvas.text_width(unit_font, unit_text) : 0;
    const int total = number_width + ring_gap + 2 * ring + (unit != 0 ? ring_gap + unit_width : 0);

    const int left = align == Align::left ? x : align == Align::center ? x - total / 2 : x - total;
    canvas.text(left, baseline, number_font, number, Align::left, color);
    const int ring_cx = left + number_width + ring_gap + ring;
    const int ring_cy = baseline - ascent + ring;
    canvas.circle(ring_cx, ring_cy, ring, color);
    canvas.circle(ring_cx, ring_cy, ring - 1, color);
    if (unit != 0) {
        canvas.text(ring_cx + ring + ring_gap, baseline - ascent + canvas.ascent(unit_font),
                    unit_font, unit_text, Align::left, color);
    }
    return total;
}

void draw_battery_gauge(const Canvas& canvas, int x, int y, int percent, Color color) {
    const int clamped = std::clamp(percent, 0, 100);
    canvas.outline_rounded({x, y, kBatteryBodyWidth, kBatteryHeight}, 0, 1, color);
    canvas.fill({x + kBatteryBodyWidth, y + (kBatteryHeight - kBatteryNubHeight) / 2,
                 kBatteryNubWidth, kBatteryNubHeight},
                color);
    const int inner = kBatteryBodyWidth - 4;
    const int filled = std::max(clamped > 0 ? 1 : 0, inner * clamped / 100);
    canvas.fill({x + 2, y + 2, filled, kBatteryHeight - 4}, color);
}

void draw_page_dots(const Canvas& canvas, int cx, int cy, int count, int current, Color color) {
    if (count <= 1) {
        return;
    }
    const int first = cx - (count - 1) * kDotSpacing / 2;
    for (int i = 0; i < count; ++i) {
        const int x = first + i * kDotSpacing;
        if (i == current) {
            canvas.disc(x, cy, kDotRadius, color);
        } else {
            canvas.circle(x, cy, kDotRadius, color);
            canvas.circle(x, cy, kDotRadius - 1, color);
        }
    }
}

}  // namespace ui
