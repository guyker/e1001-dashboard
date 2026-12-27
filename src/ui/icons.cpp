#include "ui/icons.hpp"

namespace ui::icon {
namespace {

struct SetFonts {
    Font x1;
    Font x2;
    Font x4;
    Font x6;
    Font x8;
};

#define E1001_ICON_SET(name)                                                          \
    SetFonts {                                                                        \
        u8g2_font_open_iconic_##name##_1x_t, u8g2_font_open_iconic_##name##_2x_t,     \
            u8g2_font_open_iconic_##name##_4x_t, u8g2_font_open_iconic_##name##_6x_t, \
            u8g2_font_open_iconic_##name##_8x_t                                       \
    }

SetFonts fonts_for(Set set) {
    switch (set) {
        case Set::app: return E1001_ICON_SET(app);
        case Set::arrow: return E1001_ICON_SET(arrow);
        case Set::check: return E1001_ICON_SET(check);
        case Set::embedded: return E1001_ICON_SET(embedded);
        case Set::thing: return E1001_ICON_SET(thing);
        case Set::weather: return E1001_ICON_SET(weather);
        case Set::www: return E1001_ICON_SET(www);
    }
    return E1001_ICON_SET(embedded);
}

#undef E1001_ICON_SET

}  // namespace

Icon make(Set set, std::uint16_t code, int scale) {
    const SetFonts fonts = fonts_for(set);
    switch (scale) {
        case 1: return {fonts.x1, code, 8};
        case 2: return {fonts.x2, code, 16};
        case 4: return {fonts.x4, code, 32};
        case 6: return {fonts.x6, code, 48};
        default: return {fonts.x8, code, 64};
    }
}

const CatalogEntry kCatalog[] = {
    {"cloud", Set::weather, code::kCloud},
    {"partly_cloudy", Set::weather, code::kPartlyCloudy},
    {"moon", Set::weather, code::kMoon},
    {"rain", Set::weather, code::kRain},
    {"star", Set::weather, code::kStar},
    {"sun", Set::weather, code::kSun},
    {"battery_empty", Set::embedded, code::kBatteryEmpty},
    {"bell", Set::embedded, code::kBell},
    {"gear", Set::embedded, code::kGear},
    {"bolt", Set::embedded, code::kBolt},
    {"home", Set::embedded, code::kHome},
    {"warning", Set::embedded, code::kWarning},
    {"battery_full", Set::embedded, code::kBatteryFull},
    {"power", Set::embedded, code::kPower},
    {"refresh", Set::embedded, code::kRefresh},
    {"wifi", Set::embedded, code::kWifi},
    {"calendar", Set::app, code::kCalendar},
    {"clock", Set::app, code::kClock},
    {"timer", Set::app, code::kTimer},
    {"droplet", Set::thing, code::kDroplet},
    {"flame", Set::thing, code::kFlame},
    {"check", Set::check, code::kCheck},
    {"check_circle", Set::check, code::kCheckCircle},
    {"cross_circle", Set::check, code::kCrossCircle},
    {"cross", Set::check, code::kCross},
    {"arrow_down", Set::arrow, code::kArrowDown},
    {"arrow_left", Set::arrow, code::kArrowLeft},
    {"arrow_right", Set::arrow, code::kArrowRight},
    {"arrow_up", Set::arrow, code::kArrowUp},
    {"chevron_left", Set::arrow, code::kChevronLeft},
    {"chevron_right", Set::arrow, code::kChevronRight},
    {"navigation", Set::www, code::kNavigation},
    {"map_pin", Set::www, code::kMapPin},
};

const std::size_t kCatalogSize = sizeof(kCatalog) / sizeof(kCatalog[0]);

}  // namespace ui::icon
