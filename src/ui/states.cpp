#include "ui/states.hpp"

#include <algorithm>
#include <cstdio>

#include "ui/icons.hpp"
#include "ui/style.hpp"
#include "ui/widgets.hpp"

namespace ui {
namespace {

constexpr int kPanelIconScale = 6;
constexpr int kLineGap = 12;
constexpr int kBigBatteryWidth = 220;
constexpr int kBigBatteryHeight = 110;
constexpr int kBigBatteryBorder = 6;
constexpr int kBigBatteryNubWidth = 16;
constexpr int kBigBatteryNubHeight = 44;

}  // namespace

void draw_error_panel(const Canvas& content, const char* title, const char* reason,
                      const char* hint) {
    draw_card_frame(content, content.bounds());
    const Icon warning = icon::make(icon::Set::embedded, icon::code::kWarning, kPanelIconScale);
    const int title_ascent = content.ascent(font::kValue);
    const int body_ascent = content.ascent(font::kBody);
    const int caption_ascent = content.ascent(font::kCaption);
    const int block = warning.size + 2 * kLineGap + title_ascent + 2 * kLineGap + body_ascent +
                      2 * kLineGap + caption_ascent;
    int y = (content.height() - block) / 2;
    const int cx = content.width() / 2;
    const int max_width = content.width() - 4 * style::kCardPadding;

    content.icon(cx - warning.size / 2, y, warning);
    y += warning.size + 2 * kLineGap + title_ascent;
    content.text_fit(cx, y, max_width, font::kValue, title, Align::center);
    y += 2 * kLineGap + body_ascent;
    content.text_fit(cx, y, max_width, font::kBody, reason, Align::center);
    y += 2 * kLineGap + caption_ascent;
    content.text_fit(cx, y, max_width, font::kCaption, hint, Align::center);
}

void draw_charge_screen(const Canvas& screen, int battery_percent) {
    const int cx = screen.width() / 2;
    const int body_x = cx - (kBigBatteryWidth + kBigBatteryNubWidth) / 2;
    const int body_y = 96;
    screen.outline_rounded({body_x, body_y, kBigBatteryWidth, kBigBatteryHeight}, 14,
                           kBigBatteryBorder);
    screen.fill_rounded({body_x + kBigBatteryWidth + 4,
                         body_y + (kBigBatteryHeight - kBigBatteryNubHeight) / 2,
                         kBigBatteryNubWidth, kBigBatteryNubHeight},
                        4);
    const int inner = kBigBatteryWidth - 4 * kBigBatteryBorder;
    const int filled = std::max(4, inner * std::clamp(battery_percent, 0, 100) / 100);
    screen.fill({body_x + 2 * kBigBatteryBorder, body_y + 2 * kBigBatteryBorder, filled,
                 kBigBatteryHeight - 4 * kBigBatteryBorder});
    const Icon bolt = icon::make(icon::Set::embedded, icon::code::kBolt, 6);
    const int bolt_cx = body_x + kBigBatteryWidth / 2;
    const int bolt_cy = body_y + kBigBatteryHeight / 2;
    screen.disc(bolt_cx, bolt_cy, bolt.size / 2 + 6, Color::white);
    screen.icon(bolt_cx - bolt.size / 2, bolt_cy - bolt.size / 2, bolt);

    char detail[48];
    std::snprintf(detail, sizeof detail, "Battery at %d%%. Updates are paused.", battery_percent);
    screen.text(cx, 290, font::kValue, "Please charge", Align::center);
    screen.text(cx, 330, font::kBody, detail, Align::center);
    screen.text(cx, 360, font::kBody, "Connect USB-C, then press any button.", Align::center);
}

}  // namespace ui
