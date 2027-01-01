// Cube World Expanded - see the player through walls, trees and ceilings
//
// The world is drawn with one pixel shader (bytecode at 0x6FEB50). When the game creates it we
// hand the driver a copy with a few instructions more, which discard a pixel when it is
//   nearer to the camera than the player, inside a circle around the player on the screen, and
//   above the player's feet (so the floor never opens up).
// The circle only opens while something hides the player.
// The vertex shader already provides "camera - point" in TEXCOORD3, in blocks.
//
// The same shader draws creatures and objects, so the cut is switched on only while the terrain
// pieces of the main scene are drawn: 0x4B1D40 sets the matrices of each piece and 0x4B1E10 is
// the first call after the pieces of a zone.
//
// Camera: 0x5A35D0(world, from, direction, max, solid, 1) returns how far a ray goes until a solid
// block. 0x49C997 uses it to pull the camera in front of walls and 0x49CB74 to take it out of
// solid blocks (it measures how far the ray goes while the blocks are solid = 1 or not = 0);
// with the cut both are skipped while the camera is above the player. When it ends
// up inside the rock (caves, dungeons) the circle becomes the whole screen: only the floor and
// what is behind the player stay, like a model without its front.
#include "common.h"
#include <d3d9.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace cwe {

void ShadowsOnPixelShader(IDirect3DDevice9* dev, const std::vector<DWORD>& code, IDirect3DPixelShader9* made,
                          HRESULT(STDMETHODCALLTYPE* create)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**));
void ShadowsOnTerrain(const float* view, const float* proj);

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }
template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

static IDirect3DDevice9* g_dev = nullptr;
static bool g_shaderOk = false, g_on = false;
static DWORD g_insideTick = 0;  // last time the camera was inside a solid block

// ---------------------------------------------------------------- shader
// D3D9 bytecode. Registers added: r4, v3 = TEXCOORD3, vPos, c20..c22.
//   c20 = centre x, centre y (pixels), radius^2, nearest distance^2 that stays (-1 = no cut)
//   c21 = height below the camera from which nothing is cut, softness of the border (pixels^2)
//   c22 = constants of the border's noise
enum { R = 0, V = 1, C = 2, VPOS = 17 };
enum { X = 1, Y = 2, Z = 4, W = 8, XYZ = 7, XYZW = 15 };
static DWORD RegType(int type) { return 0x80000000u | ((DWORD)(type & 7) << 28) | ((DWORD)(type & 0x18) << 8); }
static DWORD Dst(int type, int n, int mask) { return RegType(type) | ((DWORD)mask << 16) | (DWORD)n; }
static DWORD Src(int type, int n, const char* sw = "xyzw", bool negative = false) {
    DWORD s = 0;
    for (int i = 0; i < 4; ++i) {
        int c = sw[i] == 'x' ? 0 : sw[i] == 'y' ? 1 : sw[i] == 'z' ? 2 : 3;
        s |= (DWORD)c << (16 + 2 * i);
    }
    return RegType(type) | s | (negative ? 0x01000000u : 0) | (DWORD)n;
}

static int Length(const DWORD* code) {  // in DWORDs, end token included
    int p = 1;
    while (code[p] != 0x0000FFFF) {
        DWORD op = code[p] & 0xFFFF;
        p += 1 + (int)(op == 0xFFFE ? (code[p] >> 16) & 0x7FFF : (code[p] >> 24) & 15);
        if (p > 4096) return 0;
    }
    return p + 1;
}

