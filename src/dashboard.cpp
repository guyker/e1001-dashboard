#include "dashboard.hpp"

#include <clib/u8g2.h>

namespace dashboard {
namespace {

constexpr int tileSize = 8;
constexpr int margin = 24;
constexpr int gap = 16;
constexpr int halfWidth = (width - 2 * margin - gap) / 2;

static_assert(width % tileSize == 0 && height % tileSize == 0,
              "U8g2 requires whole tiles");

std::uint8_t frameDisplay(u8x8_t* display, std::uint8_t message, std::uint8_t, void*) {
    static const auto geometry = [] {
        u8x8_display_info_t info{};
        info.tile_width = width / tileSize;
        info.tile_height = height / tileSize;
        info.pixel_width = width;
        info.pixel_height = height;
        return info;
    }();
    if (message != U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        return 0;
    }
    u8x8_d_helper_display_setup_memory(display, &geometry);
    return 1;
}

void text(u8g2_t& canvas, int x, int baseline, const std::uint8_t* font, const char* value) {
    u8g2_SetFont(&canvas, font);
    u8g2_DrawStr(&canvas, x, baseline, value);
}

void card(u8g2_t& canvas, int x, int y, int w, const char* label,
          const char* value, const char* detail) {
    constexpr int cardHeight = 138;
    constexpr int inset = 16;
    u8g2_DrawFrame(&canvas, x, y, w, cardHeight);
    u8g2_SetClipWindow(&canvas, x + inset, y + 1, x + w - inset, y + cardHeight - 1);
    text(canvas, x + inset, y + 29, u8g2_font_helvB12_tr, label);
    text(canvas, x + inset, y + 77, u8g2_font_helvB24_tr, value);
    text(canvas, x + inset, y + 114, u8g2_font_helvR14_tr, detail);
    u8g2_SetMaxClipWindow(&canvas);
}

}  // namespace

const DashboardData sampleData = {
    "21 C", "Partly cloudy / High 24 C",
    "09:30", "Project check-in / 30 min",
    "All systems normal", "Example status / No live connection",
};

void render(const DashboardData& data, Frame& frame) {
    u8g2_t canvas{};
    u8g2_SetupDisplay(&canvas, frameDisplay, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(&canvas, frame.data(), height / tileSize,
                    u8g2_ll_hvline_horizontal_right_lsb, U8G2_R0);
    u8g2_ClearBuffer(&canvas);
    u8g2_SetFontMode(&canvas, 1);

    u8g2_DrawBox(&canvas, 0, 0, width, 88);
    u8g2_SetDrawColor(&canvas, 0);
    text(canvas, margin, 59, u8g2_font_helvB24_tr, "Today at a glance");
    text(canvas, 614, 53, u8g2_font_helvB12_tr, "E1001 / DEMO");
    u8g2_SetDrawColor(&canvas, 1);

    card(canvas, margin, 108, halfWidth, "WEATHER", data.temperature, data.forecast);
    card(canvas, margin + halfWidth + gap, 108, halfWidth, "NEXT EVENT",
         data.nextEvent, data.eventDetail);
    card(canvas, margin, 262, width - 2 * margin, "SYSTEM",
         data.systemStatus, data.systemDetail);

    u8g2_DrawHLine(&canvas, margin, 425, width - 2 * margin);
    text(canvas, margin, 454, u8g2_font_helvR12_tr,
         "Sample data only  /  reTerminal E1001  /  800 x 480");
}

}  // namespace dashboard
