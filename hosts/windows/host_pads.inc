// host_pads.inc: the focus navigation's ring, scrolls and keys (desktop_input.inc has what Linux
// shares), and XInput's gamepads. Part of host.cpp, which #includes it (one translation unit).

#include <xinput.h>

static Node *navParent(Node *node) { return parentNode(node); }
static bool navPoint(Node *node, double &x, double &y) { return frameOf(node, x, y); }
static void navWindow(double &w, double &h) {
    RECT client;
    GetClientRect(rootWindow, &client);
    w = client.right / scale;
    h = client.bottom / scale;
}
static double navScrolled(Node *node) { return node->scrollY; }
static double navScrollMost(Node *node) { return scrollMost(node); }
static void navScroll(Node *node, double to) {
    BOOL moves = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);
    if (clockOwned || !moves) scrollTo(node, to, true);
    else animate(node, 9, node->scrollY, to, nullptr, 200, 1);
}
static void navSay(const std::string &label) { announce(wide(label.c_str())); }

#include "../desktop_input.inc"

static std::string ringLabel(Node *node) {
    return narrow((!node->label.empty() ? node->label : !node->text.empty() ? node->text : node->placeholder).c_str());
}

// ---- the ring ----

// A window of its own over all the others, clear but for the ring: a child window would cover
// what its parent draws beside it. The pointer goes through it.
static HWND ringWindow;
static LRESULT CALLBACK ringProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) { ValidateRect(hwnd, nullptr); return 0; }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// The ring around its element where it shows now: moved, scaled and scrolled, and cut by the
// scrolls it is in.
static void placeRing(void) {
    Node *node = ringNode();
    double x, y;
    bool shown = node && node->hwnd && frameOf(node, x, y);
    for (Node *up = node; shown && up; up = parentNode(up)) if (YGNodeStyleGetDisplay(up->yoga) == YGDisplayNone) shown = false;
    if (!shown) { if (ringWindow) ShowWindow(ringWindow, SW_HIDE); return; }
    RECT area;
    GetClientRect(rootWindow, &area);
    for (Node *up = node; up; up = parentNode(up)) {
        double ux, uy;
        x += up->shownX + up->slideX;
        y += up->shownY;
        if (up == node || up->kind != 6 || !frameOf(up, ux, uy)) continue;
        RECT room = {px(ux), px(uy), px(ux + up->w), px(uy + up->h)};
        if (!IntersectRect(&area, &area, &room)) { if (ringWindow) ShowWindow(ringWindow, SW_HIDE); return; }
    }
    double grown = node->shownScale / 100, out = ringProps[0] + ringProps[2];
    double w = node->w * grown + 2 * out, h = node->h * grown + 2 * out;
    double left = x + node->w / 2 - w / 2, top = y + node->h / 2 - h / 2;
    RECT want = {px(left), px(top), px(left + w), px(top + h)}, box = want;
    if (!IntersectRect(&want, &want, &area)) { if (ringWindow) ShowWindow(ringWindow, SW_HIDE); return; }
    if (!ringWindow) {
        WNDCLASSEXW wc = {sizeof wc};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpfnWndProc = ringProc;
        wc.lpszClassName = L"EskiuUiRing";
        RegisterClassExW(&wc);
        ringWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                     0, 0, 0, 0, mainWindow, nullptr, wc.hInstance, nullptr);
    }
    int across = want.right - want.left, down = want.bottom - want.top;
    SetWindowPos(ringWindow, HWND_TOP, want.left, want.top, across, down, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // The same ring somewhere else is the same picture.
    static std::vector<LONG> last;
    std::vector<LONG> key = {box.left - want.left, box.top - want.top, box.right - box.left, box.bottom - box.top, across, down,
                             ringProps[0], ringProps[1], ringProps[3], (LONG)std::lround(scale * 100)};
    if (key == last) return;
    last = key;
    Sheet sheet(across, down);
    if (!sheet.bits) return;
    {
        Gdiplus::Bitmap picture(across, down, across * 4, PixelFormat32bppPARGB, (BYTE *)sheet.bits);
        Graphics g(&picture);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        float width = (float)px(ringProps[0]);
        Gdiplus::RectF line((float)key[0] + width / 2, (float)key[1] + width / 2, (float)key[2] - width, (float)key[3] - width);
        std::unique_ptr<Gdiplus::GraphicsPath> path(roundedPath(line, ringProps[3] > 0 ? (float)px(ringProps[3]) + width / 2 : 0));
        Gdiplus::Pen pen(colorOf(ringProps[1]), width);
        g.DrawPath(&pen, path.get());
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    present(ringWindow, sheet.hdc, across, down, 1, nullptr);
}

// ---- keys, touches and the pointer ----

// The button (src/elements/gamepad.esk's PadButton) a key stands for, or -1.
static int keyButton(WPARAM key) {
    switch (key) {
        case VK_UP: return 10;
        case VK_DOWN: return 11;
        case VK_LEFT: return 12;
        case VK_RIGHT: return 13;
        case VK_RETURN: return 0;
        case VK_ESCAPE: return 1;
        default: return -1;
    }
}

// Whether what has the keyboard keeps its keys: a text input, or something in a native view.
static bool keepsKeys(HWND hwnd) {
    wchar_t cls[16] = {};
    if (GetClassNameW(hwnd, cls, 16) && _wcsicmp(cls, L"Edit") == 0) return true;
    Node *node = owningNode(hwnd);
    return node && node->kind == 13;
}

// A message on its way to the app's windows: true when the navigation took it.
static bool watchInput(const MSG &msg) {
    if (msg.hwnd != mainWindow && !IsChild(mainWindow, msg.hwnd)) return false;
    if (msg.message == WM_MOUSEMOVE) {
        // What moves under a still pointer also counts as a move.
        static POINT last = {LONG_MIN, 0};
        if (last.x != LONG_MIN && (msg.pt.x != last.x || msg.pt.y != last.y) && !(GetMessageExtraInfo() & 0x80)) ui_dispatch_input_kind(1);
        last = msg.pt;
    } else if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN) {
        // The mouse messages Windows makes of a touch carry this signature.
        ui_dispatch_input_kind((GetMessageExtraInfo() & 0xFFFFFF80) == 0xFF515780 ? 0 : 1);
    } else if (msg.message == WM_KEYDOWN) {
        if (msg.wParam == VK_SHIFT || msg.wParam == VK_CONTROL || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_LWIN) < 0 ||
            GetKeyState(VK_RWIN) < 0 || keepsKeys(msg.hwnd)) return false;
        // Return and Escape held are one press. The key goes before its kind of input: with the
        // focus hidden it only shows it.
        static bool taken;
        int button = keyButton(msg.wParam);
        if (button < 0) taken = false;
        else if (!(msg.lParam & 0x40000000) || button >= 10) taken = ui_dispatch_key(button) != 0;
        ui_dispatch_input_kind(2);
        return taken;
    }
    return false;
}

