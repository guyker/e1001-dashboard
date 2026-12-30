#include "ui/top_bar.hpp"

#include <algorithm>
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

int draw_wifi(const Canvas& canvas, int right, bool last_failed) {
    const Icon wifi_icon = icon::make(icon::Set::embedded, icon::code::kWifi, 2);
    return draw_status_item(canvas, right, &wifi_icon, last_failed ? "Off !" : "Off", last_failed);
}

int draw_freshness(const Canvas& canvas, int right, const TopBarModel& model) {
    constexpr std::int64_t kMinute = 60;
    constexpr std::int64_t kHour = 60 * kMinute;
    constexpr std::int64_t kDay = 24 * kHour;
    char age[16] = "age ?";
    if (model.data_age_seconds) {
        const auto seconds = *model.data_age_seconds;
        if (seconds < kMinute) {
            std::snprintf(age, sizeof age, "<1m");
        } else if (seconds < kHour) {
            std::snprintf(age, sizeof age, "%lldm", static_cast<long long>(seconds / kMinute));
        } else if (seconds < kDay) {
            std::snprintf(age, sizeof age, "%lldh", static_cast<long long>(seconds / kHour));
        } else if (seconds < 1000 * kDay) {
            std::snprintf(age, sizeof age, "%lldd", static_cast<long long>(seconds / kDay));
        } else {
            std::snprintf(age, sizeof age, "999d+");
        }
    }
    char text[24];
    switch (*model.freshness) {
        case Freshness::fresh: {
            std::snprintf(text, sizeof text, "Updated %s", age);
            return draw_status_item(canvas, right, nullptr, text, false);
        }
        case Freshness::stale: {
            const Icon timer = icon::make(icon::Set::app, icon::code::kTimer, 2);
            std::snprintf(text, sizeof text, "Stale %s", age);
            return draw_status_item(canvas, right, &timer, text, true);
        }
        case Freshness::failed: {
            const Icon warning = icon::make(icon::Set::embedded, icon::code::kWarning, 2);
            std::snprintf(text, sizeof text, model.has_data ? "Failed %s" : "Failed", age);
            return draw_status_item(canvas, right, &warning, text, true);
        }
        case Freshness::none:
            break;
    }
    return draw_status_item(canvas, right, nullptr, "No data yet", false);
}

int draw_warning(const Canvas& canvas, int right, const char* text) {
    const Icon warning = icon::make(icon::Set::embedded, icon::code::kWarning, 2);
    return draw_status_item(canvas, right, &warning, text, true);
}

}  // namespace

void draw_top_bar(const Canvas& screen, const TopBarModel& model) {
    const Canvas bar = screen.sub({0, 0, kScreenWidth, kBarHeight});
    bar.fill(bar.bounds(), Color::black);

    int right = kScreenWidth - kEdge;
    if (model.battery_percent >= 0) {
        right = draw_battery(bar, right, model.battery_percent, model.battery_low);
    }
    right = draw_wifi(bar, right, model.wifi_last_failed);
    if (model.storage_warning) {
        right = draw_warning(bar, right, "Storage");
    } else if (model.rtc_warning) {
        right = draw_warning(bar, right, "RTC");
    }
    if (model.freshness) {
        right = draw_freshness(bar, right, model);
    }
    if (model.unread_alerts != 0) {
        const Icon bell = icon::make(icon::Set::embedded, icon::code::kBell, 2);
        char count[12]{};
        std::snprintf(count, sizeof count, "%u", model.unread_alerts);
        right = draw_status_item(bar, right, &bell, count, true);
    }

    const int dots_width = model.page_count > 1 ? (model.page_count - 1) * 16 + 8 : 0;
    const int dots_center = std::min(kScreenWidth / 2, right - dots_width / 2);
    const int dots_left = dots_center - dots_width / 2;
    draw_page_dots(bar, dots_center, kDotsCenterY, model.page_count, model.page_index,
                   Color::white);

    int x = kEdge;
    bar.icon(x, (kBarHeight - model.icon.size) / 2, model.icon, Color::white);
    x += model.icon.size + style::kStep;
    const int title_limit = (dots_width > 0 ? dots_left : right) - kItemGap;
    bar.text_fit(x, center_baseline(bar, font::kTitle), title_limit - x, font::kTitle,
                 model.title, Align::left, Color::white);
}

}  // namespace ui
