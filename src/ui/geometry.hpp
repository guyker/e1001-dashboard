#pragma once

namespace ui {

struct Rect {
    int x;
    int y;
    int w;
    int h;

    int right() const { return x + w; }
    int bottom() const { return y + h; }
    Rect inset(int d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Rect inset(int dx, int dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
};

// Splits `area` into `count` equal columns or rows separated by `gap`; `index` picks one.
// The last cell absorbs rounding so cells always fill the area exactly.
Rect column(Rect area, int count, int index, int gap);
Rect row(Rect area, int count, int index, int gap);

// Takes `size` pixels from the top/left of `area`; the remainder (after `gap`) is returned
// through `rest`.
Rect take_top(Rect area, int size, int gap, Rect* rest);
Rect take_left(Rect area, int size, int gap, Rect* rest);

}  // namespace ui