// ---- gamepads ----

// XInput's four slots: whether a pad is in each, the buttons and the packet sent last. An empty
// slot is slow to ask, so they are looked at every 2 seconds, and a pad every frame, only while
// the app is in front.
static struct { bool on; unsigned down; DWORD packet; } slots[4];
static bool padsAwake;
static DWORD slotsLooked;
static const UINT kPadEvery = 15, kPadLook = 2000;

// In PadButton's order, without the triggers (6 and 7), which are axes.
static unsigned padButtons(WORD held) {
    static const WORD bits[16] = {XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_LEFT_SHOULDER,
        XINPUT_GAMEPAD_RIGHT_SHOULDER, 0, 0, XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_UP,
        XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_BACK};
    unsigned down = 0;
    for (int i = 0; i < 16; i++) if (held & bits[i]) down |= 1u << i;
    return down;
}
static float stick(SHORT value) { return std::max(-1.0f, value / 32767.0f); }

static void pollPads(bool quiet) {
    typedef DWORD(WINAPI * StateFn)(DWORD, XINPUT_STATE *);
    static StateFn ask = []() {
        HMODULE lib = LoadLibraryW(L"xinput1_4.dll");
        if (!lib) lib = LoadLibraryW(L"xinput9_1_0.dll");
        return lib ? (StateFn)(void *)GetProcAddress(lib, "XInputGetState") : nullptr;
    }();
    if (!ask) { KillTimer(mainWindow, kPadTimer); return; }
    bool any = false, look = quiet || GetTickCount() - slotsLooked >= kPadLook;
    if (look) slotsLooked = GetTickCount();
    for (DWORD i = 0; i < 4; i++) {
        auto &slot = slots[i];
        if (!slot.on && !look) continue;
        XINPUT_STATE state = {};
        bool on = ask(i, &state) == ERROR_SUCCESS, arrived = on && !slot.on;
        any = any || on;
        if (on != slot.on) {
            slot = {on, 0, 0};
            ui_dispatch_gamepad((int)i + 1, on ? 2 : 0, on);
        }
        if (!on || (state.dwPacketNumber == slot.packet && !arrived)) continue;
        slot.packet = state.dwPacketNumber;
        unsigned down = padButtons(state.Gamepad.wButtons), changed = down ^ slot.down;
        slot.down = down;
        // Back in front, or just connected, what is held already is no press.
        if (quiet || arrived) continue;
        for (int b = 0; b < 16; b++) if (changed >> b & 1) ui_dispatch_gamepad_button((int)i + 1, b, down >> b & 1);
        const XINPUT_GAMEPAD &pad = state.Gamepad;
        ui_dispatch_gamepad_axes((int)i + 1, stick(pad.sThumbLX), -stick(pad.sThumbLY), stick(pad.sThumbRX), -stick(pad.sThumbRY),
                                 pad.bLeftTrigger / 255.0f, pad.bRightTrigger / 255.0f);
    }
    SetTimer(mainWindow, kPadTimer, any ? kPadEvery : kPadLook, nullptr);
}

static void wakePads(bool awake) {
    if (padsAwake == awake) return;
    padsAwake = awake;
    if (awake) pollPads(true); else KillTimer(mainWindow, kPadTimer);
}
// The connected pads, to a core that just started.
static void reportPads(void) {
    for (auto &slot : slots) slot = {};
    if (padsAwake) pollPads(true);
}
