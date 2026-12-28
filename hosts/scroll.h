// What the native hosts compute of a scroll (kind 6) alike: its content's size over Yoga, and
// the places prop 99 stops it at. Header-only C++, next to layout.h. An offset is counted from
// the scroll's start: the right edge of a sideways one (prop 98) laid out right to left.
#ifndef UI_SCROLL_H
#define UI_SCROLL_H
#include <yoga/Yoga.h>
#include <algorithm>
#include <cmath>

// The content's size, to its lowest (or furthest) child and the padding after it, never less
// than the scroll; and how far right its children go: Yoga lays a sideways one out right to
// left from the scroll's right edge, past its left one, where nothing scrolls to.
struct UiScrollSize { float width, height, shift; };
static inline UiScrollSize ui_scroll_size(YGNodeRef yoga, bool sideways, bool rtl) {
    UiScrollSize size = {YGNodeLayoutGetWidth(yoga), YGNodeLayoutGetHeight(yoga), 0};
    float view = sideways ? size.width : size.height, end = 0;
    for (size_t i = 0; i < YGNodeGetChildCount(yoga); ++i) {
        YGNodeRef child = YGNodeGetChild(yoga, i);
        if (YGNodeStyleGetDisplay(child) == YGDisplayNone) continue;
        float left = YGNodeLayoutGetLeft(child), top = YGNodeLayoutGetTop(child);
        end = std::max(end, !sideways ? top + YGNodeLayoutGetHeight(child)
                            : rtl ? view - left : left + YGNodeLayoutGetWidth(child));
    }
    end = std::max(view, end + YGNodeLayoutGetPadding(yoga, !sideways ? YGEdgeBottom : rtl ? YGEdgeLeft : YGEdgeRight));
    if (sideways) size.width = end; else size.height = end;
    if (sideways && rtl) size.shift = end - view;
    return size;
}

// The stop closest to `at`: multiples of `snap` points (-1: of the scroll's own length) and the
// end of the content.
static inline double ui_scroll_stop(double at, int snap, double viewport, double most) {
    double step = snap < 0 ? viewport : snap;
    if (step <= 0 || most <= 0) return at;
    double stop = std::min(most, std::max(0.0, std::round(at / step) * step));
    return std::fabs(most - at) < std::fabs(stop - at) ? most : stop;
}
#endif
