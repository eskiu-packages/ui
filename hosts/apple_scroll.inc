// apple_scroll.inc: scrolls (kind 6) on UIKit and AppKit: which way one goes (prop 98), the
// places it stops at (99), its bar (100), where it is and moving it (command 15). Part of both
// hosts' host.mm, which #include it before their layout. Offsets are counted from the start
// (scroll.h).
#include "scroll.h"

// Whether a move may take time: not while the driver has the clock, nor with reduced motion.
static bool scrollAnimates(void);

struct UiScrollSpan { CGFloat at, most, viewport, content; };

static bool scrollFromRight(UiHostNode *node) {
#if TARGET_OS_IPHONE
    return node.sideways && layoutRTL;
#else
    return node.sideways && ui_layout_rtl();
#endif
}

static UiScrollSpan scrollSpan(UiHostNode *node) {
    CGSize content, view;
    CGPoint at;
#if TARGET_OS_IPHONE
    UIScrollView *scroll = (UIScrollView *)node.view;
    content = scroll.contentSize;
    view = scroll.bounds.size;
    at = scroll.contentOffset;
#else
    NSScrollView *scroll = (NSScrollView *)node.view;
    content = scroll.documentView.frame.size;
    view = scroll.contentView.bounds.size;
    at = scroll.contentView.bounds.origin;
#endif
    UiScrollSpan span;
    span.content = node.sideways ? content.width : content.height;
    span.viewport = node.sideways ? view.width : view.height;
    span.most = std::max<CGFloat>(0, span.content - span.viewport);
    span.at = node.sideways ? at.x : at.y;
    if (scrollFromRight(node)) span.at = span.most - span.at;
    return span;
}

// Moves the scroll to `to` points from its start, inside its content; where it ends.
static CGFloat scrollGo(UiHostNode *node, CGFloat to, bool animated) {
    UiScrollSpan span = scrollSpan(node);
    to = std::max<CGFloat>(0, std::min(span.most, to));
    CGFloat place = scrollFromRight(node) ? span.most - to : to;
    animated = animated && scrollAnimates();
#if TARGET_OS_IPHONE
    UIScrollView *scroll = (UIScrollView *)node.view;
    CGPoint at = scroll.contentOffset;
    [scroll setContentOffset:node.sideways ? CGPointMake(place, at.y) : CGPointMake(at.x, place) animated:animated];
#else
    NSScrollView *scroll = (NSScrollView *)node.view;
    NSClipView *clip = scroll.contentView;
    NSPoint at = clip.bounds.origin;
    at = node.sideways ? NSMakePoint(place, at.y) : NSMakePoint(at.x, place);
    if (animated) [clip.animator setBoundsOrigin:at]; else [clip scrollToPoint:at];
    [scroll reflectScrolledClipView:clip];
#endif
    return to;
}

static void scrollReport(UiHostNode *node) {
    UiScrollSpan span = scrollSpan(node);
    // Not while it is being laid out: a new frame can move it.
    if (span.viewport == node.laidViewport && span.content == node.laidContent) node.scrolledTo = span.at;
    if (!node.listening) return;
    node.reportedViewport = span.viewport;
    node.reportedContent = span.content;
    ui_dispatch_scroll(node.nodeId, node.generation, (int)std::lround(span.at), (int)std::lround(span.viewport),
                       (int)std::lround(span.content));
}

// The scroll and what is in it are laid out: its content's size, and the app told of its
// lengths when they changed.
static void scrollSized(UiHostNode *node, YGNodeRef yoga) {
    UiScrollSize size = ui_scroll_size(yoga, node.sideways, scrollFromRight(node));
#if TARGET_OS_IPHONE
    ((UIScrollView *)node.view).contentSize = CGSizeMake(size.width, size.height);
#else
    [((NSScrollView *)node.view).documentView setFrameSize:NSMakeSize(size.width, size.height)];
#endif
    // From the right, what grows does it before the place shown.
    UiScrollSpan span = scrollSpan(node);
    if (scrollFromRight(node) && (span.content != node.laidContent || span.viewport != node.laidViewport)) {
        scrollGo(node, node.scrolledTo, false);
        span = scrollSpan(node);
    }
    node.laidContent = span.content;
    node.laidViewport = span.viewport;
    node.scrolledTo = span.at;
    if (span.viewport != node.reportedViewport || span.content != node.reportedContent) scrollReport(node);
}

// Props 98 to 100; false for any other code.
static bool scrollProp(UiHostNode *node, int code, int value) {
    if (code < 98 || code > 100) return false;
    if (code == 98) {
        node.sideways = value != 0;
        YGNodeStyleSetFlexDirection(node.yoga, value ? YGFlexDirectionRow : YGFlexDirectionColumn);
    } else if (code == 99) node.snap = value;
    else node.hidesBar = value != 0;
#if TARGET_OS_IPHONE
    UIScrollView *scroll = (UIScrollView *)node.view;
    scroll.showsHorizontalScrollIndicator = scroll.showsVerticalScrollIndicator = !node.hidesBar;
    scroll.pagingEnabled = node.snap < 0;
    scroll.decelerationRate = node.snap > 0 ? UIScrollViewDecelerationRateFast : UIScrollViewDecelerationRateNormal;
#else
    NSScrollView *scroll = (NSScrollView *)node.view;
    scroll.hasVerticalScroller = !node.sideways && !node.hidesBar;
    scroll.hasHorizontalScroller = node.sideways && !node.hidesBar;
#endif
    return true;
}

// Command 15: the scrolls to move, until the commit is laid out.
struct UiScrollMove { int id; int to; bool animated; };
static std::vector<UiScrollMove> scrollMoves;
static void wantScroll(int id, int to, bool animated) { scrollMoves.push_back({id, to, animated}); }
static void scrollWanted(void) {
    std::vector<UiScrollMove> moves;
    moves.swap(scrollMoves);
    for (const UiScrollMove &move : moves) {
        UiHostNode *node = nodes[@(move.id)];
        if (node.kind == 6) scrollGo(node, move.to, move.animated);
    }
}
