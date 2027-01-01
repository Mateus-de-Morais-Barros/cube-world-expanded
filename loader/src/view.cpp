// Cube World Expanded - view distance and fog, changed while playing
//
// Addresses explained in docs/cube-exe.md. The game keeps its options in gc+0x170; the terrain
// thread (0x4690A0) reads renderDistance (+0x180) in every pass: it is not a distance but a budget
// of terrain data, 25 MB x the percentage. The nearest pieces are kept while they fit, the others
// are freed, so writing there is enough, up or down. The world grid is 40 x 40 pieces of 32 blocks.
// The fog follows by itself: gc+0x1D4 is the distance to the nearest piece still missing, and the
// three calls below give it to the shaders (0x448100, stored as 1 / distance).
//
// All of it was measured from the camera (gc+0x140): with the camera far away the terrain around the
// hero vanished. Now it is measured from gc+0x158, the point the camera looks at (the hero, or the
// centre of the strategy mode). The range and the two tests of what is drawn only need another
// offset. The fog is made in the vertex shader (0x6FD928), a haze from the distance to the camera
// and the fade into the sky from the horizontal one: the copy given to the driver adds
// c43 = point - camera to both.
#include "gameapi.h"
#include <d3d9.h>
#include <vector>

namespace cwe {
using namespace game;

enum : unsigned { kRenderDistance = 0x180, kTerrainRange = 0x1D4 };
void ShadowsOnVertexShader();
static int g_gameValue = -1;  // what the game's own option says
static int g_written = -1;    // what we wrote over it

void ViewUpdate() {
    void* gc = Gc();
    if (!gc) return;
    int& value = Field<int>(gc, kRenderDistance);
    if (value != g_written) g_gameValue = value;  // changed in the game's options
    int wanted = Cfg().renderDistance > 0 ? Cfg().renderDistance : g_gameValue;
    if (value != wanted) value = wanted;
    g_written = Cfg().renderDistance > 0 ? wanted : -1;
}

int ViewBlocks() { return Gc() && InWorld() ? (int)Field<float>(Gc(), kTerrainRange) : 0; }

enum : unsigned { kCamera = 0x140, kLookAt = 0x158 };
static IDirect3DDevice9* g_dev = nullptr;
static bool g_shaderOk = false;

typedef HRESULT(STDMETHODCALLTYPE* CreateVertexShader_t)(IDirect3DDevice9*, const DWORD*, IDirect3DVertexShader9**);
static CreateVertexShader_t o_CreateVertexShader = nullptr;
static HRESULT STDMETHODCALLTYPE Hook_CreateVertexShader(IDirect3DDevice9* dev, const DWORD* code, IDirect3DVertexShader9** out) {
    enum { kSize = 1162, kAt = 281 };  // DWORDs; dp3 r0.w, r0, r0 and mul r1.yz, r0.xxyw, r0.xxyw  (r0 = camera - point)
    if (code == (const DWORD*)Addr(0x6FD928) && code[kSize - 1] == 0x0000FFFF && code[kAt] == 0x03000008 &&
        code[kAt + 1] == 0x80080000 && code[kAt + 2] == 0x80E40000 && code[kAt + 3] == 0x80E40000 && code[kAt + 4] == 0x03000005 &&
        code[kAt + 5] == 0x80060001 && code[kAt + 6] == 0x80D00000 && code[kAt + 7] == 0x80D00000) {
        std::vector<DWORD> copy(code, code + kSize);
        copy[kAt + 2] = copy[kAt + 3] = 0x80E40005;                                // r5
        copy[kAt + 6] = copy[kAt + 7] = 0x80D00005;                                // r5.xxyw
        const DWORD add[] = { 0x03000002, 0x80070005, 0x80E40000, 0xA0E4002B };    // add r5.xyz, r0, c43
        copy.insert(copy.begin() + kAt, add, add + 4);
        // For shadows.cpp: the normal, which stays in r4 from the lights to the end.
        const DWORD normal[] = { 0x02000001, 0xE0070006, 0x80E40004 };             // mov o6.xyz, r4
        copy.insert(copy.end() - 1, normal, normal + 3);
        const DWORD declare[] = { 0x0200001F, 0x80040005, 0xE0070006 };            // dcl_texcoord4 o6.xyz
        size_t at = 1;
        while ((copy[at] & 0xFFFF) == 0xFFFE) at += 1 + ((copy[at] >> 16) & 0x7FFF);  // comments
        copy.insert(copy.begin() + at, declare, declare + 3);
        if (SUCCEEDED(o_CreateVertexShader(dev, copy.data(), out))) {
            g_dev = dev;
            g_shaderOk = true;
            ShadowsOnVertexShader();
            Log("Neblina: medida a partir do personagem");
            return D3D_OK;
        }
    }
    return o_CreateVertexShader(dev, code, out);
}

void ViewOnDevice(IDirect3DDevice9* dev) {
    if (!o_CreateVertexShader) o_CreateVertexShader = (CreateVertexShader_t)HookVTable(dev, 91, (void*)Hook_CreateVertexShader);
}

static void CentreFog() {
    if (!g_shaderOk || !g_dev) return;
    float offset[4] = {};
    for (int i = 0; i < 3; ++i)
        offset[i] = (float)((Field<int64_t>(Gc(), kLookAt + i * 8) - Field<int64_t>(Gc(), kCamera + i * 8)) / 65536.0);
    g_dev->SetVertexShaderConstantF(43, offset, 1);
}

// Instructions that read the camera's position to measure how far something is: they read the
// point it looks at instead. Address of the offset inside the instruction, and its value.
static bool MeasureFromHero() {
    static const struct { ULONG_PTR at; unsigned offset; } reads[] = {
        { 0x489148, 0x150 }, { 0x489159, 0x154 }, { 0x489178, 0x140 },                    // range of the terrain
        { 0x47F484, 0x140 }, { 0x47F48D, 0x144 }, { 0x47F496, 0x148 }, { 0x47F49F, 0x14C },  // pieces of terrain
        { 0x47F772, 0x140 }, { 0x47F778, 0x144 }, { 0x47F77F, 0x150 }, { 0x47F786, 0x148 }, { 0x47F78D, 0x14C }, { 0x47F7C7, 0x154 },  // objects
    };
    for (auto& r : reads) if (Field<unsigned>((void*)Addr(r.at), 0) != r.offset) return false;
    for (auto& r : reads) {
        void* p = (void*)Addr(r.at);
        DWORD old;
        if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
        Field<unsigned>(p, 0) = r.offset + (kLookAt - kCamera);
        VirtualProtect(p, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 4);
    }
    return true;
}

// The grid of loaded terrain is centred here (gc+0x2AC, and +0x2B4 for the world around it): the
// camera's x or y becomes the one of the point it looks at.
static const int64_t* Centre(const int64_t* v) {
    void* gc = Gc();
    if (gc) for (int i = 0; i < 2; ++i) if (*v == Field<int64_t>(gc, kCamera + i * 8)) return &Field<int64_t>(gc, kLookAt + i * 8);
    return v;
}
typedef void*(__thiscall * Divide_t)(const int64_t* v, void* out, int by);
static void* __fastcall Hook_GridDivide(const int64_t* v, void* /*edx*/, void* out, int by) {
    return ((Divide_t)Addr(0x469060))(Centre(v), out, by);
}
typedef float(__thiscall * ToFloat_t)(const int64_t* v);
static float __fastcall Hook_GridFloat(const int64_t* v) { return ((ToFloat_t)Addr(0x4120F0))(Centre(v)); }
static bool CentreGrid() {
    bool a = PatchCallSite(0x49CF10, 0x469060, (void*)Hook_GridDivide), b = PatchCallSite(0x49CF4C, 0x469060, (void*)Hook_GridDivide);
    bool c = PatchCallSite(0x49CF82, 0x4120F0, (void*)Hook_GridFloat), d = PatchCallSite(0x49CF92, 0x4120F0, (void*)Hook_GridFloat);
    return a && b && c && d;
}

typedef void(__thiscall * SetFog_t)(void* shader, float distance);
static void __fastcall Hook_SetFog(void* shader, void* /*edx*/, float distance) {
    const Config& c = Cfg();
    CentreFog();
    ((SetFog_t)Addr(0x448100))(shader, c.fog ? distance * c.fogDistance / 100.0f : 1e9f);
}

// How cloudy it is where the hero stands; 0 = no clouds are drawn. With the camera high above him
// and looking down, the clouds would be in front of everything.
typedef float(__thiscall * Clouds_t)(void* world, int x, int y);
static float __fastcall Hook_Clouds(void* world, void* /*edx*/, int x, int y) {
    void* gc = Gc();
    if (gc && Field<float>(gc, 0x1A4) > 90 && Field<int64_t>(gc, kCamera + 16) - Field<int64_t>(gc, kLookAt + 16) > ((int64_t)60 << 16)) return 0.0f;
    return ((Clouds_t)Addr(0x5C4800))(world, x, y);
}

void InstallView() {
    if (!PatchCallSite(0x4B1564, 0x5C4800, (void*)Hook_Clouds)) Log("Nuvens: FALHOU");
    static const ULONG_PTR sites[] = { 0x4ADA12, 0x4B14BD, 0x4B1AB5 };
    int ok = 0;
    for (ULONG_PTR site : sites) ok += PatchCallSite(site, 0x448100, (void*)Hook_SetFog) ? 1 : 0;
    Log("Neblina: %d de 3 ganchos; terreno medido do personagem: %s", ok, CentreGrid() && MeasureFromHero() ? "ok" : "FALHOU");
}

} // namespace cwe
