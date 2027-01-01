// Cube World Expanded - shadows cast by the sun, and a softer light
//
// Everything in the world is drawn with one pair of shaders and lit per vertex:
//   colour = material * min(1.2, (sun * max(n.dir, 0) + back * max(-n.dir, 0) + ambient) * occlusion + lamps)
// (0x4B1A9C sets the four lights through 0x448170). Before the first piece of terrain of a frame
// the world is drawn again as seen from the sun, only the depth, into a texture with two squares
// side by side: a sharp one around the hero and a wide one. The pixel shader (0x6FEB50) gets a few
// instructions more: they find out how much of the sun reaches the point and multiply the colour by
// the new light divided by the old one.
//
// What casts shadows: the terrain comes from the game's own list, at the point where it chooses the
// columns the camera sees (0x4AC6C9), so what is behind the camera counts too. Creatures, plants and
// objects are remembered from the previous frame.
#include "gameapi.h"
#include <d3d9.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace cwe {
using namespace game;

struct Level { int taps, size; float around, wide; };  // samples per side, texels, blocks from the hero
static const Level kLevels[] = { { 0, 0, 0, 0 }, { 2, 1024, 28, 90 }, { 3, 2048, 32, 128 }, { 4, 2048, 36, 176 }, { 5, 3072, 40, 224 } };
enum { kLevelCount = 5, kSampler = 7 };

static IDirect3DDevice9* g_dev = nullptr;
static IDirect3DPixelShader9* g_main = nullptr;               // the one the game has
static IDirect3DPixelShader9* g_variants[kLevelCount] = {};   // by level; 0 = only the light
static bool g_failed = false, g_haveNormal = false;
void ShadowsOnVertexShader() { g_haveNormal = true; }

// ---------------------------------------------------------------- shader
// c23 on; c24 sun direction, shadows on; c25 sun, 1.2; c26 back light; c27 ambient, strength;
// c28..c30 / c31..c33 near / wide square: point -> u, v, depth; c34 limit of the near square, how far
// the point moves out of the surface in each, 1 / (samples - 1)^2; c35 1 / size, size of the texture;
// c36 new sun, (samples - 1) / 2; c37, c38 new ambient from above, from below, where the wide one
// fades out; c39 = 0, 1, 0.5, 0.
enum { R = 0, V = 1, C = 2, S = 10 };
enum { X = 1, Y = 2, Z = 4, W = 8, XY = 3, ZW = 12, XYZ = 7, XYZW = 15 };
enum { MOV = 1, ADD = 2, MAD = 4, MUL = 5, RCP = 6, DP3 = 8, DP4 = 9, MIN_ = 10, MAX_ = 11, LRP = 18, FRC = 19, DCL = 31,
       NRM = 36, IFC_GT = 41 | (1 << 16), ENDIF = 43, CMP = 88, TEXLDL = 95 };
enum { NEG = 1, ABS = 11 };
static DWORD RegType(int type) { return 0x80000000u | ((DWORD)(type & 7) << 28) | ((DWORD)(type & 0x18) << 8); }
static DWORD Dst(int type, int n, int mask, bool saturate = false) { return RegType(type) | ((DWORD)mask << 16) | (saturate ? 0x00100000u : 0) | (DWORD)n; }
static DWORD Src(int type, int n, const char* sw = "xyzw", int modifier = 0) {
    DWORD s = 0;
    for (int i = 0; i < 4; ++i) s |= (DWORD)(sw[i] == 'w' ? 3 : sw[i] - 'x') << (16 + 2 * i);
    return RegType(type) | s | ((DWORD)modifier << 24) | (DWORD)n;
}

