// Cube World Expanded - Direct3D 9 hooks
//
// Cube.exe calls Direct3DCreate9 through its import table. The returned object and
// the device it creates get a few vtable slots replaced:
//   IDirect3D9::CreateDevice    -> borderless/windowed, VSync, MSAA overrides
//   IDirect3DDevice9::Reset     -> same overrides + overlay resources
//   IDirect3DDevice9::Present   -> overlay menu, screenshots, FPS counter and limiter
//   IDirect3DDevice9::SetSamplerState -> anisotropic filtering
// Works the same on top of DXVK's d3d9.dll.
#include "common.h"
#include <d3d9.h>
#include <mmsystem.h>

namespace cwe {

void CutawayOnDevice(IDirect3DDevice9* dev);
void ViewOnDevice(IDirect3DDevice9* dev);
void ShadowsOnDevice(IDirect3DDevice9* dev);
void BackgroundOnDevice(IDirect3DDevice9* dev);
int RequestedClientWidth();
int RequestedClientHeight();

enum { VT_D3D_CREATEDEVICE = 16, VT_DEV_RESET = 16, VT_DEV_PRESENT = 17, VT_DEV_SETSAMPLERSTATE = 69 };

typedef IDirect3D9*(WINAPI* Direct3DCreate9_t)(UINT);
typedef HRESULT(STDMETHODCALLTYPE* CreateDevice_t)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
typedef HRESULT(STDMETHODCALLTYPE* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
typedef HRESULT(STDMETHODCALLTYPE* Present_t)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
typedef HRESULT(STDMETHODCALLTYPE* SetSamplerState_t)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);

static Direct3DCreate9_t o_Direct3DCreate9;
static CreateDevice_t o_CreateDevice;
static Reset_t o_Reset;
static Present_t o_Present;
static SetSamplerState_t o_SetSamplerState;

static IDirect3D9* g_d3d = nullptr;
static UINT g_adapter = 0;
static HWND g_deviceWindow = nullptr;
static int g_maxAniso = 16;

static void ApplyOverrides(D3DPRESENT_PARAMETERS* pp, D3DDEVTYPE type) {
    const Config& c = Cfg();
    if (pp->BackBufferWidth == 0 && RequestedClientWidth() > 0) {
        pp->BackBufferWidth = RequestedClientWidth();
        pp->BackBufferHeight = RequestedClientHeight();
    }
    if (c.borderless) {
        pp->Windowed = TRUE;
        pp->FullScreen_RefreshRateInHz = 0;
    }
    if (c.vsync == 0) pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    else if (c.vsync == 1) pp->PresentationInterval = D3DPRESENT_INTERVAL_ONE;

    if (c.msaa >= 0) {
        D3DMULTISAMPLE_TYPE want = c.msaa >= 2 ? (D3DMULTISAMPLE_TYPE)c.msaa : D3DMULTISAMPLE_NONE;
        D3DFORMAT fmt = pp->BackBufferFormat == D3DFMT_UNKNOWN ? D3DFMT_X8R8G8B8 : pp->BackBufferFormat;
        // Walk down until the driver accepts the sample count.
        while (want >= D3DMULTISAMPLE_2_SAMPLES && g_d3d &&
               FAILED(g_d3d->CheckDeviceMultiSampleType(g_adapter, type, fmt, pp->Windowed, want, nullptr)))
            want = (D3DMULTISAMPLE_TYPE)(want - 1);
        if (want < D3DMULTISAMPLE_2_SAMPLES) want = D3DMULTISAMPLE_NONE;
        pp->MultiSampleType = want;
        pp->MultiSampleQuality = 0;
        if (want != D3DMULTISAMPLE_NONE) {
            pp->SwapEffect = D3DSWAPEFFECT_DISCARD;
            pp->Flags &= ~D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
        }
    }
}

static void LogParams(const char* what, const D3DPRESENT_PARAMETERS* pp) {
    Log("%s: %ux%u janela=%d intervalo=0x%lX msaa=%d swap=%d fmt=%d hz=%u", what,
        pp->BackBufferWidth, pp->BackBufferHeight, pp->Windowed, pp->PresentationInterval,
        pp->MultiSampleType, pp->SwapEffect, pp->BackBufferFormat, pp->FullScreen_RefreshRateInHz);
}

// ---------------------------------------------------------------- frame timing
static LARGE_INTEGER g_freq, g_lastFrame;
static double g_fpsAccum = 0; static int g_fpsFrames = 0;

static double Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart / g_freq.QuadPart; }

static void LimitAndMeasure() {
    static double next = 0;
    static bool timerSet = false;
    if (!timerSet) { timeBeginPeriod(1); timerSet = true; }  // Sleep(1) really sleeps ~1 ms
    int limit = Cfg().fpsLimit;
    if (limit > 0) {
        double frame = 1.0 / limit;
        double now = Now();
        if (next == 0 || now - next > 0.25) next = now;  // resync after hitches/loading
        next += frame;
        const double from = Now();
        while (true) {
            double remain = next - Now();
            if (remain <= 0) break;
            if (remain > 0.002) Sleep(1); else YieldProcessor();
        }
        PerfSleep((Now() - from) * 1000.0);
    }
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    if (g_lastFrame.QuadPart) {
        double dt = (double)(t.QuadPart - g_lastFrame.QuadPart) / g_freq.QuadPart;
        Stats& s = GetStats();
        s.frameMs = dt * 1000.0;
        s.history[s.historyPos] = (float)s.frameMs;
        s.historyPos = (s.historyPos + 1) % 120;
        PerfFrame(s.frameMs, MiniMapVisible() && !BigMapVisible());
        g_fpsAccum += dt; g_fpsFrames++;
        if (g_fpsAccum >= 0.5) { s.fps = g_fpsFrames / g_fpsAccum; g_fpsAccum = 0; g_fpsFrames = 0; }
    }
    g_lastFrame = t;
}

