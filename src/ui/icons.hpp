#pragma once

#include <cstddef>

#include "ui/canvas.hpp"

// Named Open Iconic glyphs. Codes come from the U8g2 font tables; the preview writes
// out/preview/system-icons.png with every entry of kIconCatalog for visual lookup.
// Weather has no snow, fog, or thunder glyph: pair the nearest icon with a text label.
namespace ui::icon {

enum class Set : unsigned char { app, arrow, check, embedded, thing, weather, www };

// Size multipliers available in U8g2: 1, 2, 4, 6, 8 (8 to 64 px).
Icon make(Set set, std::uint16_t code, int scale);

namespace code {
// weather
constexpr std::uint16_t kCloud = 0x40;
constexpr std::uint16_t kPartlyCloudy = 0x41;
constexpr std::uint16_t kMoon = 0x42;
constexpr std::uint16_t kRain = 0x43;
constexpr std::uint16_t kStar = 0x44;
constexpr std::uint16_t kSun = 0x45;
// embedded
constexpr std::uint16_t kBatteryEmpty = 0x40;
constexpr std::uint16_t kBell = 0x41;
constexpr std::uint16_t kGear = 0x42;
constexpr std::uint16_t kBolt = 0x43;
constexpr std::uint16_t kHome = 0x44;
constexpr std::uint16_t kWarning = 0x47;
constexpr std::uint16_t kBatteryFull = 0x49;
constexpr std::uint16_t kPower = 0x4E;
constexpr std::uint16_t kRefresh = 0x4F;
constexpr std::uint16_t kWifi = 0x50;
// app
constexpr std::uint16_t kCalendar = 0x42;
constexpr std::uint16_t kClock = 0x45;
constexpr std::uint16_t kTimer = 0x48;
// thing
constexpr std::uint16_t kDroplet = 0x48;
constexpr std::uint16_t kFlame = 0x4E;
// check
constexpr std::uint16_t kCheck = 0x40;
constexpr std::uint16_t kCheckCircle = 0x41;
constexpr std::uint16_t kCrossCircle = 0x42;
constexpr std::uint16_t kCross = 0x44;
// arrow
constexpr std::uint16_t kArrowDown = 0x40;
constexpr std::uint16_t kArrowLeft = 0x41;
constexpr std::uint16_t kArrowRight = 0x42;
constexpr std::uint16_t kArrowUp = 0x43;
constexpr std::uint16_t kChevronLeft = 0x51;
constexpr std::uint16_t kChevronRight = 0x52;
// www
constexpr std::uint16_t kNavigation = 0x46;
constexpr std::uint16_t kMapPin = 0x47;
}  // namespace code

struct CatalogEntry {
    const char* name;
    Set set;
    std::uint16_t code;
};

extern const CatalogEntry kCatalog[];
extern const std::size_t kCatalogSize;

}  // namespace ui::icon