static std::vector<DWORD> LitShader(const std::vector<DWORD>& code, int taps) {
    std::vector<DWORD> out;
    if (code.empty() || code[0] != 0xFFFF0300) return out;
    size_t p = 1;
    while (p < code.size()) {  // comments, def and dcl
        DWORD op = code[p] & 0xFFFF;
        if (op == 0xFFFE) p += 1 + ((code[p] >> 16) & 0x7FFF);
        else if (op == 81 || op == 31) p += 1 + ((code[p] >> 24) & 15);
        else break;
    }
    out.assign(code.begin(), code.begin() + p);
    // The game reads only the colour of v0; its w is the occlusion of the vertex.
    for (size_t i = 1; i + 2 < p;) {
        DWORD o = out[i];
        if ((o & 0xFFFF) == 31 && out[i + 2] == Dst(V, 0, XYZ)) out[i + 2] = Dst(V, 0, XYZW);
        i += 1 + ((o & 0xFFFF) == 0xFFFE ? (o >> 16) & 0x7FFF : (o >> 24) & 15);
    }
    // Direct3D refuses an instruction that reads two different constants: the others go through r16, r17.
    // (Wine and DXVK do not check it.)
    auto op = [&](DWORD o, std::initializer_list<DWORD> list) {
        std::vector<DWORD> args(list);
        if (o != DCL) {
            const DWORD kind = 0x70001800u, constant = RegType(C) & kind;
            int first = -1, spare = 16;
            for (DWORD& a : args) {
                if ((a & kind) != constant) continue;
                int n = (int)(a & 0x7FF);
                if (first < 0) first = n;
                if (n == first) continue;
                out.insert(out.end(), { (DWORD)MOV | (2u << 24), Dst(R, spare, XYZW), Src(C, n) });
                a = (a & 0x0FFF0000u) | RegType(R) | (DWORD)spare++;
            }
        }
        out.push_back(o | ((DWORD)args.size() << 24));
        out.insert(out.end(), args.begin(), args.end());
    };
    const DWORD zero = Src(C, 39, "xxxx"), one = Src(C, 39, "yyyy"), half = Src(C, 39, "zzzz");
    if (taps) op(DCL, { 0x90000000u, Dst(S, kSampler, XYZW) });
    op(DCL, { 0x80000005u | (4u << 16), Dst(V, 4, XYZ) });
    // r7 = normal (view.cpp makes the vertex shader send it), r7.w = how much it faces the sun
    op(NRM, { Dst(R, 7, XYZ), Src(V, 4) });
    op(DP3, { Dst(R, 7, W), Src(R, 7), Src(C, 24) });
    op(MOV, { Dst(R, 8, W), one });  // the part of the sun that arrives
    if (taps) {
        op(MIN_, { Dst(R, 4, Z), Src(R, 7, "wwww"), Src(C, 24, "wwww") });
        op(IFC_GT, { Src(R, 4, "zzzz"), zero });
        op(MOV, { Dst(R, 9, W), one });
        op(MOV, { Dst(R, 4, Y), zero });
        op(MAD, { Dst(R, 9, XYZ), Src(R, 7), Src(C, 34, "yyyy"), Src(V, 3, "xyzw", NEG) });
        op(DP4, { Dst(R, 10, X), Src(R, 9), Src(C, 28) });
        op(DP4, { Dst(R, 10, Y), Src(R, 9), Src(C, 29) });
        op(DP4, { Dst(R, 10, Z), Src(R, 9), Src(C, 30) });
        op(ADD, { Dst(R, 11, XY), Src(R, 10), Src(C, 39, "zzzz", NEG) });
        op(MAX_, { Dst(R, 11, X), Src(R, 11, "xxxx", ABS), Src(R, 11, "yyyy", ABS) });
        op(IFC_GT, { Src(R, 11, "xxxx"), Src(C, 34, "xxxx") });
        op(MAD, { Dst(R, 9, XYZ), Src(R, 7), Src(C, 34, "zzzz"), Src(V, 3, "xyzw", NEG) });
        op(DP4, { Dst(R, 10, X), Src(R, 9), Src(C, 31) });
        op(DP4, { Dst(R, 10, Y), Src(R, 9), Src(C, 32) });
        op(DP4, { Dst(R, 10, Z), Src(R, 9), Src(C, 33) });
        op(ADD, { Dst(R, 11, XY), Src(R, 10), Src(C, 39, "zzzz", NEG) });
        op(MAX_, { Dst(R, 11, X), Src(R, 11, "xxxx", ABS), Src(R, 11, "yyyy", ABS) });
        op(MAD, { Dst(R, 4, Y, true), Src(R, 11, "xxxx"), Src(C, 38, "wwww"), Src(C, 37, "wwww") });
        op(ADD, { Dst(R, 10, X), Src(R, 10, "xxxx"), one });
        op(ENDIF, {});
        op(MUL, { Dst(R, 10, X), Src(R, 10, "xxxx"), half });
        // r12 = first sample, r11.zw = part of a texel, r6.xy = 1 - that
        op(MAD, { Dst(R, 11, XY), Src(R, 10), Src(C, 35, "zwzw"), Src(C, 36, "wwww", NEG) });
        op(FRC, { Dst(R, 5, XY), Src(R, 11) });
        op(ADD, { Dst(R, 11, XY), Src(R, 11), Src(R, 5, "xyzw", NEG) });
        op(MOV, { Dst(R, 11, ZW), Src(R, 5, "xxxy") });
        op(ADD, { Dst(R, 6, XY), one, Src(R, 5, "xyzw", NEG) });
        op(ADD, { Dst(R, 11, XY), Src(R, 11), half });
        op(MUL, { Dst(R, 12, XY), Src(R, 11), Src(C, 35, "xyxy") });
        op(MOV, { Dst(R, 12, ZW), zero });
        op(MOV, { Dst(R, 8, Z), zero });
        for (int row = 0; row < taps; ++row) {
            op(MOV, { Dst(R, 13, XYZW), Src(R, 12) });
            op(MOV, { Dst(R, 8, Y), zero });
            for (int i = 0; i < taps; ++i) {
                op(TEXLDL, { Dst(R, 14, XYZW), Src(R, 13), Src(S, kSampler) });
                op(ADD, { Dst(R, 14, X), Src(R, 14, "xxxx"), Src(R, 10, "zzzz", NEG) });
                op(CMP, { Dst(R, 14, X), Src(R, 14, "xxxx"), i == 0 ? Src(R, 6, "xxxx") : i == taps - 1 ? Src(R, 11, "zzzz") : one, zero });
                op(ADD, { Dst(R, 8, Y), Src(R, 8, "yyyy"), Src(R, 14, "xxxx") });
                op(ADD, { Dst(R, 13, X), Src(R, 13, "xxxx"), Src(C, 35, "xxxx") });
            }
            op(MAD, { Dst(R, 8, Z), Src(R, 8, "yyyy"), row == 0 ? Src(R, 6, "yyyy") : row == taps - 1 ? Src(R, 11, "wwww") : one, Src(R, 8, "zzzz") });
            op(ADD, { Dst(R, 12, Y), Src(R, 12, "yyyy"), Src(C, 35, "yyyy") });
        }
        op(MUL, { Dst(R, 8, Z), Src(R, 8, "zzzz"), Src(C, 34, "wwww") });
        op(LRP, { Dst(R, 14, X), Src(R, 4, "yyyy"), one, Src(R, 8, "zzzz") });  // lrp cannot write a register it reads
        op(LRP, { Dst(R, 8, W), Src(C, 27, "wwww"), Src(R, 14, "xxxx"), one });
        op(ENDIF, {});
    }
    // r9 = the light the game used, r10 = the new one
    op(MAX_, { Dst(R, 4, X), Src(R, 7, "wwww"), zero });
    op(MAX_, { Dst(R, 4, Y), Src(R, 7, "wwww", NEG), zero });
    op(MAD, { Dst(R, 9, XYZ), Src(R, 4, "xxxx"), Src(C, 25), Src(C, 27) });
    op(MAD, { Dst(R, 9, XYZ), Src(R, 4, "yyyy"), Src(C, 26), Src(R, 9) });
    op(MUL, { Dst(R, 9, XYZ), Src(R, 9), Src(V, 0, "wwww") });
    op(MIN_, { Dst(R, 9, XYZ), Src(R, 9), Src(C, 25, "wwww") });
    op(MAX_, { Dst(R, 9, XYZ), Src(R, 9), Src(C, 23, "yyyy") });
    op(MAD, { Dst(R, 4, Z), Src(R, 7, "zzzz"), half, half });
    op(LRP, { Dst(R, 10, XYZ), Src(R, 4, "zzzz"), Src(C, 37), Src(C, 38) });
    op(MUL, { Dst(R, 4, X), Src(R, 4, "xxxx"), Src(R, 8, "wwww") });
    op(MAD, { Dst(R, 10, XYZ), Src(R, 4, "xxxx"), Src(C, 36), Src(R, 10) });
    op(MAD, { Dst(R, 10, XYZ), Src(R, 4, "yyyy"), Src(C, 26), Src(R, 10) });
    op(MUL, { Dst(R, 10, XYZ), Src(R, 10), Src(V, 0, "wwww") });
    op(MIN_, { Dst(R, 10, XYZ), Src(R, 10), Src(C, 25, "wwww") });
    op(MAX_, { Dst(R, 10, XYZ), Src(R, 10), Src(C, 23, "yyyy") });
    op(RCP, { Dst(R, 5, X), Src(R, 9, "xxxx") });
    op(RCP, { Dst(R, 5, Y), Src(R, 9, "yyyy") });
    op(RCP, { Dst(R, 5, Z), Src(R, 9, "zzzz") });
    op(MUL, { Dst(R, 5, XYZ), Src(R, 5), Src(R, 10) });
    op(CMP, { Dst(R, 5, XYZ), Src(C, 23, "xxxx", NEG), one, Src(R, 5) });
    op(MUL, { Dst(R, 5, XYZ), Src(R, 5), Src(V, 0) });
    // The rest of the game's shader, with r5 where it read the colour.
    int replaced = 0;
    while (p < code.size()) {
        DWORD o = code[p];
        out.push_back(o);
        if (o == 0x0000FFFF) break;
        int n = (int)((o & 0xFFFF) == 0xFFFE ? (o >> 16) & 0x7FFF : (o >> 24) & 15);
        for (int i = 1; i <= n && p + i < code.size(); ++i) {
            DWORD t = code[p + i];
            if ((o & 0xFFFF) != 0xFFFE && i > 1 && t == Src(V, 0)) { t = Src(R, 5); ++replaced; }
            out.push_back(t);
        }
        p += 1 + n;
    }
    if (replaced != 1) out.clear();
    return out;
}

