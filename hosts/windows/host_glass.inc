// host_glass.inc: views over others (docs/hosts.md). A child window is opaque, so what an
// element leaves clear would show a plain color and not what is under it: a native view (a
// scene, a camera, a video), another element, a gradient. The topmost windows there become
// layered ones instead: the host draws each with all that is in it into a bitmap with alpha,
// which the compositor puts over the rest. The windows inside stay, unseen, and take the
// pointer, the focus and accessibility as always; a clear pixel lets the pointer through. Part
// of host.cpp, which #includes it (one translation unit).

struct Glass {
    HDC hdc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ old = nullptr;
    uint32_t *bits = nullptr;
    int w = 0, h = 0;
    // What to draw again, and whether only its opacity changed.
    RECT dirty = {};
    bool push = false;
    // Its shadow, and its picture while it is scaled or turned: a window right under it.
    HWND aura = nullptr;
    std::vector<double> auraKey;
};
static std::map<HWND, Glass> glasses;
static const wchar_t *kAuraClass = L"EskiuUiAura";

static HWND glassRoot(HWND hwnd) {
    if (glasses.empty()) return nullptr;
    for (HWND at = hwnd; at && at != mainWindow; at = GetParent(at)) if (glasses.count(at)) return at;
    return nullptr;
}
static bool isGlass(HWND hwnd) { return !glasses.empty() && glasses.count(hwnd) > 0; }

static bool glassPosted;
static void glassLater() {
    if (glassPosted) return;
    glassPosted = true;
    PostMessageW(mainWindow, WM_UI_GLASS, 0, 0);
}

// ---- what to draw again ----

// The box a scaled or turned picture is within, in its parent's client area: its diagonal
// around its center.
static RECT reachOf(Node *node) {
    Gdiplus::RectF box = boxOf(node);
    double reach = std::hypot(box.Width, box.Height) / 2 * std::max(1.0, node->shownScale / 100) + px(node->shadow) * 2 + 2;
    double cx = box.X + box.Width / 2, cy = box.Y + box.Height / 2;
    return {(LONG)(cx - reach), (LONG)(cy - reach), (LONG)(cx + reach), (LONG)(cy + reach)};
}

// `rect` of `hwnd`'s client area, or all of the window with its shadow.
static void glassDirty(HWND hwnd, const RECT *rect) {
    HWND root = glassRoot(hwnd);
    if (!root) return;
    RECT r;
    HWND at = hwnd;
    if (rect) r = *rect;
    else {
        GetWindowRect(hwnd, &r);
        MapWindowPoints(nullptr, hwnd, (POINT *)&r, 2);
        Node *node = nodeOf(hwnd);
        if (node && node->shadow) InflateRect(&r, px(node->shadow) * 2 + 2, px(node->shadow) * 2 + 2);
    }
    for (; at != root; at = GetParent(at)) {
        Node *node = nodeOf(at);
        if (node && transformed(node)) r = reachOf(node);
        else MapWindowPoints(at, GetParent(at), (POINT *)&r, 2);
    }
    Glass &glass = glasses[root];
    UnionRect(&glass.dirty, &glass.dirty, &r);
    glassLater();
}

// A window in glass asked to paint: its part of the picture is drawn again. False when it is
// not in glass and paints as always.
static bool glassPaint(HWND hwnd) {
    if (!glassRoot(hwnd)) return false;
    RECT r;
    if (GetUpdateRect(hwnd, &r, FALSE)) glassDirty(hwnd, &r);
    ValidateRect(hwnd, nullptr);
    return true;
}

// A layout asks every window to paint, as what is behind one may have changed. In glass nothing
// is behind but the native view, so only what asked before counts.
static BOOL CALLBACK glassCollect(HWND hwnd, LPARAM) { glassPaint(hwnd); return TRUE; }
static void glassBeforeRedraw() {
    for (auto &entry : std::map<HWND, Glass>(glasses)) { glassPaint(entry.first); EnumChildWindows(entry.first, glassCollect, 0); }
}
static void glassAfterRedraw() {
    for (auto &entry : glasses) RedrawWindow(entry.first, nullptr, nullptr, RDW_VALIDATE | RDW_ALLCHILDREN);
    glassLater();
}
static void glassAllDirty() { for (auto &entry : std::map<HWND, Glass>(glasses)) glassDirty(entry.first); }

