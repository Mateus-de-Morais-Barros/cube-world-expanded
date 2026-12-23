// Cube World Expanded - window handling
//
// * Borderless fullscreen: the game window becomes a popup that covers the whole
//   monitor, and the D3D9 device is always created in windowed mode (see d3d9_hooks.cpp).
//   Alt-Tab is instant and a second monitor stays usable.
// * If the game resolution differs from the monitor, the image is stretched and every
//   mouse coordinate the game reads is scaled back to its own resolution.
// * Window title, DPI awareness and the window procedure used by the overlay menu.
#include "common.h"

namespace cwe {

static HWND g_hwnd = nullptr;
static WNDPROC g_origProc = nullptr;
static int g_bbW = 0, g_bbH = 0;          // game resolution (back buffer)
static RECT g_monitor = {0, 0, 0, 0};     // monitor rectangle in screen pixels
static int g_requestedClientW = 0, g_requestedClientH = 0;

HWND GameWindow() { return g_hwnd; }

typedef HWND(WINAPI* CreateWindowExW_t)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef BOOL(WINAPI* GetClientRect_t)(HWND, LPRECT);
typedef BOOL(WINAPI* PointConv_t)(HWND, LPPOINT);
typedef BOOL(WINAPI* SetCursorPos_t)(int, int);
typedef BOOL(WINAPI* GetCursorPos_t)(LPPOINT);
static CreateWindowExW_t o_CreateWindowExW;
static GetClientRect_t o_GetClientRect;
static PointConv_t o_ScreenToClient, o_ClientToScreen;
static SetCursorPos_t o_SetCursorPos;

static bool Scaling() {
    if (!Cfg().borderless || !g_hwnd || g_bbW <= 0 || g_bbH <= 0) return false;
    int mw = g_monitor.right - g_monitor.left, mh = g_monitor.bottom - g_monitor.top;
    return mw > 0 && mh > 0 && (mw != g_bbW || mh != g_bbH);
}

static void ToGame(POINT* p) {  // real client pixels -> game pixels
    int mw = g_monitor.right - g_monitor.left, mh = g_monitor.bottom - g_monitor.top;
    p->x = MulDiv(p->x, g_bbW, mw);
    p->y = MulDiv(p->y, g_bbH, mh);
}
static void ToReal(POINT* p) {  // game pixels -> real client pixels
    int mw = g_monitor.right - g_monitor.left, mh = g_monitor.bottom - g_monitor.top;
    p->x = MulDiv(p->x, mw, g_bbW);
    p->y = MulDiv(p->y, mh, g_bbH);
}

void SetBackBufferSize(int w, int h) {
    g_bbW = w; g_bbH = h;
    GetStats().bbWidth = w; GetStats().bbHeight = h;
}

static void UpdateMonitorRect(HWND hwnd, const RECT* hint) {
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY)
                        : MonitorFromRect(hint, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof(mi) };
    if (GetMonitorInfoW(mon, &mi)) g_monitor = mi.rcMonitor;
}

