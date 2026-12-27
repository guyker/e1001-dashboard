#pragma once

#include "ui/canvas.hpp"

// The design tokens every screen uses. Change a value here, not in a dashboard.
namespace ui::style {

constexpr int kTopBarHeight = 48;
constexpr int kMargin = 16;      // content area inset from the screen edges and top bar
constexpr int kGap = 16;         // between cards
constexpr int kStep = 8;         // spacing unit inside cards
constexpr int kCardRadius = 10;
constexpr int kCardBorder = 2;
constexpr int kCardPadding = 16;

// Content area below the top bar, in screen coordinates.
constexpr Rect kContent{kMargin, kTopBarHeight + kMargin, kScreenWidth - 2 * kMargin,
                        kScreenHeight - kTopBarHeight - 2 * kMargin};

}  // namespace ui::style

namespace ui::font {

// Text roles (U8g2 Helvetica, transparent reduced sets: ASCII 32..127 only).
inline const Font kCaption = u8g2_font_helvR12_tr;  // detail lines, minimum text size
inline const Font kLabel = u8g2_font_helvB12_tr;    // uppercase card labels
inline const Font kBody = u8g2_font_helvR14_tr;
inline const Font kBodyBold = u8g2_font_helvB14_tr;
inline const Font kTitle = u8g2_font_helvB18_tr;    // top bar title, card headlines
inline const Font kValue = u8g2_font_helvB24_tr;    // primary text values

// Number roles (digits and ": . , - +" only; draw units with a text font).
inline const Font kNumberS = u8g2_font_logisoso32_tn;
inline const Font kNumberM = u8g2_font_logisoso46_tn;
inline const Font kNumberL = u8g2_font_logisoso62_tn;
inline const Font kNumberXl = u8g2_font_logisoso92_tn;

}  // namespace ui::font