// An opacity in glass is drawn with it; the root's goes to the compositor.
static bool glassOpacity(Node *node) {
    HWND root = glassRoot(node->hwnd);
    if (!root) return false;
    if (root == node->hwnd) { glasses[root].push = true; glassLater(); }
    else glassDirty(node->hwnd);
    return true;
}

// ---- drawing ----

using Gdiplus::Graphics;

// A bitmap with alpha to draw GDI into.
struct Sheet {
    HDC hdc;
    HBITMAP bitmap;
    HGDIOBJ old;
    uint32_t *bits = nullptr;
    int w, h;
    Sheet(int width, int height) : w(width), h(height) {
        hdc = CreateCompatibleDC(nullptr);
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bitmap = CreateDIBSection(hdc, &info, DIB_RGB_COLORS, (void **)&bits, nullptr, 0);
        old = SelectObject(hdc, bitmap);
    }
    ~Sheet() {
        SelectObject(hdc, old);
        DeleteObject(bitmap);
        DeleteDC(hdc);
    }
    Sheet(const Sheet &) = delete;
    Sheet &operator=(const Sheet &) = delete;
    void draw(Graphics &g, int x, int y) {
        GdiFlush();
        Gdiplus::Bitmap picture(w, h, w * 4, PixelFormat32bppPARGB, (BYTE *)bits);
        g.DrawImage(&picture, Gdiplus::Rect(x, y, w, h), 0, 0, w, h, Gdiplus::UnitPixel);
    }
};

// The part of `w` by `h` that is drawn now.
static bool shownPart(Graphics &g, int w, int h, RECT &part) {
    Gdiplus::Rect clip;
    if (g.GetVisibleClipBounds(&clip) != Gdiplus::Ok) return false;
    part = {std::max(0, clip.X - 1), std::max(0, clip.Y - 1), std::min(w, clip.X + clip.Width + 1), std::min(h, clip.Y + clip.Height + 1)};
    return part.right > part.left && part.bottom > part.top;
}

// Text as GDI lays it out everywhere else, white on black: how white a pixel is, is how much
// of the color it takes.
template <class F>
static void glassInk(Graphics &g, int w, int h, int color, F ink) {
    RECT part;
    if (!shownPart(g, w, h, part)) return;
    Sheet sheet(part.right - part.left, part.bottom - part.top);
    if (!sheet.bits) return;
    SetViewportOrgEx(sheet.hdc, -part.left, -part.top, nullptr);
    ink(sheet.hdc, RECT{0, 0, w, h});
    GdiFlush();
    uint32_t c = (uint32_t)color, alpha = c & 255;
    for (int i = 0, n = sheet.w * sheet.h; i < n; i++) {
        uint32_t p = sheet.bits[i];
        if (!(p & 0xffffff)) { sheet.bits[i] = 0; continue; }
        uint32_t a = ((p & 255) + ((p >> 8) & 255) + ((p >> 16) & 255)) / 3 * alpha / 255;
        sheet.bits[i] = a << 24 | ((c >> 24) * a / 255) << 16 | (((c >> 16) & 255) * a / 255) << 8 | ((c >> 8) & 255) * a / 255;
    }
    sheet.draw(g, part.left, part.top);
}

// A system control as it draws itself, over black and over white: where both agree it is
// opaque, and where they do not what is behind shows.
static void glassControl(Graphics &g, HWND hwnd, int w, int h) {
    Sheet black(w, h), white(w, h);
    if (!black.bits || !white.bits) return;
    std::fill(white.bits, white.bits + w * h, 0xffffffu);
    glassBack = RGB(0, 0, 0);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)black.hdc, PRF_CLIENT | PRF_ERASEBKGND);
    glassBack = RGB(255, 255, 255);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)white.hdc, PRF_CLIENT | PRF_ERASEBKGND);
    glassBack = -1;
    GdiFlush();
    for (int i = 0; i < w * h; i++) {
        uint32_t b = black.bits[i], v = white.bits[i], a = 0;
        for (int shift = 0; shift < 24; shift += 8) {
            int through = (int)((v >> shift) & 255) - (int)((b >> shift) & 255);
            a = std::max(a, (uint32_t)(255 - std::min(255, std::max(0, through))));
        }
        uint32_t out = a << 24;
        for (int shift = 0; shift < 24; shift += 8) out |= std::min(a, (b >> shift) & 255) << shift;
        black.bits[i] = out;
    }
    black.draw(g, 0, 0);
}

