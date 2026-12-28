// desktop_input.inc: the focus navigation on Linux and Windows (docs/hosts.md): the ring's props
// (94 to 97), where an element is and a scroll moved to show one (command 14). Part of both
// hosts' host.cpp, through their host_pads.inc, which says how to reach a node (nav* functions),
// draws the ring (placeRing) and sends the pads and the keys.

// The element with the ring, its props by code from 94, and whether it just got there.
static int ringId;
static int ringProps[4];
static bool ringArrived;

static Node *ringNode(void) {
    auto found = nodes.find(ringId);
    return ringId && found != nodes.end() ? found->second : nullptr;
}

// Props 94 to 97; false for any other code.
static bool ringProp(Node *node, int code, int value) {
    if (code < 94 || code > 97) return false;
    if (code == 94 && !value) {
        if (ringId == node->id) ringId = 0;
        return true;
    }
    ringProps[code - 94] = value;
    if (code == 94 && ringId != node->id) { ringId = node->id; ringArrived = true; }
    return true;
}

// What a screen reader says of the element the ring got to: this focus is not the keyboard's.
static std::string ringLabel(Node *node);
static void placeRing(void);
static void sayRing(void) {
    if (!ringArrived) return;
    ringArrived = false;
    std::string label = ringLabel(ringNode());
    if (!label.empty()) navSay(label);
}

static bool overlap(double from, double size, double low, double high) { return from < high && from + size > low; }

extern "C" int ui_host_frame_of(int id, int *x, int *y, int *width, int *height) {
    auto found = nodes.find(id);
    Node *node = found == nodes.end() ? nullptr : found->second;
    if (!node || !node->yoga) return 0;
    double left, top, w, h;
    if (!navPoint(node, left, top)) return 0;
    *x = (int)std::lround(left);
    *y = (int)std::lround(top);
    *width = (int)std::lround(node->w);
    *height = (int)std::lround(node->h);
    int state = 1;
    for (Node *up = node; up; up = navParent(up)) {
        if (YGNodeStyleGetDisplay(up->yoga) == YGDisplayNone) return 0;
        double ux, uy;
        if (up == node || up->kind != 6 || !navPoint(up, ux, uy)) continue;
        if (!overlap(left, node->w, ux, ux + up->w) || !overlap(top, node->h, uy, uy + up->h)) state = 2;
    }
    navWindow(w, h);
    return state == 1 && (!overlap(left, node->w, 0, w) || !overlap(top, node->h, 0, h)) ? 0 : state;
}

// Command 14: the element to show and its margin, until the commit is laid out.
static int revealId;
static double revealMargin;
static void wantReveal(int id, int margin) { revealId = id; revealMargin = margin; }
static void revealWanted(void) {
    auto found = nodes.find(revealId);
    revealId = 0;
    if (found == nodes.end() || !found->second->yoga) return;
    Node *node = found->second;
    double x, y;
    if (!navPoint(node, x, y)) return;
    double top = y - revealMargin, bottom = y + node->h + revealMargin;
    double left = x - revealMargin, right = x + node->w + revealMargin;
    // Each scroll around it moves as little as it takes; the ones outside see it where the ones
    // inside leave it.
    for (Node *up = navParent(node); up; up = navParent(up)) {
        double ux, uy;
        if (up->kind != 6 || !navPoint(up, ux, uy)) continue;
        double before = up->sideways ? left - ux : top - uy;
        double after = up->sideways ? right - (ux + up->w) : bottom - (uy + up->h);
        double length = up->sideways ? right - left : bottom - top;
        double want = before < 0 || (after > 0 && length > scrollView(up)) ? before : std::max(after, 0.0);
        // The offset counts from the right in a sideways scroll laid out right to left.
        double sign = scrollFromRight(up) ? -1 : 1, from = up->scrolled;
        double to = std::max(0.0, std::min(scrollMost(up), from + sign * want));
        if (to == from) continue;
        navScroll(up, to);
        double by = (to - from) * sign;
        if (up->sideways) left -= by, right -= by; else top -= by, bottom -= by;
    }
}

// Command 15: the scrolls to move, until the commit is laid out.
struct ScrollWant { int id, to; bool animated; };
static std::vector<ScrollWant> scrollWants;
static void wantScroll(int id, int to, bool animated) { scrollWants.push_back({id, to, animated}); }
static void scrollWanted(void) {
    std::vector<ScrollWant> wants;
    wants.swap(scrollWants);
    for (const ScrollWant &want : wants) {
        auto found = nodes.find(want.id);
        if (found == nodes.end() || found->second->kind != 6) continue;
        double to = std::max(0.0, std::min(scrollMost(found->second), (double)want.to));
        if (want.animated) navScroll(found->second, to); else scrollJump(found->second, to);
    }
}

// A reload starts without any of it.
static void forgetInput(void) { ringId = revealId = 0; scrollWants.clear(); }

// What the navigation draws of a commit, once it is laid out.
static void settleInput(void) {
    if (!scrollWants.empty()) scrollWanted();
    if (revealId) revealWanted();
    placeRing();
    if (ringNode()) sayRing();
}