void ShadowsOnPixelShader(IDirect3DDevice9* dev, const std::vector<DWORD>& code, IDirect3DPixelShader9* made,
                          HRESULT(STDMETHODCALLTYPE* create)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**)) {
    int ok = 0;
    for (int i = 0; i < kLevelCount; ++i) {
        std::vector<DWORD> lit = LitShader(code, kLevels[i].taps);
        g_variants[i] = nullptr;
        HRESULT hr = lit.empty() ? E_FAIL : create(dev, lit.data(), &g_variants[i]);
        if (SUCCEEDED(hr)) ++ok;
        else { g_variants[i] = nullptr; Log("Luz e sombras: shader %d recusado (0x%08lX)", i, hr); }
    }
    g_dev = dev;
    g_main = made;
    Log("Luz e sombras: %d de %d shaders aceitos", ok, (int)kLevelCount);
}

// ---------------------------------------------------------------- the lights of the scene
static float g_sun[3], g_front[3], g_back[3], g_ambient[3];
static bool g_haveLight = false;

static int ShadowLevel() {
    int level = Cfg().shadows < 0 ? 0 : Cfg().shadows >= kLevelCount ? kLevelCount - 1 : Cfg().shadows;
    return level && g_variants[level] && g_haveNormal && !g_failed ? level : 0;
}
static bool Active() { return g_main && g_haveNormal && (ShadowLevel() || (Cfg().softLight && g_variants[0])); }