// The caret the system would draw in the field that has the focus.
static bool caretOn = true;
static HWND caretField;
static void caretStart() {
    UINT blink = GetCaretBlinkTime();
    if (blink && blink != INFINITE) SetTimer(mainWindow, kCaretTimer, blink, nullptr);
}
static void glassCaret(Graphics &g, Node *node) {
    if (GetFocus() != node->inner) return;
    if (caretField != node->inner) {
        caretField = node->inner;
        caretOn = true;
        caretStart();
    }
    GUITHREADINFO info = {sizeof info};
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &info) || info.hwndCaret != node->inner || !(caretOn || clockOwned)) return;
    Gdiplus::SolidBrush brush(colorOf(node->textColor ? node->textColor : defaultText()));
    g.FillRectangle(&brush, (INT)info.rcCaret.left, (INT)info.rcCaret.top, std::max(1, px(1)), (INT)(info.rcCaret.bottom - info.rcCaret.top));
}
static void caretBlink() {
    if (!caretField || GetFocus() != caretField || !glassRoot(caretField)) {
        KillTimer(mainWindow, kCaretTimer);
        caretField = nullptr;
        return;
    }
    caretOn = !caretOn;
    glassDirty(caretField);
}

// A slider, with its own accent or the system's: the trackbar keeps an opaque picture of itself.
static void glassSlider(Graphics &g, Node *node) {
    RECT channel, thumb;
    SendMessageW(node->hwnd, TBM_GETCHANNELRECT, 0, (LPARAM)&channel);
    SendMessageW(node->hwnd, TBM_GETTHUMBRECT, 0, (LPARAM)&thumb);
    float mid = (thumb.left + thumb.right) / 2.0f, cy = (thumb.top + thumb.bottom) / 2.0f, bar = (float)px(4);
    int color = node->textColor ? node->textColor : accent();
    Gdiplus::SolidBrush rest(colorOf(darkMode ? rgba(150, 150, 150) : rgba(200, 200, 200))), filled(colorOf(color));
    g.FillRectangle(&rest, (float)channel.left, cy - bar / 2, (float)(channel.right - channel.left), bar);
    g.FillRectangle(&filled, (float)channel.left, cy - bar / 2, mid - channel.left, bar);
    float size = (float)std::min(thumb.right - thumb.left, thumb.bottom - thumb.top) + 4;
    g.FillEllipse(&filled, mid - size / 2, cy - size / 2, size, size);
}

// Where a scroll is in its document: a thin bar where its scroll bar is, which takes the drags.
static void glassScrollBar(Graphics &g, Node *node, int w, int h) {
    double view = scrollView(node), most = scrollMost(node);
    if (node->hidesBar || most <= 0.5 || view <= 0) return;
    float room = (float)(node->sideways ? w : h), bar = (float)px(4);
    float size = std::max((float)px(24), (float)(room * view / node->contentLength));
    float at = (float)((room - size) * scrollPlace(node) / most);
    Gdiplus::RectF thumb = node->sideways ? Gdiplus::RectF(at, h - bar - px(4), size, bar) : Gdiplus::RectF(w - bar - px(4), at, bar, size);
    std::unique_ptr<Gdiplus::GraphicsPath> path(roundedPath(thumb, bar / 2));
    Gdiplus::SolidBrush brush(colorOf(rgba(128, 128, 128, 180)));
    g.FillPath(&brush, path.get());
}

