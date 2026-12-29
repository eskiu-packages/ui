// host_gestures.inc: pinches (prop 108) and double taps (109) on Windows (part of host.cpp).

// A pinch under way on a node: from two fingers on a touch screen, or Ctrl with
// the wheel, which is also how Windows reports a precision touchpad's pinch, and which ends
// when the wheel rests.
static struct {
    int id = 0;
    double scale = 1, turn = 0, reach = 0, angle = 0, x = 0, y = 0;
    bool touch = false;
} pinching;

static void pinchSend(int phase) {
    auto found = nodes.find(pinching.id);
    if (found == nodes.end()) return;
    ui_dispatch_pinch(pinching.id, found->second->generation, phase, (int)std::lround(pinching.scale * 1000), (int)std::lround(pinching.turn * 100),
                      (int)std::lround(pinching.x), (int)std::lround(pinching.y));
}
static void pinchEnd(bool cancelled) {
    if (!pinching.id) return;
    KillTimer(mainWindow, kPinchTimer);
    pinchSend(cancelled ? 3 : 2);
    pinching.id = 0;
}
// The node's box in the window as laid out: a transform moves only its picture.
static void nodePoint(Node *node, POINT screen, double *x, double *y) {
    ScreenToClient(node->hwnd, &screen);
    *x = screen.x / scale;
    *y = screen.y / scale;
}
static void pinchAt(Node *node, POINT screen) {
    if (pinching.id != node->id) {
        pinchEnd(true);
        // It takes over from a drag or a press under way.
        gestureDrop();
        pinching = {};
        pinching.id = node->id;
        nodePoint(node, screen, &pinching.x, &pinching.y);
        pinchSend(0);
    } else nodePoint(node, screen, &pinching.x, &pinching.y);
}
static Node *pinchNode(HWND hwnd) {
    return findUp(owningNode(hwnd), [](Node *n) { return n->pinchListening; });
}

// Ctrl with the wheel over a node that listens; false when none does.
static bool pinchWheel(HWND hwnd, WPARAM wParam, LPARAM lParam) {
    Node *node = GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL ? pinchNode(hwnd) : nullptr;
    if (!node) return false;
    pinchAt(node, POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
    pinching.scale *= std::exp((double)GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA * 0.2);
    SetTimer(mainWindow, kPinchTimer, 200, nullptr);
    pinchSend(1);
    return true;
}

// The fingers on the screen: which node with a pinch handler each came down on, and where it is.
struct Finger { int id; POINT at; };
static std::map<UINT32, Finger> fingers;

// WM_POINTERDOWN, WM_POINTERUPDATE, WM_POINTERUP and the loss of a pointer, on any node's
// window; the message still goes on to Windows. WM_GESTURE is no use here: it tells a zoom or a
// rotation, whichever it saw first, and never both.
static void pinchPointer(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    UINT32 pointer = GET_POINTERID_WPARAM(wParam);
    auto held = fingers.find(pointer);
    if (msg == WM_POINTERDOWN) {
        POINTER_INPUT_TYPE type = PT_POINTER;
        Node *node = pinchNode(hwnd);
        if (!node || !GetPointerType(pointer, &type) || type != PT_TOUCH) return;
        fingers[pointer] = {node->id, {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}};
    } else if (held == fingers.end()) {
        return;
    } else if (msg == WM_POINTERUPDATE) {
        held->second.at = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    } else {
        bool pinched = pinching.touch && pinching.id == held->second.id;
        fingers.erase(held);
        if (pinched) pinchEnd(msg != WM_POINTERUP);
        return;
    }
    int id = fingers[pointer].id;
    const Finger *pair[2] = {};
    int found = 0;
    for (auto &entry : fingers) if (entry.second.id == id && found < 2) pair[found++] = &entry.second;
    auto node = nodes.find(id);
    if (found < 2 || node == nodes.end()) return;
    double dx = pair[1]->at.x - pair[0]->at.x, dy = pair[1]->at.y - pair[0]->at.y;
    double reach = std::max(1.0, std::hypot(dx, dy)), angle = std::atan2(dy, dx) * 180 / 3.14159265358979;
    POINT middle = {(pair[0]->at.x + pair[1]->at.x) / 2, (pair[0]->at.y + pair[1]->at.y) / 2};
    if (pinching.id != id || !pinching.touch) {
        // Once a finger has gone, what the others do is not a new pinch.
        if (msg != WM_POINTERDOWN) return;
        pinchEnd(true);
        pinchAt(node->second, middle);
        pinching.touch = true;
        pinching.reach = reach;
        pinching.angle = angle;
        return;
    }
    pinchAt(node->second, middle);
    pinching.scale = reach / pinching.reach;
    // The angle goes on past half a turn instead of jumping to the other side.
    double turn = angle - pinching.angle;
    pinching.turn = turn - std::round((turn - pinching.turn) / 360) * 360;
    pinchSend(1);
}
// WM_GESTURE on a node that listens is a pinch's, already told: nothing inside it scrolls or zooms.
static bool pinchGesture(HWND hwnd, LPARAM lParam) {
    if (!pinching.touch || !pinchNode(hwnd)) return false;
    CloseGestureInfoHandle((HGESTUREINFO)lParam);
    return true;
}

// A click that ended on a node with a double tap handler at or above it: the second one close
// in time and place is reported. Each is still a press.
static void tapEnded(Node *node, POINT screen) {
    static int lastId = 0;
    static POINT last = {};
    static double lastTime = 0;
    node = findUp(node, [](Node *n) { return n->twiceListening; });
    if (!node) { lastId = 0; return; }
    double now = nowMs();
    bool second = lastId == node->id && now - lastTime < GetDoubleClickTime() && std::hypot(screen.x - last.x, screen.y - last.y) < 30 * scale;
    lastId = second ? 0 : node->id;
    last = screen; lastTime = now;
    if (!second) return;
    double x, y;
    nodePoint(node, screen, &x, &y);
    ui_dispatch_double_tap(node->id, node->generation, (int)std::lround(x), (int)std::lround(y));
}