// At noon the sun would be exactly above, and it never lights the faces towards x: a bit to the side.
typedef void(__thiscall * SetLight_t)(void*, const float*, const float*, const float*, const float*);
static void __fastcall Hook_SetLight(void* self, void* /*edx*/, const float* front, const float* back, const float* dir, const float* ambient) {
    float d[4] = { dir[0], dir[1], dir[2], dir[3] };
    if (Active()) {
        d[0] += 0.35f;
        float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int i = 0; i < 3; ++i) d[i] /= len;
    }
    memcpy(g_sun, d, 12); memcpy(g_front, front, 12); memcpy(g_back, back, 12); memcpy(g_ambient, ambient, 12);
    g_haveLight = true;
    ((SetLight_t)Addr(0x448170))(self, front, back, d, ambient);
}

// ---------------------------------------------------------------- what casts shadows
struct Piece {
    IDirect3DVertexBuffer9* vb; IDirect3DIndexBuffer9* ib; IDirect3DVertexDeclaration9* decl;
    UINT offset, stride; INT base; UINT minIndex, vertices, start, prims;
    int64_t at[3];  // of the matrix, in the world
    float m[9];
};
static std::vector<Piece> g_ground, g_things, g_next;
static IDirect3DVertexDeclaration9* g_groundDecl = nullptr;

static void Release(std::vector<Piece>& list) {
    for (Piece& p : list) { if (p.vb) p.vb->Release(); if (p.ib) p.ib->Release(); if (p.decl) p.decl->Release(); }
    list.clear();
}

// Positions are the game's, 65536 to the block, and only differences become decimal: Direct3D leaves
// the processor calculating with 24 bits, not enough for the 8 million blocks of the world.
static int64_t Origin(int axis) { return axis > 1 ? 0 : -Field<int64_t>(Gc(), 0x1D8 + axis * 8); }  // of the scene
static int64_t Focus(int axis) { return Field<int64_t>(Gc(), 0x158 + axis * 8); }                   // what the camera looks at
static int64_t g_anchor[3];  // everything is measured from here, a place not far away that rarely changes
static double FromAnchor(int64_t at, int axis) { return (double)(at - g_anchor[axis]) / 65536.0; }

// Called for each loaded column of terrain (32 x 32 blocks), which is locked meanwhile.
typedef bool(__thiscall * ColumnSeen_t)(void* gc, void* corner, void* size, float range);
static bool __fastcall Hook_ColumnSeen(void* gc, void* /*edx*/, void* corner, void* size, float range) {
    if (int level = ShadowLevel()) {
        unsigned char* column = (unsigned char*)corner - 0x20;
        int64_t x = (int64_t)Field<int>(column, 0x18) << 21, y = (int64_t)Field<int>(column, 0x1C) << 21;
        double dx = (double)(x - Focus(0)) / 65536.0 + 16, dy = (double)(y - Focus(1)) / 65536.0 + 16, reach = kLevels[level].wide * 1.5 + 32;
        void** end = Field<void**>(column, 8);
        if (dx * dx + dy * dy < reach * reach && end && g_ground.size() < 4000) {
            for (void** node = (void**)*end; node != end; node = (void**)*node) {
                void* mesh = node[2];
                if (!mesh || !Field<void*>(mesh, 4) || !Field<void*>(mesh, 8)) continue;
                Piece p = {};
                p.vb = Field<IDirect3DVertexBuffer9*>(mesh, 4); p.ib = Field<IDirect3DIndexBuffer9*>(mesh, 8);
                p.stride = 8; p.vertices = Field<UINT>(mesh, 0x10); p.prims = Field<UINT>(mesh, 0x14);
                p.vb->AddRef(); p.ib->AddRef();
                p.at[0] = x; p.at[1] = y; p.at[2] = (int64_t)Field<int>(mesh, 0x1C) << 16;
                p.m[0] = p.m[4] = p.m[8] = 1;
                g_ground.push_back(p);
            }
        }
    }
    return ((ColumnSeen_t)Addr(0x47F3C0))(gc, corner, size, range);
}

