#include "dashboard.hpp"

#include <clib/u8g2.h>

namespace dashboard {
namespace {

constexpr int kTileSize = 8;
constexpr int kMargin = 24;
constexpr int kGap = 16;
constexpr int kHalfWidth = (kWidth - 2 * kMargin - kGap) / 2;

static_assert(kWidth % kTileSize == 0 && kHeight % kTileSize == 0,
              "U8g2 requires whole tiles");

std::uint8_t frame_display(u8x8_t* display, std::uint8_t message, std::uint8_t, void*) {
    static const auto geometry = [] {
        u8x8_display_info_t info{};
        info.tile_width = kWidth / kTileSize;
        info.tile_height = kHeight / kTileSize;
        info.pixel_width = kWidth;
        info.pixel_height = kHeight;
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
    constexpr int kCardHeight = 138;
    constexpr int kInset = 16;
    u8g2_DrawFrame(&canvas, x, y, w, kCardHeight);
    u8g2_SetClipWindow(&canvas, x + kInset, y + 1, x + w - kInset, y + kCardHeight - 1);
    text(canvas, x + kInset, y + 29, u8g2_font_helvB12_tr, label);
    text(canvas, x + kInset, y + 77, u8g2_font_helvB24_tr, value);
    text(canvas, x + kInset, y + 114, u8g2_font_helvR14_tr, detail);
    u8g2_SetMaxClipWindow(&canvas);
}

}  // namespace

const DashboardData kSampleData = {
    "21 C", "Partly cloudy / High 24 C",
    "09:30", "Project check-in / 30 min",
    "All systems normal", "Example status / No live connection",
};

void render(const DashboardData& data, Frame& frame) {
    u8g2_t canvas{};
    u8g2_SetupDisplay(&canvas, frame_display, u8x8_dummy_cb, u8x8_dummy_cb, u8x8_dummy_cb);
    u8g2_SetupBuffer(&canvas, frame.data(), kHeight / kTileSize,
                    u8g2_ll_hvline_horizontal_right_lsb, U8G2_R0);
    u8g2_ClearBuffer(&canvas);
    u8g2_SetFontMode(&canvas, 1);

    u8g2_DrawBox(&canvas, 0, 0, kWidth, 88);
    u8g2_SetDrawColor(&canvas, 0);
    text(canvas, kMargin, 59, u8g2_font_helvB24_tr, "Today at a glance");
    text(canvas, 614, 53, u8g2_font_helvB12_tr, "E1001 / DEMO");
    u8g2_SetDrawColor(&canvas, 1);

    card(canvas, kMargin, 108, kHalfWidth, "WEATHER", data.temperature, data.forecast);
    card(canvas, kMargin + kHalfWidth + kGap, 108, kHalfWidth, "NEXT EVENT",
         data.next_event, data.event_detail);
    card(canvas, kMargin, 262, kWidth - 2 * kMargin, "SYSTEM",
         data.system_status, data.system_detail);

    u8g2_DrawHLine(&canvas, kMargin, 425, kWidth - 2 * kMargin);
    text(canvas, kMargin, 454, u8g2_font_helvR12_tr,
         "Sample data only  /  reTerminal E1001  /  800 x 480");
}

}  // namespace dashboard
