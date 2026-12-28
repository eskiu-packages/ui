// host_rich.inc: a Text of several fonts and colors, laid out and drawn by the host: a RichText's
// runs (string prop 10), the lines on a text and its letter spacing (props 101 and 102), and what
// the user does with it (prop 103): select it with the mouse, copy it, press its links. Part of
// host.cpp, which #includes it (one translation unit).

// A stretch of a line in one font: its characters in the whole text, and its place in pixels
// from the line's start.
struct RichPiece { size_t span, from, to; HFONT font; int x, width; };
struct RichLine { std::vector<RichPiece> pieces; size_t from = 0, to = 0; int width = 0, ascent = 0, descent = 0, height = 0; bool cut = false; };
struct RichRun { UiSpan look; std::wstring text; HFONT font; int spacing; };
struct RichText { std::vector<RichRun> runs; std::wstring text; std::vector<RichLine> lines; };

static bool isRich(Node *node) { return node->kind == 3 && (!node->spans.empty() || node->textLines || node->letterSpacing || node->touch); }

static int extent(HDC hdc, const RichRun &run, HFONT font, const wchar_t *text, size_t count) {
    if (!count) return 0;
    SelectObject(hdc, font);
    SetTextCharacterExtra(hdc, run.spacing);
    SIZE size = {0, 0};
    GetTextExtentPoint32W(hdc, text, (int)count, &size);
    SetTextCharacterExtra(hdc, 0);
    return size.cx;
}

// The text's lines at `limit` pixels (0: no limit), broken after spaces and a word wider than a
// line at a character; at most the node's maximum of lines, the last cut with an ellipsis.
static RichText richText(Node *node, int limit) {
    RichText rich;
    std::vector<UiSpan> spans = node->spans;
    if (spans.empty()) { UiSpan plain = {}; plain.text = narrow(node->text.c_str()); spans.push_back(plain); }
    for (UiSpan &span : spans) {
        int size = span.size ? span.size : node->fontSize > 0 ? node->fontSize : kTextSize;
        std::wstring family = !span.font.empty() ? familyOf(wide(span.font.c_str())) : node->fontFile.empty() ? std::wstring() : familyOf(node->fontFile);
        HFONT font = fontFor((int)std::lround(size * textScale), span.weight ? span.weight : node->fontWeight, family, span.italic || node->italic);
        double spacing = span.spacing != 0 ? span.spacing : node->letterSpacing / 1000.0;
        rich.runs.push_back({span, wide(span.text.c_str()), font, (int)std::lround(spacing * scale)});
        rich.text += rich.runs.back().text;
    }
    HDC hdc = measureDC();
    HGDIOBJ old = SelectObject(hdc, fontOf(node));
    std::vector<size_t> starts;
    size_t total = 0;
    for (const RichRun &run : rich.runs) { starts.push_back(total); total += run.text.size(); }
    // Characters `from` to `to` cut at the runs' edges, placed from x.
    auto pieces = [&](size_t from, size_t to, int x) {
        std::vector<RichPiece> out;
        for (size_t i = 0; i < rich.runs.size(); i++) {
            size_t a = std::max(from, starts[i]), b = std::min(to, starts[i] + rich.runs[i].text.size());
            if (a >= b) continue;
            int width = extent(hdc, rich.runs[i], rich.runs[i].font, rich.text.c_str() + a, b - a);
            out.push_back({i, a, b, rich.runs[i].font, x, width});
            x += width;
        }
        return out;
    };
    auto widthOf = [&](size_t from, size_t to) { int w = 0; for (const RichPiece &p : pieces(from, to, 0)) w += p.width; return w; };
    auto put = [&](size_t from, size_t to) { RichLine line; line.from = from; line.to = to; rich.lines.push_back(line); };
    size_t from = 0, at = 0;
    while (at < total) {
        if (rich.text[at] == L'\n') { put(from, at); from = ++at; continue; }
        size_t end = at;
        while (end < total && rich.text[end] != L' ' && rich.text[end] != L'\n') end++;
        // A word fits without the space after it.
        if (limit > 0 && widthOf(from, end) > limit) {
            if (at > from) { put(from, at); from = at; continue; }
            size_t n = at + 1;
            while (n < end && widthOf(from, n + 1) <= limit) n++;
            put(from, n);
            from = at = n;
            continue;
        }
        at = end < total && rich.text[end] == L' ' ? end + 1 : end;
    }
    put(from, total);
    if (node->maxLines > 0 && rich.lines.size() > (size_t)node->maxLines) {
        rich.lines.resize((size_t)node->maxLines);
        RichLine &last = rich.lines.back();
        last.cut = true;
        int dots = 0;
        for (const RichRun &run : rich.runs) dots = std::max(dots, extent(hdc, run, run.font, L"\u2026", 1));
        while (last.to > last.from && ((limit > 0 && widthOf(last.from, last.to) + dots > limit) || rich.text[last.to - 1] == L' ')) last.to--;
    }
    for (RichLine &line : rich.lines) {
        line.pieces = pieces(line.from, line.to, 0);
        std::vector<HFONT> used;
        for (const RichPiece &piece : line.pieces) { line.width += piece.width; used.push_back(piece.font); }
        if (used.empty()) used.push_back(fontOf(node));
        for (HFONT font : used) {
            TEXTMETRICW metrics;
            SelectObject(hdc, font);
            GetTextMetricsW(hdc, &metrics);
            line.ascent = std::max<int>(line.ascent, metrics.tmAscent);
            line.descent = std::max<int>(line.descent, metrics.tmDescent);
        }
        if (line.cut) line.width += extent(hdc, rich.runs[line.pieces.empty() ? 0 : line.pieces.back().span], used.back(), L"\u2026", 1);
        line.height = node->lineHeight > 0 ? px(node->lineHeight) : line.ascent + line.descent;
    }
    SelectObject(hdc, old);
    return rich;
}

