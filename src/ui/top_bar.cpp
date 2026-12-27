#include "ui/top_bar.hpp"

#include <cstdio>

#include "ui/icons.hpp"
#include "ui/style.hpp"
#include "ui/widgets.hpp"

namespace ui {
namespace {

constexpr int kBarHeight = style::kTopBarHeight;
constexpr int kEdge = style::kMargin;
constexpr int kItemGap = 16;
constexpr int kChipPadding = 8;
constexpr int kChipHeight = 28;
constexpr int kChipRadius = 6;
constexpr int kIconSize = 16;
constexpr int kBatteryWidth = 26;
constexpr int kBatteryHeight = 14;
constexpr int kDotsCenterY = kBarHeight / 2;

int center_baseline(const Canvas& canvas, Font font) {
    return (kBarHeight + canvas.ascent(font)) / 2;
}

// Draws an optional icon and text right-aligned at `right`; inverted (white chip) when
// `emphasised`. Returns the new right edge for the next item.
int draw_status_item(const Canvas& canvas, int right, const Icon* icon, const char* text,
                     bool emphasised) {
    const int text_width = canvas.text_width(font::kCaption, text);
    const int icon_width = icon != nullptr ? kIconSize + kChipPadding / 2 : 0;
    const int content = icon_width + text_width;
    const int width = emphasised ? content + 2 * kChipPadding : content;
    const int left = right - width;
    const Color ink = emphasised ? Color::black : Color::white;
    int x = left;
    if (emphasised) {
        canvas.fill_rounded({left, (kBarHeight - kChipHeight) / 2, width, kChipHeight},
                            kChipRadius, Color::white);
        x += kChipPadding;
    }
    if (icon != nullptr) {
        canvas.icon(x, (kBarHeight - kIconSize) / 2, *icon, ink);
        x += icon_width;
    }
    canvas.text(x, center_baseline(canvas, font::kCaption), font::kCaption, text, Align::left,
                ink);
    return left - kItemGap;
}

int draw_battery(const Canvas& canvas, int right, int percent, bool low) {
    char text[8];
    std::snprintf(text, sizeof text, "%d%%", percent);
    const int text_width = canvas.text_width(font::kLabel, text);
    const int content = kBatteryWidth + kChipPadding / 2 + text_width;
    const int width = low ? content + 2 * kChipPadding : content;
    const int left = right - width;
    const Color ink = low ? Color::black : Color::white;
    int x = left;
    if (low) {
        canvas.fill_rounded({left, (kBarHeight - kChipHeight) / 2, width, kChipHeight},
                            kChipRadius, Color::white);
        x += kChipPadding;
    }
    draw_battery_gauge(canvas, x, (kBarHeight - kBatteryHeight) / 2, percent, ink);
    canvas.text(x + kBatteryWidth + kChipPadding / 2, center_baseline(canvas, font::kLabel),
                font::kLabel, text, Align::left, ink);
    return left - kItemGap;
}

int draw_wifi(const Canvas& canvas, int right, WifiState wifi) {
    if (wifi == WifiState::unknown) {
        return right;
    }
    const Icon wifi_icon = icon::make(icon::Set::embedded, icon::code::kWifi, 2);
    int left = right - kIconSize;
    canvas.icon(left, (kBarHeight - kIconSize) / 2, wifi_icon, Color::white);
    if (wifi == WifiState::failed) {
        const Icon cross = icon::make(icon::Set::check, icon::code::kCross, 1);
        canvas.fill({left + kIconSize - 6, kBarHeight / 2, 10, 10}, Color::black);
        canvas.icon(left + kIconSize - 5, kBarHeight / 2 + 1, cross, Color::white);
    }
    return left - kItemGap;
}

int draw_freshness(const Canvas& canvas, int right, const TopBarModel& model) {
    char time_text[6] = "--:--";
    if (model.has_update_time) {
        format_clock(time_text, sizeof time_text, model.updated.hour, model.updated.minute);
    }
    char text[24];
    switch (model.freshness) {
        case Freshness::fresh: {
            std::snprintf(text, sizeof text, "Updated %s", time_text);
            return draw_status_item(canvas, right, nullptr, text, false);
        }
        case Freshness::stale: {
            const Icon timer = icon::make(icon::Set::app, icon::code::kTimer, 2);
            std::snprintf(text, sizeof text, "Stale %s", time_text);
            return draw_status_item(canvas, right, &timer, text, true);
        }
        case Freshness::failed: {
            const Icon warning = icon::make(icon::Set::embedded, icon::code::kWarning, 2);
            std::snprintf(text, sizeof text, model.has_update_time ? "Failed %s" : "Failed",
                          time_text);
            return draw_status_item(canvas, right, &warning, text, true);
        }
        case Freshness::none:
            break;
    }
    return draw_status_item(canvas, right, nullptr, "No data yet", false);
}

}  // namespace

void draw_top_bar(const Canvas& screen, const TopBarModel& model) {
    const Canvas bar = screen.sub({0, 0, kScreenWidth, kBarHeight});
    bar.fill(bar.bounds(), Color::black);

    int right = kScreenWidth - kEdge;
    if (model.battery_percent >= 0) {
        right = draw_battery(bar, right, model.battery_percent, model.battery_low);
    }
    right = draw_wifi(bar, right, model.wifi);
    right = draw_freshness(bar, right, model);

    const int dots_width = model.page_count > 1 ? (model.page_count - 1) * 16 + 8 : 0;
    const int dots_left = kScreenWidth / 2 - dots_width / 2;
    draw_page_dots(bar, kScreenWidth / 2, kDotsCenterY, model.page_count, model.page_index,
                   Color::white);

    int x = kEdge;
    bar.icon(x, (kBarHeight - model.icon.size) / 2, model.icon, Color::white);
    x += model.icon.size + style::kStep;
    const int title_limit = (dots_width > 0 ? dots_left : right) - kItemGap;
    bar.text_fit(x, center_baseline(bar, font::kTitle), title_limit - x, font::kTitle,
                 model.title, Align::left, Color::white);
}

}  // namespace ui
