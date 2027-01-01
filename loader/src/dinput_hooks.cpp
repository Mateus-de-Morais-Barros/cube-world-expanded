// Cube World Expanded - DirectInput hooks
//
// The game reads keyboard and mouse through DirectInput 8. Because this DLL *is*
// dinput8.dll for the game, every device it creates passes through here:
//   * while the overlay menu is open the game receives no input;
//   * a gamepad (XInput) is translated into keyboard keys and mouse movement.
#include "common.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <cstring>

namespace cwe {

enum { VT_DI_CREATEDEVICE = 3, VT_DEV_ACQUIRE = 7, VT_DEV_GETSTATE = 9, VT_DEV_GETDATA = 10, VT_DEV_SETCOOP = 13 };

static const GUID kSysKeyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
static const GUID kSysMouse    = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };

enum DevKind { KIND_OTHER, KIND_KEYBOARD, KIND_MOUSE };
struct DevInfo { void* dev; DevKind kind; DWORD coop; bool usesState; bool usesData; };
static DevInfo g_devs[16];
static int g_devCount = 0;

static DevInfo* Find(void* dev) {
    for (int i = 0; i < g_devCount; ++i) if (g_devs[i].dev == dev) return &g_devs[i];
    return nullptr;
}

typedef HRESULT(STDMETHODCALLTYPE* DICreateDevice_t)(void*, REFGUID, void**, LPUNKNOWN);
typedef HRESULT(STDMETHODCALLTYPE* Acquire_t)(void*);
typedef HRESULT(STDMETHODCALLTYPE* GetState_t)(void*, DWORD, LPVOID);
typedef HRESULT(STDMETHODCALLTYPE* GetData_t)(void*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* SetCoop_t)(void*, HWND, DWORD);
static DICreateDevice_t o_CreateDevice;
static Acquire_t o_Acquire;
static GetState_t o_GetState;
static GetData_t o_GetData;
static SetCoop_t o_SetCoop;

static PadFrame g_pad;
static double g_accX = 0, g_accY = 0;  // look movement waiting for the next mouse read

static void RefreshPad() {
    g_pad = PadFrame();
    if (Cfg().controller) ControllerPoll(g_pad);
    g_accX += g_pad.mouseDX;
    g_accY += g_pad.mouseDY;
    if (!g_pad.connected) g_accX = g_accY = 0;
}

static bool g_autoRun = false;
bool AutoRunActive() { return g_autoRun; }

// Toggle key and cancelling (W/S), then keeps W pressed for the game. Runs on every keyboard
// read, after the gamepad was merged in, so the toggle can also be bound to a pad button.
static void AutoRun(BYTE* keys, bool acceptKeys) {
    const int W = 0x11, S = 0x1F;
    static bool wasToggle = false, wasMove = false;
    int key = KeyNameToDik(Cfg().autoRunKey);
    bool toggle = key > 0 && key < 256 && (keys[key] & 0x80);
    bool move = ((keys[W] | keys[S]) & 0x80) != 0;
    if (acceptKeys && !TypingInGame()) {
        if (g_autoRun && move && !wasMove) g_autoRun = false;
        if (toggle && !wasToggle) {
            g_autoRun = !g_autoRun;
            OverlaySetStatus(g_autoRun ? "Andar sozinho: ligado" : "Andar sozinho: desligado");
        }
    }
    wasToggle = toggle;
    wasMove = move;
    if (key <= 0) g_autoRun = false;
    // Walking to a point of the map: any movement key takes the control back.
    double tx, ty;
    if (WalkTarget(&tx, &ty)) {
        const int A = 0x1E, D = 0x20, SPACE = 0x39;
        if (acceptKeys && !TypingInGame() && ((keys[W] | keys[S] | keys[A] | keys[D]) & 0x80)) {
            StopWalking("Caminhada cancelada");
        } else {
            g_autoRun = false;
            keys[W] |= 0x80;
            if (WalkJump()) keys[SPACE] |= 0x80;
        }
    }
    if (g_autoRun) keys[W] |= 0x80;
}

