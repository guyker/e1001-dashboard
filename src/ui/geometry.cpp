#include "ui/geometry.hpp"

namespace ui {
namespace {

void split(int start, int length, int count, int index, int gap, int* out_start, int* out_length) {
    const int cell = (length - gap * (count - 1)) / count;
    *out_start = start + index * (cell + gap);
    *out_length = index == count - 1 ? start + length - *out_start : cell;
}

}  // namespace

Rect column(Rect area, int count, int index, int gap) {
    Rect r = area;
    split(area.x, area.w, count, index, gap, &r.x, &r.w);
    return r;
}

Rect row(Rect area, int count, int index, int gap) {
    Rect r = area;
    split(area.y, area.h, count, index, gap, &r.y, &r.h);
    return r;
}

Rect take_top(Rect area, int size, int gap, Rect* rest) {
    if (rest != nullptr) {
        *rest = {area.x, area.y + size + gap, area.w, area.h - size - gap};
    }
    return {area.x, area.y, area.w, size};
}

Rect take_left(Rect area, int size, int gap, Rect* rest) {
    if (rest != nullptr) {
        *rest = {area.x + size + gap, area.y, area.w - size - gap, area.h};
    }
    return {area.x, area.y, size, area.h};
}

}  // namespace ui