// ---------------------------------------------------------------- the texture
static IDirect3DTexture9* g_map = nullptr;
static IDirect3DSurface9* g_depth = nullptr;
static IDirect3DVertexShader9* g_depthVs = nullptr;
static IDirect3DPixelShader9* g_depthPs = nullptr;
static IDirect3DStateBlock9* g_state = nullptr;
static int g_mapSize = 0;

static void FreeMap() {
    if (g_map) g_map->Release();
    if (g_depth) g_depth->Release();
    if (g_state) g_state->Release();
    g_map = nullptr; g_depth = nullptr; g_state = nullptr; g_mapSize = 0;
}
void ShadowsOnReset() {
    FreeMap();
    Release(g_ground); Release(g_things); Release(g_next);
    if (g_groundDecl) { g_groundDecl->Release(); g_groundDecl = nullptr; }
    g_failed = false;
}

// Position (w is something else in the game's vertices) times three rows; depth in the first texture coordinate.
static const DWORD kDepthVs[] = {
    0xFFFE0300,
    0x0200001F, 0x80000000, 0x900F0000,                                      // dcl_position v0
    0x0200001F, 0x80000000, 0xE00F0000,                                      // dcl_position o0
    0x0200001F, 0x80000005, 0xE0010001,                                      // dcl_texcoord o1.x
    0x04000004, 0x800F0000, 0x90240000, 0xA0400003, 0xA0150003,              // mad r0, v0.xyzx, c3.xxxy, c3.yyyx
    0x03000009, 0xE0010000, 0x80E40000, 0xA0E40000,                          // dp4 o0.x, r0, c0
    0x03000009, 0xE0020000, 0x80E40000, 0xA0E40001,                          // dp4 o0.y, r0, c1
    0x03000009, 0x80010001, 0x80E40000, 0xA0E40002,                          // dp4 r1.x, r0, c2
    0x0300000B, 0x80010001, 0x80000001, 0xA0550003,                          // max r1.x, r1.x, c3.y  (above the square: still casts)
    0x02000001, 0xE0040000, 0x80000001,                                      // mov o0.z, r1.x
    0x02000001, 0xE0080000, 0xA0000003,                                      // mov o0.w, c3.x
    0x02000001, 0xE0010001, 0x80000001,                                      // mov o1.x, r1.x
    0x0000FFFF };
static const DWORD kDepthPs[] = {
    0xFFFF0300,
    0x0200001F, 0x80000005, 0x90010000,                                      // dcl_texcoord v0.x
    0x02000001, 0x800F0800, 0x90000000,                                      // mov oC0, v0.x
    0x0000FFFF };

static bool MakeMap(int size) {
    if (g_map && g_mapSize == size) return true;
    FreeMap();
    HRESULT hr = S_OK;
    if (!g_depthVs) hr = g_dev->CreateVertexShader(kDepthVs, &g_depthVs);
    if (SUCCEEDED(hr) && !g_depthPs) hr = g_dev->CreatePixelShader(kDepthPs, &g_depthPs);
    if (SUCCEEDED(hr)) hr = g_dev->CreateTexture(size * 2, size, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, &g_map, nullptr);
    if (SUCCEEDED(hr)) hr = g_dev->CreateDepthStencilSurface(size * 2, size, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_depth, nullptr);
    if (SUCCEEDED(hr)) hr = g_dev->CreateStateBlock(D3DSBT_ALL, &g_state);
    if (FAILED(hr)) {
        Log("Sombras: a placa recusou (0x%08lX, %d x %d), desligadas ate reiniciar", hr, size * 2, size);
        FreeMap();
        g_failed = true;
        return false;
    }
    g_mapSize = size;
    Log("Sombras: textura de %d x %d", size * 2, size);
    return true;
}

// ---------------------------------------------------------------- drawing it
static double g_axis[3][3];      // of the sun: right, down, towards it
static double g_centre[2][3];    // of each square along them
static const double kDepth = 420;  // blocks before and behind the centre

static void SunAxes() {
    // It moves in small steps, so that the edges do not crawl all the time.
    double y = g_sun[1], z = g_sun[2], angle = atan2(y, z), step = 0.005;
    angle = floor(angle / step + 0.5) * step;
    double limit = 1.31;  // never lower than 15 degrees: the shadows would have no end
    if (angle > limit) angle = limit;
    if (angle < -limit) angle = -limit;
    double* l = g_axis[2];
    l[0] = 0.33; l[1] = sin(angle) * 0.944; l[2] = cos(angle) * 0.944;
    double* r = g_axis[0];
    double len = sqrt(l[2] * l[2] + l[1] * l[1]);
    r[0] = 0; r[1] = l[2] / len; r[2] = -l[1] / len;                 // l x (1, 0, 0)
    double* d = g_axis[1];
    d[0] = l[1] * r[2] - l[2] * r[1]; d[1] = l[2] * r[0] - l[0] * r[2]; d[2] = l[0] * r[1] - l[1] * r[0];
}