// Shift made the character walk slowly; now it rolls, like the middle button. The game reads the
// keyboard and then the mouse, once per frame each (0x4C91EF, 0x4C92CA). Not while typing, nor
// with the cursor on the screen (Shift + right click puts a pet in a slot).
static bool g_shiftRoll = false;
static void ShiftToRoll(BYTE* keys) {
    const int SHIFT = 0x2A;
    typedef bool(__thiscall * CursorShown_t)(void* gc);
    void* gc = GameControllerPtr();
    g_shiftRoll = (keys[SHIFT] & 0x80) && gc && !TypingInGame() && !(*(CursorShown_t**)gc)[1](gc);
    keys[SHIFT] = 0;
}

static HRESULT STDMETHODCALLTYPE Hook_GetState(void* dev, DWORD size, LPVOID data) {
    HRESULT hr = o_GetState(dev, size, data);
    DevInfo* info = Find(dev);
    if (info) info->usesState = true;
    bool keyboard = info && info->kind == KIND_KEYBOARD && data && size >= 256;
    if (MenuOpen()) {
        if (data) memset(data, 0, size);
        if (keyboard) AutoRun((BYTE*)data, false);  // keep walking while the menu is open
        return DI_OK;
    }
    if (StrategyOn() && data && info && (info->kind == KIND_MOUSE || info->kind == KIND_KEYBOARD)) { memset(data, 0, size); return DI_OK; }
    if (FAILED(hr) || !info || !data) return hr;
    // Clicks on our panel/buttons inside the game's screens must not reach the game.
    if (info->kind == KIND_MOUSE && size >= sizeof(DIMOUSESTATE) && OverlayWantsMouse()) {
        auto ms = (DIMOUSESTATE*)data;
        for (int b = 0; b < 4; ++b) ms->rgbButtons[b] = 0;
    }
    if (Cfg().controller) {
        RefreshPad();
        if (g_pad.connected && keyboard) {
            auto keys = (BYTE*)data;
            for (int i = 0; i < 256; ++i) if (g_pad.keys[i]) keys[i] |= 0x80;
        } else if (g_pad.connected && info->kind == KIND_MOUSE && size >= sizeof(DIMOUSESTATE)) {
            auto ms = (DIMOUSESTATE*)data;
            long dx = (long)g_accX, dy = (long)g_accY;  // keep the fraction for the next frame
            ms->lX += dx; ms->lY += dy;
            g_accX -= dx; g_accY -= dy;
            for (int b = 0; b < 3; ++b) if (g_pad.mouseBtn[b]) ms->rgbButtons[b] |= 0x80;
        }
    }
    if (keyboard) { AutoRun((BYTE*)data, true); SelectorKeys((BYTE*)data); InteractKey((BYTE*)data); ShiftToRoll((BYTE*)data); }
    // Placing something: the clicks are for that, not for attacking.
    if (BuildPlacing() && info->kind == KIND_MOUSE && size >= sizeof(DIMOUSESTATE)) ((DIMOUSESTATE*)data)->rgbButtons[0] = ((DIMOUSESTATE*)data)->rgbButtons[1] = 0;
    if (g_shiftRoll && info->kind == KIND_MOUSE && size >= sizeof(DIMOUSESTATE)) ((DIMOUSESTATE*)data)->rgbButtons[2] |= 0x80;
    return hr;
}

