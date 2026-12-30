#include <cstdio>
#include <cstdlib>

#include "core/device_snapshot.hpp"
#include "dashboards/clock/model.hpp"
#include "ui/icons.hpp"
#include "ui/style.hpp"
#include "ui/widgets.hpp"

namespace dashboards::clock {
namespace {

constexpr int kTimeBaseline = 120;
constexpr int kDateBaseline = 184;
constexpr int kCardRowHeight = 136;
constexpr int kComfortLowC10 = 190;
constexpr int kComfortHighC10 = 250;
constexpr int kDryBelowPct = 30;
constexpr int kHumidAbovePct = 60;

const char* comfort_text(std::int16_t temp_c10) {
    if (temp_c10 < kComfortLowC10) {
        return "Cool";
    }
    return temp_c10 > kComfortHighC10 ? "Warm" : "Comfortable";
}

const char* humidity_text(std::uint8_t pct) {
    if (pct < kDryBelowPct) {
        return "Dry";
    }
    return pct > kHumidAbovePct ? "Humid" : "Normal";
}

}  // namespace

void draw(const Model&, const ui::Canvas& content, const ui::ViewContext& context) {
    const ui::LocalTime& now = context.device.time.local;
    const auto& indoor = context.device.indoor.reading;
    const int cx = content.width() / 2;

    char time_text[6];
    ui::format_clock(time_text, sizeof time_text, now.hour, now.minute);
    content.text(cx, kTimeBaseline, ui::font::kNumberXl, time_text, ui::Align::center);

    char date_text[40];
    std::snprintf(date_text, sizeof date_text, "%s, %u %s %d", ui::weekday_long(now.weekday),
                  static_cast<unsigned>(now.day), ui::month_long(now.month), now.year);
    content.text_fit(cx, kDateBaseline, content.width(), ui::font::kValue, date_text,
                     ui::Align::center);

    const ui::Rect row{0, content.height() - kCardRowHeight, content.width(), kCardRowHeight};
    const ui::Icon home = ui::icon::make(ui::icon::Set::embedded, ui::icon::code::kHome, 2);
    const ui::Icon droplet = ui::icon::make(ui::icon::Set::thing, ui::icon::code::kDroplet, 2);
    const ui::Icon calendar = ui::icon::make(ui::icon::Set::app, ui::icon::code::kCalendar, 2);

    char temp_text[8] = "--";
    char humidity_value[4] = "--";
    if (indoor) {
        const int magnitude = std::abs(static_cast<int>(indoor->temperature_c10));
        std::snprintf(temp_text, sizeof temp_text, "%s%d.%d",
                      indoor->temperature_c10 < 0 ? "-" : "", magnitude / 10, magnitude % 10);
        std::snprintf(humidity_value, sizeof humidity_value, "%u",
                      static_cast<unsigned>(indoor->humidity_pct));
    }
    ui::draw_stat_card(content, ui::column(row, 3, 0, ui::style::kGap),
                       {"INDOOR", &home, temp_text, "C",
                        indoor ? comfort_text(indoor->temperature_c10) : "No sensor",
                        true});
    ui::draw_stat_card(content, ui::column(row, 3, 1, ui::style::kGap),
                       {"HUMIDITY", &droplet, humidity_value, "%",
                        indoor ? humidity_text(indoor->humidity_pct) : "No sensor"});

    char week_text[4];
    char day_text[24];
    std::snprintf(week_text, sizeof week_text, "%d", ui::iso_week(now));
    std::snprintf(day_text, sizeof day_text, "Day %d of %d", ui::day_of_year(now),
                  ui::days_in_year(now.year));
    ui::draw_stat_card(content, ui::column(row, 3, 2, ui::style::kGap),
                       {"WEEK", &calendar, week_text, nullptr, day_text});
}

}  // namespace dashboards::clock
