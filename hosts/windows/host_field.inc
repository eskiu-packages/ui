// host_field.inc: a text input's props 104 to 107: the most text it takes, read only, its
// placeholder's color (EDIT draws its own cue in one gray, and none on several lines) and its
// selection, told to the app and moved by command 17. Part of host.cpp, which #includes it (one
// translation unit).

static LRESULT CALLBACK fieldSubclass(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR);

// Whether the host draws the placeholder: EDIT's cue banner does the plain ones.
static bool drawsHint(Node *node) { return !node->placeholder.empty() && (node->multiline || node->hintColor); }

static void applyPlaceholder(Node *node) {
    if (!node->inner) return;
    SendMessageW(node->inner, EM_SETCUEBANNER, TRUE, (LPARAM)(drawsHint(node) ? L"" : node->placeholder.c_str()));
    InvalidateRect(node->inner, nullptr, TRUE);
}

// The limit and read only, on the EDIT (a new one too). The limit counts what the user types; on
// several lines EDIT counts two for each line break, so the core cuts alone.
static void applyFieldOptions(Node *node) {
    if (!node->inner) return;
    SendMessageW(node->inner, EM_SETLIMITTEXT, node->multiline ? 0 : node->maxLength, 0);
    SendMessageW(node->inner, EM_SETREADONLY, node->readOnly, 0);
}

static void applyFieldProp(Node *node, int code, int value) {
    if (node->kind != 5) return;
    if (code == 104) node->maxLength = value;
    else if (code == 105) node->readOnly = value != 0;
    else if (code == 106) { node->hintColor = value; applyPlaceholder(node); return; }
    else { node->selecting = value != 0; return; }
    applyFieldOptions(node);
}

// The EDIT's own text ("\r\n" line breaks), and its positions as bytes of the app's.
static std::wstring rawText(HWND edit) {
    int n = GetWindowTextLengthW(edit);
    std::wstring text(n, L'\0');
    if (n) GetWindowTextW(edit, &text[0], n + 1);
    return text;
}
static int fieldBytes(const std::wstring &raw, size_t at) {
    std::wstring text;
    for (size_t i = 0; i < at && i < raw.size(); i++) if (raw[i] != L'\r') text += raw[i];
    return ui_bytes_of_units([&](size_t i) { return (unsigned)text[i]; }, text.size(), text.size());
}
static size_t fieldUnits(const std::wstring &raw, int bytes) {
    size_t i = 0;
    while (i < raw.size()) {
        if (raw[i] != L'\r' && (bytes -= ui_bytes_of_units([&](size_t) { return (unsigned)raw[i]; }, 1, 1)) < 0) break;
        i++;
    }
    // Before a line break, not inside it.
    if (i > 0 && i < raw.size() && raw[i - 1] == L'\r') i--;
    return i;
}

// Command 17: the field focused, its text selected between two bytes.
static void selectText(int id, int from, int to) {
    auto found = nodes.find(id);
    if (found == nodes.end() || found->second->kind != 5 || !found->second->inner) return;
    HWND edit = found->second->inner;
    SetFocus(edit);
    std::wstring raw = rawText(edit);
    SendMessageW(edit, EM_SETSEL, fieldUnits(raw, from), fieldUnits(raw, to));
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

// After EDIT took a message: its placeholder, and the selection it left (EDIT tells no one).
static void fieldAfter(HWND hwnd, UINT msg, WPARAM wParam) {
    Node *node = owningNode(hwnd);
    if (!node || node->kind != 5 || node->inner != hwnd) return;
    if (drawsHint(node) && (msg == WM_PAINT || msg == WM_PRINTCLIENT) && !GetWindowTextLengthW(hwnd)) {
        HDC hdc = msg == WM_PAINT ? GetDC(hwnd) : (HDC)wParam;
        RECT box;
        SendMessageW(hwnd, EM_GETRECT, 0, (LPARAM)&box);
        HGDIOBJ font = SelectObject(hdc, (HGDIOBJ)fontOf(node));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, node->hintColor ? colorRef(node->hintColor) : RGB(0x80, 0x80, 0x80));
        if (msg == WM_PAINT) HideCaret(hwnd);
        DrawTextW(hdc, node->placeholder.c_str(), -1, &box, DT_NOPREFIX | DT_EDITCONTROL | (node->multiline ? DT_WORDBREAK : DT_SINGLELINE));
        if (msg == WM_PAINT) ShowCaret(hwnd);
        SelectObject(hdc, font);
        if (msg == WM_PAINT) ReleaseDC(hwnd, hdc);
        return;
    }
    bool used = (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_SETFOCUS ||
                msg == WM_SETTEXT || msg == WM_PASTE || msg == WM_CUT || msg == WM_CLEAR || msg == WM_UNDO || msg == EM_UNDO ||
                msg == EM_SETSEL || msg == EM_REPLACESEL;
    if (!used) return;
    bool empty = !GetWindowTextLengthW(hwnd);
    if (drawsHint(node) && empty != node->hintShown) InvalidateRect(hwnd, nullptr, TRUE);
    node->hintShown = empty;
    if (!node->selecting || (msg == WM_MOUSEMOVE && GetCapture() != hwnd)) return;
    DWORD from = 0, to = 0;
    SendMessageW(hwnd, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
    std::wstring raw = rawText(hwnd);
    int start = fieldBytes(raw, from), end = fieldBytes(raw, to);
    if (start == node->toldStart && end == node->toldEnd) return;
    node->toldStart = start; node->toldEnd = end;
    ui_dispatch_selection(node->id, node->generation, start, end);
}
