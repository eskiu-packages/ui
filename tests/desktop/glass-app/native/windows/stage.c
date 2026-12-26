// The "stage" view on Windows: plain green, drawn again 60 times a second as a scene is; it
// reports its clicks.
#include "ui_native.h"
#include <windowsx.h>

static LRESULT CALLBACK proc(HWND view, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_TIMER) { InvalidateRect(view, NULL, FALSE); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_LBUTTONDOWN) {
        ui_view_emit((UiViewEmitter *)GetWindowLongPtrW(view, GWLP_USERDATA), "click", "");
        return 0;
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(view, &ps);
        RECT r;
        GetClientRect(view, &r);
        HBRUSH green = CreateSolidBrush(RGB(0, 200, 0));
        FillRect(hdc, &r, green);
        DeleteObject(green);
        EndPaint(view, &ps);
        return 0;
    }
    return DefWindowProcW(view, message, w, l);
}

static HWND create(HWND parent, UiViewEmitter *emitter) {
    HWND view = CreateWindowExW(0, L"GlassStage", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, NULL,
                                GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(view, GWLP_USERDATA, (LONG_PTR)emitter);
    SetTimer(view, 1, 16, NULL);
    return view;
}
static void set(HWND view, const char *name, const char *value) { (void)view; (void)name; (void)value; }

UI_NATIVE_SETUP(stage) {
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"GlassStage";
    RegisterClassW(&wc);
    ui_register_view("stage", create, set);
}