// Copy of a ps_3_0 shader with the test in front of its instructions. Empty if it is not
// the kind of shader expected.
std::vector<DWORD> CutawayShader(const DWORD* code) {
    std::vector<DWORD> out;
    int size = code[0] == 0xFFFF0300 ? Length(code) : 0;
    if (!size) return out;
    int p = 1;  // skip comments (0xFFFE), def (81) and dcl (31)
    while (true) {
        DWORD op = code[p] & 0xFFFF;
        if (op == 0xFFFE) p += 1 + (int)((code[p] >> 16) & 0x7FFF);
        else if (op == 81 || op == 31) p += 1 + (int)((code[p] >> 24) & 15);
        else break;
    }
    enum { MOV = 1, ADD = 2, MAD = 4, MUL = 5, DP3 = 8, MAX_ = 11, FRC = 19, DCL = 31, KILL = 65, DP2ADD = 90 };
    out.assign(code, code + p);
    auto op = [&](DWORD o, std::initializer_list<DWORD> args) {
        out.push_back(o | ((DWORD)args.size() << 24));
        out.insert(out.end(), args.begin(), args.end());
    };
    op(DCL, { 0x80000005u | (3u << 16), Dst(V, 3, XYZ) });
    op(DCL, { 0x80000000u, Dst(VPOS, 0, X | Y) });
    op(DP3, { Dst(R, 4, X), Src(V, 3), Src(V, 3) });
    op(ADD, { Dst(R, 4, X), Src(R, 4, "xxxx"), Src(C, 20, "wwww", true) });       // x < 0: nearer than the player
    op(ADD, { Dst(R, 4, Y | Z), Src(VPOS, 0, "xxyy"), Src(C, 20, "xxyy", true) });
    op(MUL, { Dst(R, 4, Y | Z), Src(R, 4), Src(R, 4) });
    op(ADD, { Dst(R, 4, Y), Src(R, 4, "yyyy"), Src(R, 4, "zzzz") });
    op(DP2ADD, { Dst(R, 4, W), Src(VPOS, 0), Src(C, 22), Src(C, 22, "zzzz") });
    op(FRC, { Dst(R, 4, W), Src(R, 4, "wwww") });
    op(MAD, { Dst(R, 4, Y), Src(R, 4, "wwww"), Src(C, 21, "yyyy"), Src(R, 4, "yyyy") });
    op(ADD, { Dst(R, 4, Y), Src(R, 4, "yyyy"), Src(C, 20, "zzzz", true) });       // y < 0: inside the circle
    op(ADD, { Dst(R, 4, Z), Src(V, 3, "zzzz"), Src(C, 21, "xxxx", true) });       // z < 0: above the feet
    op(MAX_, { Dst(R, 4, X), Src(R, 4, "xxxx"), Src(R, 4, "yyyy") });
    op(MAX_, { Dst(R, 4, X), Src(R, 4, "xxxx"), Src(R, 4, "zzzz") });
    op(MOV, { Dst(R, 4, XYZW), Src(R, 4, "xxxx") });
    op(KILL, { Dst(R, 4, XYZW) });
    out.insert(out.end(), code + p, code + size);
    return out;
}

typedef HRESULT(STDMETHODCALLTYPE* CreatePixelShader_t)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**);
static CreatePixelShader_t o_CreatePixelShader = nullptr;

static HRESULT STDMETHODCALLTYPE Hook_CreatePixelShader(IDirect3DDevice9* dev, const DWORD* code, IDirect3DPixelShader9** out) {
    if (code == (const DWORD*)Addr(0x6FEB50)) {
        std::vector<DWORD> cut = CutawayShader(code);
        HRESULT hr = cut.empty() ? E_FAIL : o_CreatePixelShader(dev, cut.data(), out);
        g_shaderOk = SUCCEEDED(hr);
        Log("Recorte: shader %s", g_shaderOk ? "ok" : "recusado pela placa, usando o original");
        ShadowsOnPixelShader(dev, g_shaderOk ? cut : std::vector<DWORD>(code, code + Length(code)), g_shaderOk ? *out : nullptr, o_CreatePixelShader);
        if (g_shaderOk) { g_dev = dev; g_on = true; return hr; }
    }
    return o_CreatePixelShader(dev, code, out);
}

void CutawayOnDevice(IDirect3DDevice9* dev) {
    if (!o_CreatePixelShader) o_CreatePixelShader = (CreatePixelShader_t)HookVTable(dev, 106, (void*)Hook_CreatePixelShader);
}

// ---------------------------------------------------------------- when to cut
static void Off() {
    if (!g_shaderOk || !g_dev || !g_on) return;
    const float none[12] = { 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0, 0 };
    g_dev->SetPixelShaderConstantF(20, none, 3);
    g_on = false;
}

void CutawayNewFrame() { g_on = true; Off(); }  // the constants are lost when the device is reset

static double Blocks(void* obj, unsigned off) { return (double)Field<int64_t>(obj, off) / 65536.0; }

typedef float(__thiscall * Ray_t)(void* world, const void* from, const void* dir, float max, int a, int b);

// Is there terrain between the player and the camera? The ray goes from the chest and from the
// head; it returns the distance to the first solid block, negative if there is none.
static bool Hidden(void* gc, const double* at, float tall, double dx, double dy, double dz, double dist) {
    float dir[3] = { (float)(dx / dist), (float)(dy / dist), (float)(dz / dist) };
    int64_t from[3];
    for (int i = 0; i < 3; ++i) from[i] = (int64_t)(at[i] * 65536.0);
    for (int i = 0; i < 2; ++i) {
        float hit = ((Ray_t)Addr(0x5A35D0))((char*)gc + 0x2E4, from, dir, (float)dist, 0, 1);
        if (hit >= 0 && hit < dist - 1.0) return true;
        from[2] += (int64_t)(tall * 0.4f * 65536.0f);
    }
    return false;
}

static float g_open = 0;  // the circle opens and closes smoothly (0..1)

