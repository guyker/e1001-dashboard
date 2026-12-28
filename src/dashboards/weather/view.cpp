#include <cstdio>

#include "dashboards/weather/model.hpp"
#include "dashboards/weather/open_meteo.hpp"
#include "ui/icons.hpp"
#include "ui/style.hpp"
#include "ui/widgets.hpp"

namespace dashboards::weather {
namespace {

namespace code = ui::icon::code;
using ui::icon::Set;

constexpr int kNowHeight = 232;
constexpr int kNowIconScale = 8;
constexpr int kForecastIconScale = 4;
constexpr int kConditionBaseline = 150;
constexpr int kFeelsBaseline = 182;
constexpr int kHighLowBaseline = 210;

ui::Icon condition_icon(std::uint8_t wmo, bool is_day, int scale) {
    if (wmo <= 1) {
        return ui::icon::make(Set::weather, is_day ? code::kSun : code::kMoon, scale);
    }
    if (wmo == 2) {
        return ui::icon::make(Set::weather, code::kPartlyCloudy, scale);
    }
    if (wmo >= 95) {
        return ui::icon::make(Set::embedded, code::kBolt, scale);
    }
    if (wmo >= 51) {  // drizzle, rain, snow and showers share the precipitation glyph
        return ui::icon::make(Set::weather, code::kRain, scale);
    }
    return ui::icon::make(Set::weather, code::kCloud, scale);  // overcast, fog, unknown
}

void format_pct(char* out, std::size_t size, std::uint8_t pct) {
    if (pct == kUnknownPct) {
        std::snprintf(out, size, "--");
    } else {
        std::snprintf(out, size, "%u", static_cast<unsigned>(pct));
    }
}

void format_sun_event(char* out, std::size_t size, std::uint16_t minutes) {
    if (minutes == kNoSunEvent) {
        std::snprintf(out, size, "--:--");
    } else {
        ui::format_minutes(out, size, minutes);
    }
}

const char* compass_text(std::uint16_t degrees) {
    constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return kPoints[((degrees % 360) + 22) / 45 % 8];
}

void draw_now(const Model& m, const ui::Canvas& content, ui::Rect r) {
    const int pad = ui::style::kCardPadding;
    ui::draw_card_frame(content, r);
    const ui::Icon pin = ui::icon::make(Set::www, code::kMapPin, 2);
    const int header_bottom = ui::draw_card_header(content, r, &pin, m.location);

    const ui::Icon big = condition_icon(m.weather_code, m.is_day, kNowIconScale);
    const int icon_y = header_bottom + ui::style::kStep * 2;
    content.icon(r.x + pad, icon_y, big);
    ui::draw_temperature(content, r.x + pad + big.size + 2 * ui::style::kStep,
                         icon_y + content.ascent(ui::font::kNumberL), ui::font::kNumberL,
                         m.temperature, m.temp_unit, ui::font::kTitle);

    content.text_fit(r.x + pad, r.y + kConditionBaseline, r.w - 2 * pad, ui::font::kTitle,
                     weather_description(static_cast<int>(m.weather_code)));

    const int x = r.x + pad;
    int w = content.text(x, r.y + kFeelsBaseline, ui::font::kBody, "Feels like ");
    ui::draw_temperature(content, x + w, r.y + kFeelsBaseline, ui::font::kBodyBold, m.feels_like,
                         0, ui::font::kBody);

    w = content.text(x, r.y + kHighLowBaseline, ui::font::kBody, "High ");
    w += ui::draw_temperature(content, x + w, r.y + kHighLowBaseline, ui::font::kBodyBold, m.high,
                              0, ui::font::kBody);
    w += content.text(x + w, r.y + kHighLowBaseline, ui::font::kBody, "   Low ");
    ui::draw_temperature(content, x + w, r.y + kHighLowBaseline, ui::font::kBodyBold, m.low, 0,
                         ui::font::kBody);
}

void draw_details(const Model& m, const ui::Canvas& content, ui::Rect r) {
    const int gap = ui::style::kGap;
    const ui::Rect top = ui::row(r, 2, 0, gap);
    const ui::Rect bottom = ui::row(r, 2, 1, gap);

    const ui::Icon droplet = ui::icon::make(Set::thing, code::kDroplet, 2);
    const ui::Icon wind = ui::icon::make(Set::www, code::kNavigation, 2);
    const ui::Icon rain = ui::icon::make(Set::weather, code::kRain, 2);
    const ui::Icon sun = ui::icon::make(Set::weather, code::kSun, 2);

    char humidity[4];
    std::snprintf(humidity, sizeof humidity, "%u", static_cast<unsigned>(m.humidity_pct));
    ui::draw_stat_card(content, ui::column(top, 2, 0, gap),
                       {"HUMIDITY", &droplet, humidity, "%", "Relative"});

    char speed[6];
    char from[16];
    std::snprintf(speed, sizeof speed, "%u", static_cast<unsigned>(m.wind_speed));
    std::snprintf(from, sizeof from, "From %s", compass_text(m.wind_from_deg));
    ui::draw_stat_card(content, ui::column(top, 2, 1, gap), {"WIND", &wind, speed, m.wind_unit, from});

    char precip[4];
    format_pct(precip, sizeof precip, m.precip_pct);
    ui::draw_stat_card(content, ui::column(bottom, 2, 0, gap),
                       {"RAIN", &rain, precip, "%", "Chance today"});

    char sunrise[6];
    char sunset[16];
    char sunset_time[6];
    format_sun_event(sunrise, sizeof sunrise, m.sunrise_min);
    format_sun_event(sunset_time, sizeof sunset_time, m.sunset_min);
    std::snprintf(sunset, sizeof sunset, "Sunset %s", sunset_time);
    ui::draw_stat_card(content, ui::column(bottom, 2, 1, gap),
                       {"SUNRISE", &sun, sunrise, nullptr, sunset});
}

void draw_forecast(const Model& m, const ui::Canvas& content, ui::Rect r) {
    constexpr int kWeekdayBaseline = 32;
    constexpr int kIconTop = 40;
    constexpr int kDescriptionBaseline = 94;
    constexpr int kTempsBaseline = 118;
    constexpr int kRainBaseline = 140;
    constexpr int kDividerInset = 20;
    constexpr int kCellPadding = 6;

    ui::draw_card_frame(content, r);
    const ui::Rect inner = r.inset(ui::style::kCardPadding / 2, 0);
    for (int i = 0; i < Model::kDays; ++i) {
        const DayForecast& day = m.days[i];
        const ui::Rect cell = ui::column(inner, Model::kDays, i, 0);
        const int cx = cell.x + cell.w / 2;
        if (i > 0) {
            content.vline(cell.x, r.y + kDividerInset, r.h - 2 * kDividerInset);
        }
        content.text(cx, r.y + kWeekdayBaseline, ui::font::kBodyBold,
                     i == 0 ? "Today" : ui::weekday_short(day.weekday), ui::Align::center);
        const ui::Icon glyph = condition_icon(day.weather_code, true, kForecastIconScale);
        content.icon(cx - glyph.size / 2, r.y + kIconTop, glyph);
        content.text_fit(cx, r.y + kDescriptionBaseline, cell.w - 2 * kCellPadding,
                         ui::font::kCaption, weather_description(static_cast<int>(day.weather_code)),
                         ui::Align::center);

        constexpr int kTempGap = 12;
        ui::draw_temperature(content, cx - kTempGap / 2, r.y + kTempsBaseline, ui::font::kBodyBold,
                             day.high, 0, ui::font::kBody, ui::Align::right);
        ui::draw_temperature(content, cx + kTempGap / 2, r.y + kTempsBaseline, ui::font::kBody,
                             day.low, 0, ui::font::kBody);

        if (day.precip_pct > 0 && day.precip_pct != kUnknownPct) {
            char rain[16];
            std::snprintf(rain, sizeof rain, "Rain %u%%", static_cast<unsigned>(day.precip_pct));
            content.text(cx, r.y + kRainBaseline, ui::font::kCaption, rain, ui::Align::center);
        }
    }
}

}  // namespace

void draw(const Model& model, const ui::Canvas& content, const ui::ViewContext&) {
    ui::Rect rest{};
    const ui::Rect top = ui::take_top(content.bounds(), kNowHeight, ui::style::kGap, &rest);
    draw_now(model, content, ui::column(top, 2, 0, ui::style::kGap));
    draw_details(model, content, ui::column(top, 2, 1, ui::style::kGap));
    draw_forecast(model, content, rest);
}

}  // namespace dashboards::weather