// What a node draws itself, without what is in it.
static void glassContent(Graphics &g, HWND hwnd, Node *node, int w, int h) {
    Gdiplus::RectF box(0, 0, (float)w, (float)h);
    switch (node->kind) {
    case 3: {
        boxOn(g, node, box, node->shownBackground);
        if (isRich(node)) {
            for (auto &mark : richMarks(node, RECT{0, 0, w, h})) {
                RECT r = mark.first;
                Gdiplus::SolidBrush brush(colorOf(mark.second));
                g.FillRectangle(&brush, (INT)r.left, (INT)r.top, (INT)(r.right - r.left), (INT)(r.bottom - r.top));
            }
            std::set<int> inks;
            for (const RichRun &run : richText(node, 0).runs) inks.insert(runInk(node, run));
            for (int ink : inks) glassInk(g, w, h, ink, [&](HDC hdc, RECT r) { inkRich(node, hdc, r, &ink); });
            return;
        }
        int color = node->textColor ? node->textColor : defaultText();
        glassInk(g, w, h, color, [&](HDC hdc, RECT r) { inkText(node, hdc, r, RGB(255, 255, 255)); });
        return;
    }
    case 4: {
        if (!node->styled) { glassControl(g, hwnd, w, h); return; }
        bool held = (SendMessageW(hwnd, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
        boxOn(g, node, box, node->shownBackground, held ? 0.7 : 1);
        int color = node->textColor ? node->textColor : defaultText();
        glassInk(g, w, h, color, [&](HDC hdc, RECT r) { inkTitle(node, hdc, r, RGB(255, 255, 255)); });
        if (GetFocus() == hwnd && !(SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
            Gdiplus::Pen pen(colorOf(color), 1);
            pen.SetDashStyle(Gdiplus::DashStyleDot);
            g.DrawRectangle(&pen, px(2), px(2), w - 2 * px(2) - 1, h - 2 * px(2) - 1);
        }
        return;
    }
    case 5: if (node->styled) boxOn(g, node, box, node->shownBackground); else fieldOn(g, node, w, h); return;
    case 7: boxOn(g, node, box, node->shownBackground); imageOn(g, node, w, h); return;
    case 9: switchOn(g, node, box, (SendMessageW(hwnd, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0); return;
    case 10: spinnerOn(g, node, w, h); return;
    case 12: { Gdiplus::SolidBrush brush(colorOf(node->shownBackground)); g.FillRectangle(&brush, box); return; }
    case 15: glassSlider(g, node); return;
    default: boxOn(g, node, box, node->shownBackground, node->pressed ? 0.7 : 1);
    }
}

static void glassDraw(Graphics &g, HWND hwnd, bool touched = false);

// A child window in its place, with its shadow, its scale and rotation, and its opacity.
static void glassChild(Graphics &g, HWND parent, HWND hwnd, bool touched) {
    Node *node = nodeOf(hwnd);
    RECT r;
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    MapWindowPoints(nullptr, parent, (POINT *)&r, 2);
    bool turned = node && transformed(node);
    double alpha = node ? node->shownOpacity / 100 * (node->pressed ? 0.7 : 1) : 1;
    if (alpha <= 0) return;
    Gdiplus::GraphicsState state = g.Save();
    if (turned) {
        Gdiplus::Matrix m;
        transformOf(node, m);
        g.MultiplyTransform(&m);
        Gdiplus::RectF box = boxOf(node);
        g.TranslateTransform(-box.X, -box.Y);
        r.left = (LONG)box.X;
        r.top = (LONG)box.Y;
    }
    if (node && node->shadow) paintShadow(g, node, std::min(1.0, alpha));
    g.TranslateTransform((float)r.left, (float)r.top);
    RECT part;
    if (alpha >= 0.999) glassDraw(g, hwnd, touched && !turned);
    else if (shownPart(g, w, h, part)) {
        Gdiplus::Bitmap layer(part.right - part.left, part.bottom - part.top, PixelFormat32bppPARGB);
        Graphics inside(&layer);
        inside.TranslateTransform((float)-part.left, (float)-part.top);
        glassDraw(inside, hwnd);
        Gdiplus::ColorMatrix fade = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, (float)alpha, 0}, {0, 0, 0, 0, 1}}};
        Gdiplus::ImageAttributes attributes;
        attributes.SetColorMatrix(&fade);
        int pw = part.right - part.left, ph = part.bottom - part.top;
        g.DrawImage(&layer, Gdiplus::Rect(part.left, part.top, pw, ph), 0, 0, pw, ph, Gdiplus::UnitPixel, &attributes);
    }
    g.Restore(state);
}

// A window and what is in it, from its top left corner. Only a scroll and Style.clip cut what
// is in them, as on the other hosts.
static void glassDraw(Graphics &g, HWND hwnd, bool touched) {
    Node *node = nodeOf(hwnd);
    RECT r;
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    bool cuts = !node || node->kind == 6 || node->clip;
    if (w <= 0 || h <= 0 || (cuts && !g.IsVisible(Gdiplus::Rect(0, 0, w, h)))) return;
    Gdiplus::GraphicsState state = g.Save();
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    if (cuts) g.SetClip(Gdiplus::Rect(0, 0, w, h), Gdiplus::CombineModeIntersect);
    if (node) {
        if (node->clip && node->radius > 0) {
            std::unique_ptr<Gdiplus::GraphicsPath> path(roundedPath(Gdiplus::RectF(0, 0, (float)w, (float)h), (float)px(node->radius)));
            g.SetClip(path.get(), Gdiplus::CombineModeIntersect);
        }
        bool seen = g.IsVisible(Gdiplus::Rect(0, 0, w, h)) != 0;
        if (seen && !touched && takesPointer(node)) {
            // Too faint to see, and enough for the pointer not to go through: black and white in
            // turn, which even out, and once, as many over one another would show.
            touched = true;
            Gdiplus::HatchBrush touch(Gdiplus::HatchStyle50Percent, Gdiplus::Color(1, 0, 0, 0), Gdiplus::Color(1, 255, 255, 255));
            g.FillRectangle(&touch, 0, 0, w, h);
        }
        if (seen) glassContent(g, hwnd, node, w, h);
        if (node->kind == 5 && node->inner) {
            RECT e;
            GetWindowRect(node->inner, &e);
            MapWindowPoints(nullptr, hwnd, (POINT *)&e, 2);
            if (e.right > e.left && e.bottom > e.top) {
                g.TranslateTransform((float)e.left, (float)e.top);
                glassControl(g, node->inner, e.right - e.left, e.bottom - e.top);
                glassCaret(g, node);
            }
            g.Restore(state);
            return;
        }
    }
    // The last window is the lowest.
    HWND child = GetWindow(hwnd, GW_CHILD);
    for (child = child ? GetWindow(child, GW_HWNDLAST) : nullptr; child; child = GetWindow(child, GW_HWNDPREV)) {
        if (!(GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE)) continue;
        if (nodeOf(child) || (node && child == node->inner)) glassChild(g, hwnd, child, touched);
    }
    if (node && node->kind == 6) glassScrollBar(g, node, w, h);
    g.Restore(state);
}

// ---- the layered windows ----

static void glassFree(Glass &glass) {
    if (glass.hdc) {
        SelectObject(glass.hdc, glass.old);
        DeleteObject(glass.bitmap);
        DeleteDC(glass.hdc);
    }
    glass.hdc = nullptr;
    glass.bits = nullptr;
}

// A window that is going: nothing of its glass stays.
static void glassForget(HWND hwnd) {
    auto found = glasses.find(hwnd);
    if (found == glasses.end()) return;
    HWND aura = found->second.aura;
    glassFree(found->second);
    glasses.erase(found);
    if (aura && IsWindow(aura)) DestroyWindow(aura);
}

static void unlayer(HWND hwnd) {
    LONG ex = GetWindowLongW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_LAYERED) SetWindowLongW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
}

static void glassEnter(HWND hwnd) {
    unlayer(hwnd);
    SetWindowLongW(hwnd, GWL_EXSTYLE, GetWindowLongW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    glasses[hwnd];
    if (Node *node = nodeOf(hwnd)) if (node->clip) applyClip(node);
}

static BOOL CALLBACK plainAgain(HWND hwnd, LPARAM) {
    if (Node *node = nodeOf(hwnd)) if (node->kind >= 0) applyOpacity(node);
    return TRUE;
}
static void glassLeave(HWND hwnd) {
    glassForget(hwnd);
    unlayer(hwnd);
    plainAgain(hwnd, 0);
    EnumChildWindows(hwnd, plainAgain, 0);
    if (Node *node = nodeOf(hwnd)) if (node->clip) applyClip(node);
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    if (HWND up = GetParent(hwnd)) InvalidateRect(up, nullptr, FALSE);
}

static bool present(HWND hwnd, HDC hdc, int w, int h, double alpha, const RECT *dirty) {
    POINT zero = {0, 0};
    SIZE size = {w, h};
    BLENDFUNCTION blendWith = {AC_SRC_OVER, 0, (BYTE)std::lround(std::min(1.0, std::max(0.0, alpha)) * 255), AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO info = {sizeof info, nullptr, nullptr, &size, hdc, &zero, 0, &blendWith, ULW_ALPHA, dirty};
    return UpdateLayeredWindowIndirect(hwnd, &info) != 0;
}

static LRESULT CALLBACK auraProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCHITTEST) {
        POINT at = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}, local;
        ScreenToClient(GetParent(hwnd), &at);
        return transformedAt(GetParent(hwnd), at, local) ? HTCLIENT : HTTRANSPARENT;
    }
    if (msg == WM_LBUTTONDOWN) {
        POINT at = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        MapWindowPoints(hwnd, GetParent(hwnd), &at, 1);
        clickTransformed(GetParent(hwnd), at);
        return 0;
    }
    if (msg == WM_PAINT) { ValidateRect(hwnd, nullptr); return 0; }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// The shadow of a glass window, and its picture while it is scaled or turned: a window cannot
// draw outside itself, and its parent is under the native view.
static void glassAura(HWND hwnd, Node *node, Glass &glass, double alpha, bool drawn) {
    bool turned = transformed(node), shown = (GetWindowLongW(hwnd, GWL_STYLE) & WS_VISIBLE) != 0;
    if ((!node->shadow && !turned) || !shown) {
        if (glass.aura) DestroyWindow(glass.aura);
        glass.aura = nullptr;
        return;
    }
    if (!glass.aura) {
        glass.aura = CreateWindowExW(WS_EX_LAYERED, kAuraClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, GetParent(hwnd), nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
        glass.auraKey.clear();
    }
    Gdiplus::RectF box = boxOf(node);
    Gdiplus::Matrix m;
    if (turned) {
        transformOf(node, m);
        m.Translate(-box.X, -box.Y);
    }
    float around = (float)px(node->shadow) * 2 + 2;
    Gdiplus::PointF corners[4] = {{box.X - around, box.Y - around}, {box.X + box.Width + around, box.Y - around},
                                  {box.X - around, box.Y + box.Height + around}, {box.X + box.Width + around, box.Y + box.Height + around}};
    m.TransformPoints(corners, 4);
    float left = corners[0].X, top = corners[0].Y, right = left, bottom = top;
    for (auto &p : corners) { left = std::min(left, p.X); top = std::min(top, p.Y); right = std::max(right, p.X); bottom = std::max(bottom, p.Y); }
    // No more than its parent shows.
    RECT area, want = {(LONG)std::floor(left), (LONG)std::floor(top), (LONG)std::ceil(right), (LONG)std::ceil(bottom)};
    GetClientRect(GetParent(hwnd), &area);
    if (!IntersectRect(&want, &want, &area)) { ShowWindow(glass.aura, SW_HIDE); glass.auraKey.clear(); return; }
    int w = want.right - want.left, h = want.bottom - want.top;
    SetWindowPos(glass.aura, hwnd, want.left, want.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // The same shadow somewhere else is the same picture.
    std::vector<double> key = {box.X - want.left, box.Y - want.top, box.Width, box.Height, (double)w, (double)h, alpha, (double)node->shadow,
                               (double)node->radius, node->shownScale, node->shownRotate};
    if (key == glass.auraKey && !(turned && drawn)) return;
    glass.auraKey = key;
    Sheet sheet(w, h);
    if (!sheet.bits) return;
    Gdiplus::Bitmap picture(w, h, w * 4, PixelFormat32bppPARGB, (BYTE *)sheet.bits);
    Graphics g(&picture);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
    g.TranslateTransform((float)-want.left, (float)-want.top);
    g.MultiplyTransform(&m);
    if (node->shadow) paintShadow(g, node);
    if (turned && glass.bits) {
        Gdiplus::Bitmap inside(glass.w, glass.h, glass.w * 4, PixelFormat32bppPARGB, (BYTE *)glass.bits);
        g.DrawImage(&inside, Gdiplus::RectF(box.X, box.Y, (float)glass.w, (float)glass.h), 0, 0, (float)glass.w, (float)glass.h, Gdiplus::UnitPixel);
    }
    g.Flush(Gdiplus::FlushIntentionSync);
    present(glass.aura, sheet.hdc, w, h, alpha, nullptr);
}

static BOOL CALLBACK unlayerInside(HWND hwnd, LPARAM) { unlayer(hwnd); return TRUE; }

static void glassCompose(HWND hwnd, Glass &glass) {
    Node *node = nodeOf(hwnd);
    // A removed screen keeps its last picture while it slides out.
    if (!node) return;
    EnumChildWindows(hwnd, unlayerInside, 0);
    RECT r;
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    double alpha = node->shownOpacity / 100 * (node->pressed ? 0.7 : 1);
    bool fresh = w != glass.w || h != glass.h || !glass.bits;
    if (w <= 0 || h <= 0) return;
    if (fresh) {
        glassFree(glass);
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        glass.hdc = CreateCompatibleDC(nullptr);
        glass.bitmap = CreateDIBSection(glass.hdc, &info, DIB_RGB_COLORS, (void **)&glass.bits, nullptr, 0);
        glass.old = SelectObject(glass.hdc, glass.bitmap);
        glass.w = w;
        glass.h = h;
        if (!glass.bits) return;
        glass.dirty = {0, 0, w, h};
    }
    RECT all = {0, 0, w, h}, dirty;
    bool draw = IntersectRect(&dirty, &glass.dirty, &all) != 0;
    glass.dirty = {};
    if (draw) {
        for (int y = dirty.top; y < dirty.bottom; y++) std::fill(glass.bits + y * w + dirty.left, glass.bits + y * w + dirty.right, 0u);
        Gdiplus::Bitmap picture(w, h, w * 4, PixelFormat32bppPARGB, (BYTE *)glass.bits);
        Graphics g(&picture);
        g.SetClip(Gdiplus::Rect(dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top));
        glassDraw(g, hwnd);
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    if (draw || glass.push) present(hwnd, glass.hdc, w, h, alpha, fresh || glass.push ? nullptr : &dirty);
    glass.push = false;
    glassAura(hwnd, node, glass, alpha, draw);
}

// ---- which windows are glass ----

// Whether a window shows, whatever the main window does.
static bool showsIn(HWND hwnd) {
    for (HWND at = hwnd; at && at != mainWindow; at = GetParent(at)) if (!(GetWindowLongW(at, GWL_STYLE) & WS_VISIBLE)) return false;
    return true;
}

// Where a node's window is on the screen, or its picture.
static RECT screenBox(Node *node) {
    RECT r;
    GetWindowRect(node->hwnd, &r);
    if (transformed(node)) {
        r = reachOf(node);
        MapWindowPoints(GetParent(node->hwnd), nullptr, (POINT *)&r, 2);
    }
    InflateRect(&r, px(node->shadow) * 2, px(node->shadow) * 2);
    return r;
}

// A plain rectangle that lets nothing through: its window is right as it is.
static bool coversAll(Node *node) {
    bool box = node->kind == 1 || node->kind == 2 || node->kind == 6 || node->kind == 8 || node->kind == 14;
    return box && (node->shownBackground & 255) == 255 && !node->gradientTo && !node->radius && !node->shadow && !transformed(node);
}

// Whether a native view that shows is in `hwnd`: it draws into its own window, which a layered
// one would not show.
static bool holdsNative(const std::vector<Node *> &natives, HWND hwnd) {
    for (Node *native : natives) if (native->hwnd == hwnd || IsChild(hwnd, native->hwnd)) return true;
    return false;
}

// Elements over a gradient, or over an element before them: only a window placed out of the
// flow (absolute, moved, scaled) can be over another one.
static void glassOverViews(YGNodeRef parent, const std::vector<Node *> &natives, std::set<HWND> &want) {
    Node *owner = (Node *)YGNodeGetContext(parent);
    size_t count = YGNodeGetChildCount(parent);
    std::vector<Node *> shown;
    bool loose = false;
    for (size_t i = 0; i < count; i++) {
        Node *node = (Node *)YGNodeGetContext(YGNodeGetChild(parent, i));
        if (!node->hwnd || node->w <= 0 || node->h <= 0 || !(GetWindowLongW(node->hwnd, GWL_STYLE) & WS_VISIBLE)) continue;
        shown.push_back(node);
        if (YGNodeStyleGetPositionType(node->yoga) == YGPositionTypeAbsolute || node->shownX || node->shownY || transformed(node)) loose = true;
    }
    std::stable_sort(shown.begin(), shown.end(), [](Node *a, Node *b) { return a->zIndex < b->zIndex; });
    std::vector<RECT> boxes;
    for (size_t i = 0; i < shown.size(); i++) {
        Node *node = shown[i];
        if (loose) {
            Gdiplus::RectF box = boxOf(node);
            boxes.push_back(transformed(node) ? reachOf(node) : RECT{(LONG)box.X, (LONG)box.Y, (LONG)(box.X + box.Width), (LONG)(box.Y + box.Height)});
        }
        if (want.count(node->hwnd)) continue;
        bool over = owner && owner->gradientTo && node->kind != 14;
        for (size_t j = 0; loose && !over && j < i && node->kind != 14; j++) {
            RECT shared;
            over = IntersectRect(&shared, &boxes[i], &boxes[j]) != 0;
        }
        // With a gradient of its own, it draws what is on it too.
        bool gradient = node->gradientTo && YGNodeGetChildCount(node->yoga) > 0;
        if ((gradient || (over && !coversAll(node))) && !holdsNative(natives, node->hwnd)) want.insert(node->hwnd);
        else glassOverViews(node->yoga, natives, want);
    }
}

static void glassUpdate() {
    std::vector<Node *> natives;
    for (auto &entry : nodes) {
        Node *node = entry.second;
        if (node->nativeView && node->hwnd && showsIn(node->hwnd)) natives.push_back(node);
    }
    std::set<HWND> want;
    for (Node *native : natives) {
        RECT under = screenBox(native);
        for (HWND at = native->hwnd; at && at != mainWindow; at = GetParent(at)) {
            for (HWND over = GetWindow(at, GW_HWNDPREV); over; over = GetWindow(over, GW_HWNDPREV)) {
                Node *node = nodeOf(over);
                if (!node) { if (isGlass(over)) want.insert(over); continue; }
                if (!(GetWindowLongW(over, GWL_STYLE) & WS_VISIBLE) || coversAll(node)) continue;
                RECT box = screenBox(node), shared;
                if (!IntersectRect(&shared, &box, &under)) continue;
                if (!holdsNative(natives, over)) want.insert(over);
            }
        }
    }
    glassOverViews(rootYoga, natives, want);
    for (Node *modal : modals) if (modal->hwnd && !want.count(modal->hwnd)) glassOverViews(modal->yoga, natives, want);
    std::vector<HWND> gone;
    for (auto &entry : glasses) if (!want.count(entry.first)) gone.push_back(entry.first);
    for (HWND hwnd : gone) glassLeave(hwnd);
    for (HWND hwnd : want) if (!glasses.count(hwnd)) glassEnter(hwnd);
}

// Everything the last changes asked for: which windows are glass, and their pictures.
static void glassPass() {
    glassUpdate();
    for (auto &entry : glasses) glassCompose(entry.first, entry.second);
    glassPosted = false;
}

// A control draws at once as it is used, where nobody sees it: its picture is drawn again after.
static void glassUsed(HWND hwnd, UINT msg) {
    if (glasses.empty() || glassBack >= 0) return;
    bool input = (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_LBUTTONDBLCLK ||
                 (msg == WM_MOUSEMOVE && GetCapture() == hwnd) || msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_SETTEXT ||
                 msg == WM_PAINT || msg == WM_CUT || msg == WM_PASTE || msg == WM_CLEAR || msg == WM_UNDO || msg == EM_SETSEL ||
                 msg == EM_REPLACESEL || msg == BM_SETSTATE || msg == TBM_SETPOS || msg == WM_MOUSEWHEEL ||
                 msg == WM_MOUSEHWHEEL || msg == WM_VSCROLL || msg == WM_HSCROLL;
    if (!input) return;
    // The caret shows while the field is typed in.
    if (hwnd == caretField && msg != WM_PAINT) { caretOn = true; caretStart(); }
    glassDirty(hwnd);
}

static LRESULT CALLBACK fieldSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_NCDESTROY) {
        if (caretField == hwnd) caretField = nullptr;
        RemoveWindowSubclass(hwnd, fieldSubclass, id);
    }
    LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
    if (msg != WM_NCDESTROY) { fieldAfter(hwnd, msg, wParam); glassUsed(hwnd, msg); }
    return result;
}