void ApplyBorderless(HWND hwnd) {
    if (!hwnd || !Cfg().borderless) return;
    UpdateMonitorRect(hwnd, nullptr);
    SetWindowLongPtrW(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, WS_EX_APPWINDOW);
    SetWindowPos(hwnd, HWND_TOP, g_monitor.left, g_monitor.top,
                 g_monitor.right - g_monitor.left, g_monitor.bottom - g_monitor.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

static LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (Scaling()) {
        switch (msg) {
        case WM_SIZE:
            lp = MAKELPARAM(g_bbW, g_bbH);
            break;
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_RBUTTONDOWN:
        case WM_RBUTTONUP: case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_LBUTTONDBLCLK: {
            POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
            ToGame(&p);
            lp = MAKELPARAM(p.x, p.y);
            break;
        }
        }
    }
    // The overlay sees coordinates already in the game's resolution.
    bool handled = false;
    LRESULT r = OverlayWndProc(hwnd, msg, wp, lp, &handled);
    if (handled) return r;

    // Some drivers resize the window when the device is reset: keep it covering the monitor.
    if (msg == WM_WINDOWPOSCHANGING && Cfg().borderless && g_monitor.right > g_monitor.left && !IsIconic(hwnd)) {
        auto wpos = (WINDOWPOS*)lp;
        bool minimizing = wpos->x <= -30000 || wpos->y <= -30000;
        if (!minimizing && (!(wpos->flags & SWP_NOSIZE) || !(wpos->flags & SWP_NOMOVE))) {
            wpos->x = g_monitor.left; wpos->y = g_monitor.top;
            wpos->cx = g_monitor.right - g_monitor.left; wpos->cy = g_monitor.bottom - g_monitor.top;
        }
    }
    return CallWindowProcW(g_origProc, hwnd, msg, wp, lp);
}

static void SetDpiAwareness() {
    static bool done = false;
    if (done || !Cfg().dpiAware) return;
    done = true;
    HMODULE user = GetModuleHandleW(L"user32.dll");
    typedef BOOL(WINAPI* SetCtx_t)(HANDLE);
    auto setCtx = (SetCtx_t)GetProcAddress(user, "SetProcessDpiAwarenessContext");
    if (setCtx && setCtx((HANDLE)-4 /* PER_MONITOR_AWARE_V2 */)) { Log("DPI: per-monitor v2"); return; }
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    typedef HRESULT(WINAPI* SetAwareness_t)(int);
    auto setAwareness = shcore ? (SetAwareness_t)GetProcAddress(shcore, "SetProcessDpiAwareness") : nullptr;
    if (setAwareness && SUCCEEDED(setAwareness(2))) { Log("DPI: per-monitor"); return; }
    SetProcessDPIAware();
    Log("DPI: system aware");
}

static HWND WINAPI Hook_CreateWindowExW(DWORD exStyle, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y,
                                        int w, int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    SetDpiAwareness();
    if (parent) return o_CreateWindowExW(exStyle, cls, title, style, x, y, w, h, parent, menu, inst, param);

    // Remember the client size the game wanted (windowed mode passes the outer size).
    RECT frame = {0, 0, 0, 0};
    AdjustWindowRectEx(&frame, style, FALSE, exStyle);
    g_requestedClientW = w - (frame.right - frame.left);
    g_requestedClientH = h - (frame.bottom - frame.top);
    Log("CreateWindowExW: estilo=0x%08lX %dx%d (cliente %dx%d)", style, w, h, g_requestedClientW, g_requestedClientH);

    const wchar_t* newTitle = Cfg().windowTitle.empty() ? title : Cfg().windowTitle.c_str();
    if (Cfg().borderless) {
        RECT want = { x == CW_USEDEFAULT ? 0 : x, y == CW_USEDEFAULT ? 0 : y, 0, 0 };
        want.right = want.left + 1; want.bottom = want.top + 1;
        UpdateMonitorRect(nullptr, &want);
        style = WS_POPUP | (style & WS_VISIBLE);
        exStyle = WS_EX_APPWINDOW;
        x = g_monitor.left; y = g_monitor.top;
        w = g_monitor.right - g_monitor.left; h = g_monitor.bottom - g_monitor.top;
    }
    HWND hwnd = o_CreateWindowExW(exStyle, cls, newTitle, style, x, y, w, h, parent, menu, inst, param);
    if (hwnd) {
        g_hwnd = hwnd;
        g_origProc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
        Log("Janela do jogo criada: %p", hwnd);
    }
    return hwnd;
}

int RequestedClientWidth() { return g_requestedClientW; }
int RequestedClientHeight() { return g_requestedClientH; }

static BOOL WINAPI Hook_GetClientRect(HWND hwnd, LPRECT r) {
    if (hwnd == g_hwnd && Scaling() && r) {
        r->left = 0; r->top = 0; r->right = g_bbW; r->bottom = g_bbH;
        return TRUE;
    }
    return o_GetClientRect(hwnd, r);
}

static BOOL WINAPI Hook_ScreenToClient(HWND hwnd, LPPOINT p) {
    BOOL ok = o_ScreenToClient(hwnd, p);
    if (ok && hwnd == g_hwnd && Scaling()) ToGame(p);
    return ok;
}

static BOOL WINAPI Hook_ClientToScreen(HWND hwnd, LPPOINT p) {
    if (hwnd == g_hwnd && Scaling() && p) {
        POINT q = *p; ToReal(&q);
        BOOL ok = o_ClientToScreen(hwnd, &q);
        *p = q;
        return ok;
    }
    return o_ClientToScreen(hwnd, p);
}

static BOOL WINAPI Hook_SetCursorPos(int x, int y) {
    if (MenuOpen() || StrategyOn()) return TRUE;  // let the mouse move freely while our menu is open
    return o_SetCursorPos(x, y);
}

void InstallWindowHooks() {
    HMODULE exe = GetModuleHandleW(nullptr);
    o_CreateWindowExW = (CreateWindowExW_t)HookIAT(exe, "USER32.dll", "CreateWindowExW", (void*)Hook_CreateWindowExW);
    o_GetClientRect   = (GetClientRect_t)HookIAT(exe, "USER32.dll", "GetClientRect", (void*)Hook_GetClientRect);
    o_ScreenToClient  = (PointConv_t)HookIAT(exe, "USER32.dll", "ScreenToClient", (void*)Hook_ScreenToClient);
    o_ClientToScreen  = (PointConv_t)HookIAT(exe, "USER32.dll", "ClientToScreen", (void*)Hook_ClientToScreen);
    o_SetCursorPos    = (SetCursorPos_t)HookIAT(exe, "USER32.dll", "SetCursorPos", (void*)Hook_SetCursorPos);
    // Fall back to the real functions if an import was not found.
    if (!o_GetClientRect) o_GetClientRect = GetClientRect;
    if (!o_ScreenToClient) o_ScreenToClient = ScreenToClient;
    if (!o_ClientToScreen) o_ClientToScreen = ClientToScreen;
    if (!o_SetCursorPos) o_SetCursorPos = SetCursorPos;
    Log("Hooks de janela: CreateWindowExW=%s", o_CreateWindowExW ? "ok" : "FALHOU");
}

} // namespace cwe