// Row of the matrix "point -> along / (2 * half) + 0.5" for points measured from `from`, itself from the anchor.
static void Row(float* row, int square, int axis, double half, const double* from) {
    double sign = axis == 2 ? -1 : 1, at = 0;
    for (int i = 0; i < 3; ++i) { row[i] = (float)(sign * g_axis[axis][i] / (2 * half)); at += from[i] * g_axis[axis][i]; }
    row[3] = (float)(sign * (at - g_centre[square][axis]) / (2 * half) + 0.5);
}

static void DrawPieces(const std::vector<Piece>& list, int square, float half, bool ground) {
    const float texel = 1.0f / g_mapSize;
    for (const Piece& p : list) {
        IDirect3DVertexDeclaration9* decl = ground ? g_groundDecl : p.decl;
        const double from[3] = { FromAnchor(p.at[0], 0), FromAnchor(p.at[1], 1), FromAnchor(p.at[2], 2) };
        float row[3][4], c[12];
        for (int a = 0; a < 3; ++a) Row(row[a], square, a, a == 2 ? kDepth : half, from);
        // Outside of the square? A column is 32 blocks wide; its height is not known, so it is generous.
        float margin = (ground ? 60.0f : 12.0f) / (2 * half);
        float u = row[0][3] + (ground ? 16 * (row[0][0] + row[0][1] + row[0][2]) : 0), v = row[1][3] + (ground ? 16 * (row[1][0] + row[1][1] + row[1][2]) : 0);
        if (u < -margin || u > 1 + margin || v < -margin || v > 1 + margin) continue;
        for (int a = 0; a < 3; ++a) {
            for (int j = 0; j < 3; ++j) c[a * 4 + j] = row[a][0] * p.m[j] + row[a][1] * p.m[3 + j] + row[a][2] * p.m[6 + j];
            c[a * 4 + 3] = row[a][3];
        }
        for (int j = 0; j < 4; ++j) { c[j] *= 2; c[4 + j] *= -2; }
        c[3] += -1 - texel;
        c[7] += 1 + texel;
        g_dev->SetVertexShaderConstantF(0, c, 3);
        g_dev->SetVertexDeclaration(decl);
        g_dev->SetStreamSource(0, p.vb, p.offset, p.stride);
        g_dev->SetIndices(p.ib);
        g_dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, p.base, p.minIndex, p.vertices, p.start, p.prims);
    }
}

static bool g_busy = false;  // our own draws

static bool DrawMap(int level) {
    const Level& q = kLevels[level];
    if (!g_haveLight || !MakeMap(q.size)) return false;
    SunAxes();
    for (int i = 0; i < 2; ++i) g_anchor[i] = Focus(i) & ~(((int64_t)1024 << 16) - 1);
    for (int s = 0; s < 2; ++s) {
        double texel = 2.0 * (s ? q.wide : q.around) / q.size;
        for (int a = 0; a < 3; ++a) {
            double at = 0;
            for (int i = 0; i < 3; ++i) at += FromAnchor(Focus(i), i) * g_axis[a][i];
            g_centre[s][a] = a == 2 ? at : floor(at / texel) * texel;  // whole texels: the edges stand still when he walks
        }
    }
    IDirect3DSurface9 *target = nullptr, *depth = nullptr, *mine = nullptr;
    if (FAILED(g_dev->GetRenderTarget(0, &target))) return false;
    g_dev->GetDepthStencilSurface(&depth);
    g_state->Capture();
    g_map->GetSurfaceLevel(0, &mine);
    g_busy = true;
    g_dev->SetTexture(kSampler, nullptr);
    g_dev->SetRenderTarget(0, mine);
    g_dev->SetDepthStencilSurface(g_depth);
    g_dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFF, 1.0f, 0);
    static const struct { D3DRENDERSTATETYPE state; DWORD value; } states[] = {
        { D3DRS_ZENABLE, TRUE }, { D3DRS_ZWRITEENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ALPHABLENDENABLE, FALSE },
        { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_STENCILENABLE, FALSE },
        { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_DEPTHBIAS, 0 },
        { D3DRS_SLOPESCALEDEPTHBIAS, 0 }, { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE } };
    for (auto& s : states) g_dev->SetRenderState(s.state, s.value);
    g_dev->SetVertexShader(g_depthVs);
    g_dev->SetPixelShader(g_depthPs);
    const float k[4] = { 1, 0, 0, 0 };
    g_dev->SetVertexShaderConstantF(3, k, 1);
    for (int s = 0; s < 2; ++s) {
        D3DVIEWPORT9 vp = { (DWORD)(s * q.size), 0, (DWORD)q.size, (DWORD)q.size, 0, 1 };
        g_dev->SetViewport(&vp);
        if (g_groundDecl) DrawPieces(g_ground, s, s ? q.wide : q.around, true);
        DrawPieces(g_things, s, s ? q.wide : q.around, false);
    }
    g_dev->SetRenderTarget(0, target);
    g_dev->SetDepthStencilSurface(depth);
    g_state->Apply();  // the viewport too
    g_busy = false;
    if (mine) mine->Release();
    if (target) target->Release();
    if (depth) depth->Release();
    return true;
}