static HRESULT STDMETHODCALLTYPE Hook_GetData(void* dev, DWORD objSize, LPDIDEVICEOBJECTDATA data, LPDWORD inOut, DWORD flags) {
    HRESULT hr = o_GetData(dev, objSize, data, inOut, flags);
    DevInfo* info = Find(dev);
    if (info) info->usesData = true;
    if ((MenuOpen() || (StrategyOn() && info && (info->kind == KIND_MOUSE || info->kind == KIND_KEYBOARD))) && inOut) {
        *inOut = 0;  // drop buffered events while the menu is open
        return DI_OK;
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE Hook_Acquire(void* dev) {
    DevInfo* info = Find(dev);
    if ((MenuOpen() || StrategyOn()) && info && info->kind == KIND_MOUSE && (info->coop & DISCL_EXCLUSIVE)) return DI_OK;
    return o_Acquire(dev);
}

static HRESULT STDMETHODCALLTYPE Hook_SetCoop(void* dev, HWND hwnd, DWORD flags) {
    DevInfo* info = Find(dev);
    if (info) info->coop = flags;
    Log("DirectInput SetCooperativeLevel: dispositivo %s flags=0x%lX",
        info ? (info->kind == KIND_KEYBOARD ? "teclado" : info->kind == KIND_MOUSE ? "mouse" : "outro") : "?", flags);
    return o_SetCoop(dev, hwnd, flags);
}

static HRESULT STDMETHODCALLTYPE Hook_CreateDevice(void* di, REFGUID guid, void** out, LPUNKNOWN outer) {
    HRESULT hr = o_CreateDevice(di, guid, out, outer);
    if (FAILED(hr) || !out || !*out) return hr;
    void* dev = *out;
    DevKind kind = IsEqualGUID(guid, kSysKeyboard) ? KIND_KEYBOARD : IsEqualGUID(guid, kSysMouse) ? KIND_MOUSE : KIND_OTHER;
    if (g_devCount < 16) g_devs[g_devCount++] = { dev, kind, 0, false, false };
    if (!o_GetState) o_GetState = (GetState_t)HookVTable(dev, VT_DEV_GETSTATE, (void*)Hook_GetState);
    if (!o_GetData)  o_GetData  = (GetData_t)HookVTable(dev, VT_DEV_GETDATA, (void*)Hook_GetData);
    if (!o_Acquire)  o_Acquire  = (Acquire_t)HookVTable(dev, VT_DEV_ACQUIRE, (void*)Hook_Acquire);
    if (!o_SetCoop)  o_SetCoop  = (SetCoop_t)HookVTable(dev, VT_DEV_SETCOOP, (void*)Hook_SetCoop);
    Log("DirectInput: dispositivo criado (%s)", kind == KIND_KEYBOARD ? "teclado" : kind == KIND_MOUSE ? "mouse" : "outro");
    return hr;
}

void OnDirectInputCreated(void* di) {
    if (!o_CreateDevice) o_CreateDevice = (DICreateDevice_t)HookVTable(di, VT_DI_CREATEDEVICE, (void*)Hook_CreateDevice);
    Log("DirectInput8 criado");
}

// Called by the overlay when the menu opens or closes.
void InputMenuToggled(bool open) {
    for (int i = 0; i < g_devCount; ++i) {
        DevInfo& d = g_devs[i];
        if (d.kind != KIND_MOUSE || !(d.coop & DISCL_EXCLUSIVE)) continue;
        auto dev = (IDirectInputDevice8W*)d.dev;
        if (open) dev->Unacquire(); else o_Acquire(d.dev);
    }
}

const char* InputModeDescription() {
    static char buf[160];
    bool kState = false, kData = false, mState = false, mData = false;
    for (int i = 0; i < g_devCount; ++i) {
        if (g_devs[i].kind == KIND_KEYBOARD) { kState |= g_devs[i].usesState; kData |= g_devs[i].usesData; }
        if (g_devs[i].kind == KIND_MOUSE) { mState |= g_devs[i].usesState; mData |= g_devs[i].usesData; }
    }
    wsprintfA(buf, "teclado: %s%s | mouse: %s%s", kState ? "estado " : "", kData ? "buffer" : "",
              mState ? "estado " : "", mData ? "buffer" : "");
    return buf;
}

} // namespace cwe