// ---------------------------------------------------------------- device hooks
static HRESULT STDMETHODCALLTYPE Hook_SetSamplerState(IDirect3DDevice9* dev, DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) {
    int aniso = Cfg().anisotropy;
    if (aniso > 1 && type == D3DSAMP_MINFILTER && value == D3DTEXF_LINEAR) {
        if (aniso > g_maxAniso) aniso = g_maxAniso;
        o_SetSamplerState(dev, sampler, D3DSAMP_MAXANISOTROPY, aniso);
        value = D3DTEXF_ANISOTROPIC;
    }
    return o_SetSamplerState(dev, sampler, type, value);
}

static HRESULT STDMETHODCALLTYPE Hook_Present(IDirect3DDevice9* dev, const RECT* src, const RECT* dst, HWND wnd, const RGNDATA* dirty) {
    OverlayOnPresent(dev);
    const double from = Now();
    HRESULT hr = o_Present(dev, src, dst, wnd, dirty);
    PerfCard((Now() - from) * 1000.0);
    CutawayNewFrame();
    ShadowsNewFrame();
    LimitAndMeasure();
    return hr;
}

static HRESULT STDMETHODCALLTYPE Hook_Reset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    LogParams("Reset (jogo)", pp);
    ApplyOverrides(pp, D3DDEVTYPE_HAL);
    LogParams("Reset (CWE)", pp);
    OverlayOnReset(true);
    ShadowsOnReset();
    HRESULT hr = o_Reset(dev, pp);
    if (SUCCEEDED(hr)) {
        SetBackBufferSize(pp->BackBufferWidth, pp->BackBufferHeight);
        GetStats().windowed = pp->Windowed != FALSE;
        ApplyBorderless(g_deviceWindow);
    } else {
        Log("Reset falhou: 0x%08lX", hr);
    }
    OverlayOnReset(false);
    return hr;
}

static HRESULT STDMETHODCALLTYPE Hook_CreateDevice(IDirect3D9* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                                   D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    g_adapter = adapter;
    LogParams("CreateDevice (jogo)", pp);
    D3DPRESENT_PARAMETERS original = *pp;
    ApplyOverrides(pp, type);
    LogParams("CreateDevice (CWE)", pp);
    HRESULT hr = o_CreateDevice(d3d, adapter, type, focus, flags, pp, out);
    if (FAILED(hr)) {
        // Never block the game from starting: retry with its own parameters.
        Log("CreateDevice falhou com as mudancas (0x%08lX), tentando com os parametros do jogo", hr);
        *pp = original;
        hr = o_CreateDevice(d3d, adapter, type, focus, flags, pp, out);
    }
    if (FAILED(hr) || !out || !*out) { Log("CreateDevice falhou: 0x%08lX", hr); return hr; }

    IDirect3DDevice9* dev = *out;
    D3DCAPS9 caps;
    if (SUCCEEDED(dev->GetDeviceCaps(&caps)) && caps.MaxAnisotropy > 0) g_maxAniso = (int)caps.MaxAnisotropy;

    if (!o_Reset)   o_Reset   = (Reset_t)HookVTable(dev, VT_DEV_RESET, (void*)Hook_Reset);
    if (!o_Present) o_Present = (Present_t)HookVTable(dev, VT_DEV_PRESENT, (void*)Hook_Present);
    CutawayOnDevice(dev);
    ViewOnDevice(dev);
    ShadowsOnDevice(dev);
    BackgroundOnDevice(dev);
    if (!o_SetSamplerState) o_SetSamplerState = (SetSamplerState_t)HookVTable(dev, VT_DEV_SETSAMPLERSTATE, (void*)Hook_SetSamplerState);

    g_deviceWindow = pp->hDeviceWindow ? pp->hDeviceWindow : focus;
    SetBackBufferSize(pp->BackBufferWidth, pp->BackBufferHeight);
    GetStats().windowed = pp->Windowed != FALSE;
    ApplyBorderless(g_deviceWindow);
    OverlayOnCreateDevice(dev, g_deviceWindow);
    Log("Dispositivo D3D9 pronto (aniso max %d)", g_maxAniso);
    return hr;
}

static IDirect3D9* WINAPI Hook_Direct3DCreate9(UINT sdk) {
    IDirect3D9* d3d = o_Direct3DCreate9(sdk);
    if (!d3d) return d3d;
    g_d3d = d3d;
    if (!o_CreateDevice) o_CreateDevice = (CreateDevice_t)HookVTable(d3d, VT_D3D_CREATEDEVICE, (void*)Hook_CreateDevice);
    D3DADAPTER_IDENTIFIER9 id;
    if (SUCCEEDED(d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id))) {
        lstrcpynA(GetStats().adapter, id.Description, sizeof(GetStats().adapter));
        Log("Placa de video: %s", id.Description);
    }
    char path[MAX_PATH];
    HMODULE m = GetModuleHandleW(L"d3d9.dll");
    if (m && GetModuleFileNameA(m, path, MAX_PATH)) Log("d3d9.dll em uso: %s", path);
    return d3d;
}

void InstallD3D9Hooks() {
    QueryPerformanceFrequency(&g_freq);
    o_Direct3DCreate9 = (Direct3DCreate9_t)HookIAT(GetModuleHandleW(nullptr), "d3d9.dll", "Direct3DCreate9", (void*)Hook_Direct3DCreate9);
    Log("Hook Direct3DCreate9: %s", o_Direct3DCreate9 ? "ok" : "FALHOU");
}

} // namespace cwe