// ---------------------------------------------------------------- the scene
static bool g_scene = false;    // between the first piece of terrain and the interface
static float g_viewProj[16];

static float g_eye[3];
static void SetConstants(int level, const float* eye) {
    const Level& q = kLevels[level];
    float c[17][4] = {};
    auto set = [&](int reg, const float* rgb, float w) { memcpy(c[reg - 23], rgb, 12); c[reg - 23][3] = w; };
    c[0][0] = 1; c[0][1] = 0.02f;
    set(24, g_sun, level ? 1.0f : 0.0f);
    set(25, g_front, 1.2f);
    set(26, g_back, 0);
    float strength = (g_sun[2] + 0.55f) / 0.3f;  // the sun is under the horizon: it goes away
    set(27, g_ambient, strength < 0 ? 0 : strength > 1 ? 1 : strength);
    float sun[3], up[3], down[3];
    static const float kSun[3] = { 1.05f, 0.97f, 0.88f }, kUp[3] = { 0.88f, 0.98f, 1.45f }, kDown[3] = { 0.72f, 0.70f, 0.80f };
    for (int i = 0; i < 3; ++i) {
        float soft = !Cfg().softLight ? 0 : g_front[0] > 1 ? 1 : g_front[0];  // not at night, when only lamps are left
        sun[i] = g_front[i] * (1 + (kSun[i] - 1) * soft);
        up[i] = g_ambient[i] * (1 + (kUp[i] - 1) * soft);
        down[i] = g_ambient[i] * (1 + (kDown[i] - 1) * soft);
    }
    set(36, sun, (q.taps - 1) * 0.5f);
    set(37, up, -8.6f);      // the wide square fades out between 0.43 and 0.48 from its centre
    set(38, down, 20.0f);
    c[39 - 23][1] = 1; c[39 - 23][2] = 0.5f;
    if (level) {
        // The shader measures from the game's cameraPosition (c36).
        double camera[3];
        for (int i = 0; i < 3; ++i) { g_eye[i] = eye[i]; camera[i] = FromAnchor(Origin(i), i) + eye[i]; }
        for (int s = 0; s < 2; ++s)
            for (int a = 0; a < 3; ++a) Row(c[28 - 23 + s * 3 + a], s, a, a == 2 ? kDepth : s ? q.wide : q.around, camera);
        float* k = c[34 - 23];
        k[0] = 0.5f - (float)(q.taps + 1) / q.size;
        k[1] = 0.02f + 2 * q.around / q.size * (q.taps * 0.5f + 0.6f);
        k[2] = 0.04f + 2 * q.wide / q.size * (q.taps * 0.5f + 0.6f);
        k[3] = 1.0f / ((q.taps - 1) * (q.taps - 1));
        float* t = c[35 - 23];
        t[0] = 0.5f / q.size; t[1] = 1.0f / q.size; t[2] = 2.0f * q.size; t[3] = (float)q.size;
    }
    g_dev->SetPixelShaderConstantF(23, c[0], 17);
}

static void SceneOff() {
    if (!g_scene) return;
    g_scene = false;
    const float off[4] = { 0, 0.02f, 0, 0 };
    g_dev->SetPixelShaderConstantF(23, off, 1);
    g_dev->SetTexture(kSampler, nullptr);
}

// Called before the matrices of each piece of terrain.
static bool g_sceneDone = false;
void ShadowsOnTerrain(const float* view, const float* proj) {
    if (g_scene || g_sceneDone || !g_dev || !Gc()) return;
    g_sceneDone = true;
    if (!Active() || !g_haveLight) return;
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) {
        g_viewProj[r * 4 + c] = 0;
        for (int k = 0; k < 4; ++k) g_viewProj[r * 4 + c] += view[r * 4 + k] * proj[k * 4 + c];
    }
    int level = ShadowLevel();
    if (level && !DrawMap(level)) level = 0;
    Release(g_ground);
    if (!level && !Cfg().softLight) return;
    float eye[4];
    g_dev->GetVertexShaderConstantF(36, eye, 1);
    SetConstants(level, eye);
    g_dev->SetPixelShader(g_variants[level]);
    if (level) {
        g_dev->SetTexture(kSampler, g_map);
        static const struct { D3DSAMPLERSTATETYPE state; DWORD value; } samplers[] = {
            { D3DSAMP_MINFILTER, D3DTEXF_POINT }, { D3DSAMP_MAGFILTER, D3DTEXF_POINT }, { D3DSAMP_MIPFILTER, D3DTEXF_NONE },
            { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP }, { D3DSAMP_SRGBTEXTURE, FALSE } };
        for (auto& s : samplers) g_dev->SetSamplerState(kSampler, s.state, s.value);
    }
    g_scene = true;
}

