// desktop_scroll.inc: scrolls (kind 6) on Linux and Windows: which way one goes (prop 98), the
// places it stops at (99), its bar (100), what the app hears and moving it (command 15). Part of
// both hosts' host.cpp, which #include it before their layout and give the functions declared
// here. Offsets are counted from the start (scroll.h): Node's scrolled, and contentLength its
// content's size along the way it goes.
#include "scroll.h"

// Moves it there over time, or at once without animations; its way and its bar changed; whether
// it has to stay where it is (the driver has the clock, a button is down on its bar).
static void navScroll(Node *node, double to);
static void scrollTurned(Node *node);
static bool scrollHeld(void);

static bool scrollFromRight(Node *node) { return node->sideways && ui_layout_rtl(); }
static double scrollView(Node *node) { return node->sideways ? node->w : node->h; }
static double scrollMost(Node *node) { return std::max(0.0, node->contentLength - scrollView(node)); }
// How much of the content is past its left or top edge.
static double scrollPlace(Node *node) { return scrollFromRight(node) ? scrollMost(node) - node->scrolled : node->scrolled; }
// From a place in a scroll's content to one in the scroll.
static void scrolledPoint(Node *node, double &x, double &y) {
    if (node->kind != 6) return;
    if (node->sideways) x -= scrollPlace(node); else y -= scrollPlace(node);
}

static void scrollReport(Node *node) {
    if (!node->listening) return;
    node->reportedViewport = scrollView(node);
    node->reportedContent = node->contentLength;
    ui_dispatch_scroll(node->id, node->generation, (int)std::lround(node->scrolled), (int)std::lround(node->reportedViewport),
                       (int)std::lround(node->reportedContent));
}
// Laid out: the app hears its lengths when they changed.
static void scrollLaid(Node *node) {
    if (scrollView(node) != node->reportedViewport || node->contentLength != node->reportedContent) scrollReport(node);
}

// Props 98 to 100; false for any other code.
static bool scrollProp(Node *node, int code, int value) {
    if (code < 98 || code > 100) return false;
    if (code == 98) {
        node->sideways = value != 0;
        YGNodeStyleSetFlexDirection(node->yoga, value ? YGFlexDirectionRow : YGFlexDirectionColumn);
    } else if (code == 99) node->snap = value;
    else node->hidesBar = value != 0;
    if (code != 99) scrollTurned(node);
    return true;
}

// Neither toolkit has stops: once it is still (kScrollStill ms), a scroll goes to its closest
// one. False while it has to wait.
static const int kScrollStill = 150;
static bool scrollStop(Node *node) {
    if (!node->snap) return true;
    if (scrollHeld()) return false;
    double to = ui_scroll_stop(node->scrolled, node->snap, scrollView(node), scrollMost(node));
    if (std::fabs(to - node->scrolled) >= 1) navScroll(node, to);
    return true;
}