static void On(const float* v, const float* p) {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (!player || !Cfg().cutaway) return;
    double at[3] = { Blocks(player, 0x10), Blocks(player, 0x18), Blocks(player, 0x20) };
    float tall = Field<float>(player, 0x88);
    if (StrategyFocus(at)) tall = 2.0f;  // around what its camera looks at, not around the hero
    double px = at[0], py = at[1], pz = at[2];
    double cx = Blocks(gc, 0x140), cy = Blocks(gc, 0x148), cz = Blocks(gc, 0x150);
    double dist = sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy) + (pz - cz) * (pz - cz));
    float limit = (float)dist - 1.5f;
    if (limit < 0.5f) return;  // first person or almost
    // The scene is drawn around the camera: GameController+0x1D8 / +0x1E0 hold MINUS its x / y
    // (0x412260 negates), and the game adds them to every position.
    float pos[4] = { (float)(px + Blocks(gc, 0x1D8)), (float)(py + Blocks(gc, 0x1E0)), (float)pz, 1.0f }, eye[4], clip[4];
    for (int c = 0; c < 4; ++c) eye[c] = pos[0] * v[c] + pos[1] * v[4 + c] + pos[2] * v[8 + c] + pos[3] * v[12 + c];
    for (int c = 0; c < 4; ++c) clip[c] = eye[0] * p[c] + eye[1] * p[4 + c] + eye[2] * p[8 + c] + eye[3] * p[12 + c];
    if (clip[3] < 0.1f) return;
    D3DVIEWPORT9 vp;
    if (FAILED(g_dev->GetViewport(&vp))) return;
    float sx = (clip[0] / clip[3] + 1) * 0.5f * vp.Width + vp.X, sy = (1 - clip[1] / clip[3]) * 0.5f * vp.Height + vp.Y;
    float radius = vp.Height * Cfg().cutawaySize / 100.0f;
    static DWORD last = 0;
    DWORD now = GetTickCount();
    float step = (now - last) / 200.0f;
    last = now;
    bool inside = g_insideTick && now - g_insideTick < 100;
    bool hidden = Hidden(gc, at, tall, cx - px, cy - py, cz - pz, dist);
    // Inside a tree the circle is enough; the whole screen is for caves and dungeons.
    inside = inside && hidden && (!StrategyOn() || StrategyUnderRock());
    g_open += hidden ? step : -step;
    if (g_open < 0) g_open = 0;
    if (g_open > 1) g_open = 1;
    radius *= g_open;
    if (StrategyOn()) radius *= 2;
    if (inside) radius = 100000.0f;
    if (radius < 1.0f) return;
    float feet = (float)pz - tall * 0.5f + (!StrategyOn() ? 0.6f : StrategyUnderRock() ? 2.0f : 7.0f);
    const float k[12] = { sx, sy, radius * radius, limit * limit,
                          (float)cz - feet, radius * radius * 0.45f, 0, 0,
                          0.754877f, 0.569840f, 0, 0 };
    g_dev->SetPixelShaderConstantF(20, k, 3);
    g_on = true;
}

typedef void(__thiscall * SetMatrices_t)(void*, const float*, const float*, const float*);
typedef void*(__thiscall * PosDiff_t)(void*, void*, const void*);

static float g_focal[2] = { 0, 0 };
bool CameraFocal(float* xy) { xy[0] = g_focal[0]; xy[1] = g_focal[1]; return g_focal[1] > 0.1f; }

static void __fastcall Hook_TerrainPiece(void* self, void*, const float* world, const float* view, const float* proj) {
    g_focal[0] = proj[0]; g_focal[1] = proj[5];
    ShadowsOnTerrain(view, proj);
    if (g_shaderOk && g_dev && !g_on) On(view, proj);
    ((SetMatrices_t)Addr(0x4482A0))(self, world, view, proj);
}
static void* __fastcall Hook_TerrainEnd(void* self, void*, void* out, const void* other) {
    Off();
    return ((PosDiff_t)Addr(0x42C7A0))(self, out, other);
}

static bool CameraThroughWalls() {
    if (StrategyOn()) return true;  // both would drag it back to the hero
    if (!Cfg().cutaway || !g_shaderOk) return false;
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    return player && Blocks(gc, 0x150) > Blocks(player, 0x20) + 0.5;
}
static float __fastcall Hook_CameraWall(void* world, void*, const void* from, const void* dir, float max, int a, int b) {
    if (CameraThroughWalls()) return 0.0f;  // nothing to pull back from
    return ((Ray_t)Addr(0x5A35D0))(world, from, dir, max, a, b);
}
static float __fastcall Hook_CameraInside(void* world, void*, const void* from, const void* dir, float max, int a, int b) {
    if (CameraThroughWalls()) { g_insideTick = GetTickCount(); return -1.0f; }  // "no wall found": the camera stays where it is
    return ((Ray_t)Addr(0x5A35D0))(world, from, dir, max, a, b);
}

void InstallCutawayHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    bool a = PatchCallSite(0x4B1D40, 0x4482A0, (void*)Hook_TerrainPiece);
    bool b = PatchCallSite(0x4B1E10, 0x42C7A0, (void*)Hook_TerrainEnd);
    bool c = PatchCallSite(0x49C997, 0x5A35D0, (void*)Hook_CameraWall);
    bool d = PatchCallSite(0x49CB74, 0x5A35D0, (void*)Hook_CameraInside);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Recorte: terreno=%s fim=%s camera=%s/%s", st(a), st(b), st(c), st(d));
}

} // namespace cwe