static SIZE measureRich(Node *node, int limit) {
    RichText rich = richText(node, limit);
    SIZE size = {0, 0};
    for (const RichLine &line : rich.lines) { size.cx = std::max<LONG>(size.cx, line.width); size.cy += line.height; }
    if (limit > 0) size.cx = std::min<LONG>(size.cx, limit);
    return size;
}

static RECT richInside(Node *node, RECT rect) {
    if (!node->yoga) return rect;
    rect.left += px(YGNodeLayoutGetPadding(node->yoga, YGEdgeLeft));
    rect.top += px(YGNodeLayoutGetPadding(node->yoga, YGEdgeTop));
    rect.right -= px(YGNodeLayoutGetPadding(node->yoga, YGEdgeRight));
    rect.bottom -= px(YGNodeLayoutGetPadding(node->yoga, YGEdgeBottom));
    return rect;
}

// Where a line starts, and a piece's left edge: a right to left line goes from its right one.
static int lineLeft(Node *node, const RichLine &line, RECT inside) {
    bool rtl = ui_layout_rtl();
    int room = inside.right - inside.left - line.width;
    if (node->textAlign == 2) return inside.left + room / 2;
    return inside.left + ((node->textAlign == 3) != rtl ? room : 0);
}
static int pieceLeft(const RichLine &line, int left, int x, int width) { return ui_layout_rtl() ? left + line.width - x - width : left + x; }

static int linkInk() { return darkMode ? rgba(118, 185, 237) : rgba(0, 95, 184); }
static int runInk(Node *node, const RichRun &run) {
    return run.look.color ? run.look.color : !run.look.link.empty() ? linkInk() : node->textColor ? node->textColor : defaultText();
}

// The boxes behind the runs with a background, and behind what is selected.
static std::vector<std::pair<RECT, int>> richMarks(Node *node, RECT rect) {
    std::vector<std::pair<RECT, int>> marks;
    RECT inside = richInside(node, rect);
    RichText rich = richText(node, inside.right - inside.left);
    size_t a = std::min(node->pickFrom, node->pickTo), b = std::max(node->pickFrom, node->pickTo);
    COLORREF back = GetSysColor(COLOR_HIGHLIGHT);
    HDC hdc = measureDC();
    HGDIOBJ old = SelectObject(hdc, fontOf(node));
    int y = inside.top;
    for (const RichLine &line : rich.lines) {
        int left = lineLeft(node, line, inside);
        for (const RichPiece &piece : line.pieces) {
            const RichRun &run = rich.runs[piece.span];
            int x = pieceLeft(line, left, piece.x, piece.width);
            if (run.look.background) marks.push_back({RECT{x, y, x + piece.width, y + line.height}, run.look.background});
            size_t from = std::max(a, piece.from), to = std::min(b, piece.to);
            if (from >= to) continue;
            int skip = extent(hdc, run, piece.font, rich.text.c_str() + piece.from, from - piece.from);
            int wide = extent(hdc, run, piece.font, rich.text.c_str() + from, to - from);
            int start = pieceLeft(line, left, piece.x + skip, wide);
            marks.push_back({RECT{start, y, start + wide, y + line.height}, rgba(GetRValue(back), GetGValue(back), GetBValue(back), 110)});
        }
        y += line.height;
    }
    SelectObject(hdc, old);
    return marks;
}