void ShadowsNewFrame() {
    g_sceneDone = g_scene = false;
    Release(g_things);
    g_things.swap(g_next);
    Release(g_ground);  // left over if no terrain was drawn
}

// ---------------------------------------------------------------- device
typedef HRESULT(STDMETHODCALLTYPE* SetPixelShader_t)(IDirect3DDevice9*, IDirect3DPixelShader9*);
static SetPixelShader_t o_SetPixelShader = nullptr;
static HRESULT STDMETHODCALLTYPE Hook_SetPixelShader(IDirect3DDevice9* dev, IDirect3DPixelShader9* shader) {
    if (shader && shader == g_main && g_scene) {
        IDirect3DPixelShader9* mine = g_variants[ShadowLevel()];
        if (mine) shader = mine;
    }
    return o_SetPixelShader(dev, shader);
}

typedef HRESULT(STDMETHODCALLTYPE* DrawIndexed_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static DrawIndexed_t o_DrawIndexed = nullptr;

// Is it a thing of the world? The interface uses the same shader for its models, with another view.
static bool InTheWorld(const float* c /* c20..c29 */) {
    for (int col = 0; col < 4; col += 3)
        for (int j = 0; j < 4; ++j) {
            float want = j == 3 ? g_viewProj[12 + col] : 0, size = 0.02f + fabsf(want);
            for (int k = 0; k < 3; ++k) { float t = c[(7 + k) * 4 + j] * g_viewProj[k * 4 + col]; want += t; size += fabsf(t); }
            if (fabsf(want - c[col * 4 + j]) > size * 0.002f) return false;
        }
    return true;
}

static HRESULT STDMETHODCALLTYPE Hook_DrawIndexed(IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, INT base, UINT minIndex, UINT vertices, UINT start, UINT prims) {
    if (g_scene && !g_busy) {
        IDirect3DPixelShader9* shader = nullptr;
        dev->GetPixelShader(&shader);
        if (shader) shader->Release();
        if (shader && shader == g_variants[ShadowLevel()]) {
            float c[17][4];  // c20..c36
            if (SUCCEEDED(dev->GetVertexShaderConstantF(20, c[0], 17))) {
                if (!InTheWorld(c[0])) SceneOff();
                else if (ShadowLevel()) {
                    if (memcmp(c[16], g_eye, sizeof(g_eye)) != 0) SetConstants(ShadowLevel(), c[16]);
                    bool ground = c[7][0] == 1 && c[8][1] == 1 && c[9][2] == 1 && fabsf(c[7][3]) < 1e6f;
                    DWORD write = 0;
                    dev->GetRenderState(D3DRS_ZWRITEENABLE, &write);
                    if (ground && !g_groundDecl) dev->GetVertexDeclaration(&g_groundDecl);
                    if (!ground && write && type == D3DPT_TRIANGLELIST && c[12][3] > 0.5f && g_next.size() < 3000) {
                        Piece p = {};
                        dev->GetStreamSource(0, &p.vb, &p.offset, &p.stride);
                        dev->GetIndices(&p.ib);
                        dev->GetVertexDeclaration(&p.decl);
                        p.base = base; p.minIndex = minIndex; p.vertices = vertices; p.start = start; p.prims = prims;
                        for (int i = 0; i < 3; ++i) {
                            p.at[i] = (int64_t)(c[7 + i][3] * 65536.0f) + Origin(i);
                            for (int j = 0; j < 3; ++j) p.m[i * 3 + j] = c[7 + i][j];
                        }
                        if (p.vb && p.ib && p.decl) g_next.push_back(p);
                        else { if (p.vb) p.vb->Release(); if (p.ib) p.ib->Release(); if (p.decl) p.decl->Release(); }
                    }
                }
            }
        }
    }
    return o_DrawIndexed(dev, type, base, minIndex, vertices, start, prims);
}

void ShadowsOnDevice(IDirect3DDevice9* dev) {
    if (!o_SetPixelShader) o_SetPixelShader = (SetPixelShader_t)HookVTable(dev, 107, (void*)Hook_SetPixelShader);
    if (!o_DrawIndexed) o_DrawIndexed = (DrawIndexed_t)HookVTable(dev, 82, (void*)Hook_DrawIndexed);
}

void InstallShadows() {
    bool light = PatchCallSite(0x4B1A9C, 0x448170, (void*)Hook_SetLight);
    bool column = PatchCallSite(0x4AC6C9, 0x47F3C0, (void*)Hook_ColumnSeen);
    Log("Luz e sombras: luz=%s terreno=%s", light ? "ok" : "FALHOU", column ? "ok" : "FALHOU");
}

} // namespace cwe
