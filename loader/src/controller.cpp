// Cube World Expanded - gamepad support (XInput)
//
// The alpha only understands keyboard and mouse. The pad is read here and turned
// into DirectInput key presses and mouse movement (see dinput_hooks.cpp), so the
// game never knows a controller is involved. Every button is configurable in cwe.ini.
#include "common.h"
#include <cmath>
#include <cstring>

namespace cwe {

// Minimal XInput declarations so no SDK library is needed.
struct XGamepad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
struct XState { DWORD packet; XGamepad pad; };
typedef DWORD(WINAPI* XInputGetState_t)(DWORD, XState*);

enum : WORD {
    XB_DPAD_UP = 0x0001, XB_DPAD_DOWN = 0x0002, XB_DPAD_LEFT = 0x0004, XB_DPAD_RIGHT = 0x0008,
    XB_START = 0x0010, XB_BACK = 0x0020, XB_LTHUMB = 0x0040, XB_RTHUMB = 0x0080,
    XB_LB = 0x0100, XB_RB = 0x0200, XB_A = 0x1000, XB_B = 0x2000, XB_X = 0x4000, XB_Y = 0x8000,
};

static XInputGetState_t g_getState = nullptr;
static bool g_loaded = false;
static int g_padIndex = -1;
static DWORD g_nextScan = 0;
static LARGE_INTEGER g_freq, g_last;

struct KeyName { const char* name; int dik; };
static const KeyName kKeys[] = {
    {"ESCAPE",0x01},{"1",0x02},{"2",0x03},{"3",0x04},{"4",0x05},{"5",0x06},{"6",0x07},{"7",0x08},{"8",0x09},
    {"9",0x0A},{"0",0x0B},{"MINUS",0x0C},{"EQUALS",0x0D},{"BACK",0x0E},{"TAB",0x0F},{"Q",0x10},{"W",0x11},
    {"E",0x12},{"R",0x13},{"T",0x14},{"Y",0x15},{"U",0x16},{"I",0x17},{"O",0x18},{"P",0x19},{"RETURN",0x1C},
    {"ENTER",0x1C},{"LCONTROL",0x1D},{"CTRL",0x1D},{"A",0x1E},{"S",0x1F},{"D",0x20},{"F",0x21},{"G",0x22},
    {"H",0x23},{"J",0x24},{"K",0x25},{"L",0x26},{"LSHIFT",0x2A},{"SHIFT",0x2A},{"Z",0x2C},{"X",0x2D},
    {"C",0x2E},{"V",0x2F},{"B",0x30},{"N",0x31},{"M",0x32},{"RSHIFT",0x36},{"LALT",0x38},{"ALT",0x38},
    {"SPACE",0x39},{"CAPITAL",0x3A},{"F1",0x3B},{"F2",0x3C},{"F3",0x3D},{"F4",0x3E},{"F5",0x3F},{"F6",0x40},
    {"F7",0x41},{"F8",0x42},{"F9",0x43},{"F10",0x44},{"F11",0x57},{"F12",0x58},{"RCONTROL",0x9D},
    {"UP",0xC8},{"LEFT",0xCB},{"RIGHT",0xCD},{"DOWN",0xD0},{"MOUSE1",1000},{"MOUSE2",1001},{"MOUSE3",1002},
    {"NONE",-1},
};

int KeyNameToDik(const std::string& name) {
    std::string up;
    for (char ch : name) if (ch != ' ') up += (char)toupper((unsigned char)ch);
    for (const auto& k : kKeys) if (up == k.name) return k.dik;
    return -1;
}

static void Press(PadFrame& f, const std::string& name) {
    int dik = KeyNameToDik(name);
    if (dik >= 1000 && dik <= 1002) f.mouseBtn[dik - 1000] = true;
    else if (dik > 0 && dik < 256) f.keys[dik] = 1;
}

static void LoadXInput() {
    g_loaded = true;
    const wchar_t* dlls[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (auto d : dlls) {
        HMODULE m = LoadLibraryW(d);
        if (m && (g_getState = (XInputGetState_t)GetProcAddress(m, "XInputGetState"))) {
            Log("Controle: %s carregado", Narrow(d).c_str());
            break;
        }
    }
    if (!g_getState) Log("Controle: XInput indisponivel");
    QueryPerformanceFrequency(&g_freq);
}

static float Axis(SHORT v, float dead) {
    float f = v / 32767.0f;
    if (f < -1) f = -1;
    float a = fabsf(f);
    if (a < dead) return 0;
    return (f < 0 ? -1.f : 1.f) * (a - dead) / (1 - dead);
}

static bool g_wasConnected = false;

void ControllerPoll(PadFrame& f) {
    if (!g_loaded) LoadXInput();
    if (!g_getState) return;

    XState st;
    if (g_padIndex >= 0 && g_getState(g_padIndex, &st) != 0) g_padIndex = -1;
    if (g_padIndex < 0) {
        DWORD now = GetTickCount();
        if (now < g_nextScan) return;  // scanning disconnected pads is slow; do it twice a second
        g_nextScan = now + 500;
        for (int i = 0; i < 4; ++i) if (g_getState(i, &st) == 0) { g_padIndex = i; break; }
        if (g_padIndex < 0) {
            if (g_wasConnected) { Log("Controle desconectado"); g_wasConnected = false; }
            return;
        }
    }
    if (!g_wasConnected) { Log("Controle %d conectado", g_padIndex); g_wasConnected = true; }
    f.connected = true;
    const Config& c = Cfg();
    const XGamepad& p = st.pad;

    // Left stick -> WASD
    float lx = Axis(p.lx, c.stickDeadzone), ly = Axis(p.ly, c.stickDeadzone);
    if (ly > 0.35f) f.keys[0x11] = 1;   // W
    if (ly < -0.35f) f.keys[0x1F] = 1;  // S
    if (lx < -0.35f) f.keys[0x1E] = 1;  // A
    if (lx > 0.35f) f.keys[0x20] = 1;   // D

    // Right stick -> mouse movement, scaled by elapsed time so it is frame-rate independent.
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    double dt = g_last.QuadPart ? (double)(now.QuadPart - g_last.QuadPart) / g_freq.QuadPart : 0.0;
    g_last = now;
    if (dt > 0.1) dt = 0.1;
    float rx = Axis(p.rx, c.stickDeadzone), ry = Axis(p.ry, c.stickDeadzone);
    // Squared response: precise aim near the centre, fast turns at the edge.
    float sx = rx * fabsf(rx), sy = ry * fabsf(ry);
    double scale = c.lookSensitivity * 60.0 * dt;
    f.mouseDX = (float)(sx * scale);
    f.mouseDY = (float)((c.invertLookY ? sy : -sy) * scale);

    WORD b = p.buttons;
    if (b & XB_A) Press(f, c.btnA);
    if (b & XB_B) Press(f, c.btnB);
    if (b & XB_X) Press(f, c.btnX);
    if (b & XB_Y) Press(f, c.btnY);
    if (b & XB_LB) Press(f, c.btnLB);
    if (b & XB_RB) Press(f, c.btnRB);
    if (b & XB_BACK) Press(f, c.btnBack);
    if (b & XB_START) Press(f, c.btnStart);
    if (b & XB_LTHUMB) Press(f, c.btnLS);
    if (b & XB_RTHUMB) Press(f, c.btnRS);
    if (b & XB_DPAD_UP) Press(f, c.dpadUp);
    if (b & XB_DPAD_DOWN) Press(f, c.dpadDown);
    if (b & XB_DPAD_LEFT) Press(f, c.dpadLeft);
    if (b & XB_DPAD_RIGHT) Press(f, c.dpadRight);
    if (p.lt > 60) Press(f, c.trigLeft);
    if (p.rt > 60) Press(f, c.trigRight);
}

} // namespace cwe