// The runs' letters and lines: every run in its color, or only those of color `only`, in white.
static void inkRich(Node *node, HDC hdc, RECT rect, const int *only) {
    RECT inside = richInside(node, rect);
    RichText rich = richText(node, inside.right - inside.left);
    HGDIOBJ old = SelectObject(hdc, fontOf(node));
    SetBkMode(hdc, TRANSPARENT);
    UINT align = SetTextAlign(hdc, TA_BASELINE | TA_LEFT);
    int y = inside.top;
    for (const RichLine &line : rich.lines) {
        int left = lineLeft(node, line, inside), base = y + (line.height - line.ascent - line.descent) / 2 + line.ascent;
        auto draw = [&](const RichPiece &piece, const wchar_t *text, size_t count) {
            const RichRun &run = rich.runs[piece.span];
            int ink = runInk(node, run);
            if (only && *only != ink) return;
            COLORREF color = only ? RGB(255, 255, 255) : colorRef(ink);
            int x = pieceLeft(line, left, piece.x, piece.width);
            SelectObject(hdc, piece.font);
            SetTextColor(hdc, color);
            SetTextCharacterExtra(hdc, run.spacing);
            ExtTextOutW(hdc, x, base, ui_layout_rtl() ? ETO_RTLREADING : 0, nullptr, text, (UINT)count, nullptr);
            SetTextCharacterExtra(hdc, 0);
            TEXTMETRICW metrics;
            GetTextMetricsW(hdc, &metrics);
            int thick = std::max(1, (int)metrics.tmHeight / 18);
            HBRUSH brush = CreateSolidBrush(color);
            auto rule = [&](int top) { RECT r = {x, top, x + piece.width, top + thick}; FillRect(hdc, &r, brush); };
            if (run.look.underline || (node->textLines & 1)) rule(base + std::max(1, (int)metrics.tmDescent / 3));
            if (run.look.strike || (node->textLines & 2)) rule(base - (int)(metrics.tmAscent - metrics.tmInternalLeading) / 3);
            DeleteObject(brush);
        };
        for (const RichPiece &piece : line.pieces) draw(piece, rich.text.c_str() + piece.from, piece.to - piece.from);
        if (line.cut) {
            RichPiece dots = line.pieces.empty() ? RichPiece{0, 0, 0, rich.runs[0].font, 0, 0} : line.pieces.back();
            dots.x += dots.width;
            dots.width = line.width - dots.x;
            draw(dots, L"\u2026", 1);
        }
        y += line.height;
    }
    SetTextAlign(hdc, align);
    SelectObject(hdc, old);
}

static void paintRich(Node *node, HDC hdc, RECT rect) {
    for (auto &mark : richMarks(node, rect)) {
        Gdiplus::Graphics g(hdc);
        Gdiplus::SolidBrush brush(colorOf(mark.second));
        RECT r = mark.first;
        g.FillRectangle(&brush, (INT)r.left, (INT)r.top, (INT)(r.right - r.left), (INT)(r.bottom - r.top));
    }
    inkRich(node, hdc, rect, nullptr);
}

// ---- the user's hand on it ----

// The character at a point of the window (the nearest one when `closest`), its run in `span`; -1
// when there is none.
static int richAt(Node *node, POINT point, bool closest, size_t *span) {
    RECT rect;
    GetClientRect(node->hwnd, &rect);
    RECT inside = richInside(node, rect);
    RichText rich = richText(node, inside.right - inside.left);
    HDC hdc = measureDC();
    HGDIOBJ old = SelectObject(hdc, fontOf(node));
    int found = -1, y = inside.top;
    for (size_t i = 0; i < rich.lines.size() && found < 0; i++) {
        const RichLine &line = rich.lines[i];
        bool last = i + 1 == rich.lines.size();
        bool on = (point.y >= y || (closest && i == 0)) && (point.y < y + line.height || (closest && last));
        y += line.height;
        if (!on) continue;
        // Pixels from the line's start, whichever way it goes.
        int left = lineLeft(node, line, inside), x = ui_layout_rtl() ? left + line.width - point.x : point.x - left;
        if (closest && x < 0) found = (int)line.from;
        for (const RichPiece &piece : line.pieces) {
            if (found >= 0 || x < piece.x || x >= piece.x + piece.width) continue;
            size_t n = 1;
            while (piece.from + n < piece.to && piece.x + extent(hdc, rich.runs[piece.span], piece.font, rich.text.c_str() + piece.from, n) <= x) n++;
            found = (int)(piece.from + n - 1);
            if (span) *span = piece.span;
        }
        if (found < 0 && closest) found = (int)line.to;
        if (found < 0) break;
    }
    SelectObject(hdc, old);
    return found;
}
static std::string richLink(Node *node, POINT point) {
    size_t span = 0;
    if (!(node->touch & 2) || richAt(node, point, false, &span) < 0 || span >= node->spans.size()) return {};
    return node->spans[span].link;
}
static void pickRich(Node *node, size_t from, size_t to) {
    node->pickFrom = from;
    node->pickTo = to;
    InvalidateRect(node->hwnd, nullptr, FALSE);
    glassDirty(node->hwnd);
}

static void copyText(const std::wstring &text);
// The mouse and the keyboard on a Text the user selects or whose links they press; false for
// what the window does itself.
static bool richMessage(HWND hwnd, Node *node, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT *result) {
    static std::string held;
    POINT point = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    bool picks = (node->touch & 1) != 0;
    *result = 0;
    switch (msg) {
    case WM_NCHITTEST:
        // A text that is not selectable takes the mouse on its links only.
        ScreenToClient(hwnd, &point);
        if (!IsWindowEnabled(hwnd)) { *result = HTTRANSPARENT; return true; }
        *result = picks || !richLink(node, point).empty() ? HTCLIENT : HTTRANSPARENT;
        return true;
    case WM_SETCURSOR: {
        GetCursorPos(&point);
        ScreenToClient(hwnd, &point);
        SetCursor(LoadCursorW(nullptr, !richLink(node, point).empty() ? (LPCWSTR)IDC_HAND : picks ? (LPCWSTR)IDC_IBEAM : (LPCWSTR)IDC_ARROW));
        *result = TRUE;
        return true;
    }
    case WM_LBUTTONDOWN:
        held = richLink(node, point);
        if (picks) {
            SetFocus(hwnd);
            size_t at = (size_t)std::max(0, richAt(node, point, true, nullptr));
            pickRich(node, at, at);
        }
        SetCapture(hwnd);
        return true;
    case WM_MOUSEMOVE:
        if (picks && GetCapture() == hwnd) {
            int at = richAt(node, point, true, nullptr);
            if (at >= 0 && (size_t)at != node->pickTo) pickRich(node, node->pickFrom, (size_t)at);
        }
        return true;
    case WM_LBUTTONUP: {
        if (GetCapture() == hwnd) ReleaseCapture();
        std::string link = richLink(node, point);
        if (!held.empty() && link == held && node->pickFrom == node->pickTo) ui_dispatch_link(node->id, node->generation, link.c_str());
        held.clear();
        return true;
    }
    case WM_LBUTTONDBLCLK: {
        if (!picks) return true;
        // The word under it.
        size_t at = (size_t)std::max(0, richAt(node, point, true, nullptr)), from = std::min(at, node->text.size()), to = from;
        while (from > 0 && !iswspace(node->text[from - 1])) from--;
        while (to < node->text.size() && !iswspace(node->text[to])) to++;
        pickRich(node, from, to);
        return true;
    }
    case WM_KEYDOWN: {
        if (!picks || GetKeyState(VK_CONTROL) >= 0) return false;
        size_t from = std::min(node->pickFrom, node->pickTo), to = std::max(node->pickFrom, node->pickTo);
        if (wParam == 'A') { pickRich(node, 0, node->text.size()); return true; }
        if (wParam == 'C' && to > from && from < node->text.size()) { copyText(node->text.substr(from, to - from)); return true; }
        return false;
    }
    case WM_KILLFOCUS:
        if (picks) pickRich(node, 0, 0);
        return false;
    default: return false;
    }
}
