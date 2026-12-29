// Cube World Expanded - the same world, made faster
//
// Flying or riding, the terrain arrives later than the player: the thread that makes the zones
// spends most of its time in four functions, rewritten here to give exactly the same result (the
// worlds already explored must not change by a single block):
//   0x4C0EF0 smooth noise: a pure function that is asked for the same points over and over
//   0x5CADE0 which cell of the region map is the closest to a column
//   0x450C50 size of a column of blocks: a new allocation and a copy per block added
//   0x59A0E0 light inside caves and under the trees: always 16 passes over every block
// The terrain thread uses the last one too, for every piece it builds, holding the zones' lock.
#include "gameapi.h"
#include <algorithm>
#include <intrin.h>
#include <vector>

namespace cwe {
using namespace game;

typedef unsigned char Byte;
struct Column { int unused[4]; int base; int unused2; Byte* blocks; int count; };  // 32 bytes; a block has 4
static_assert(sizeof(Column) == 32, "column of the world");

// Replaces the start of a function (whole instructions, position independent). Returns a way to
// call the original one.
static void* Detour(ULONG_PTR va, const Byte* expected, int size, void* hook) {
    auto code = (Byte*)Addr(va);
    if (memcmp(code, expected, (size_t)size) != 0) return nullptr;
    auto t = (Byte*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!t || !VirtualProtect(code, (SIZE_T)size, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    memcpy(t, code, (size_t)size);
    t[size] = 0xE9;
    int back = (int)((ULONG_PTR)(code + size) - (ULONG_PTR)(t + size + 5)), to = (int)((ULONG_PTR)hook - (ULONG_PTR)(code + 5));
    memcpy(t + size + 1, &back, 4);
    code[0] = 0xE9;
    memcpy(code + 1, &to, 4);
    for (int i = 5; i < size; ++i) code[i] = 0x90;
    VirtualProtect(code, (SIZE_T)size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, (SIZE_T)size);
    return t;
}

// ---------------------------------------------------------------- noise
typedef float(__cdecl * Noise_t)(double x, double y);
static Noise_t o_Noise = nullptr;
struct Known { uint64_t x, y; float value; int used; };
static const unsigned kKnown = 16384;
static DWORD g_tls = TLS_OUT_OF_INDEXES;

static float __cdecl FastNoise(double x, double y) {
    // One table per thread, no locks. fs:[0xE10] = the first 64 slots, as TlsGetValue reads them.
    auto known = (Known*)(g_tls < 64 ? (void*)__readfsdword(0xE10 + g_tls * 4) : TlsGetValue(g_tls));
    if (!known) {
        known = (Known*)calloc(kKnown, sizeof(Known));
        if (!known) return o_Noise(x, y);
        TlsSetValue(g_tls, known);
    }
    uint64_t a, b;
    memcpy(&a, &x, 8);
    memcpy(&b, &y, 8);
    uint64_t h = (a ^ (b * 0x9E3779B97F4A7C15ull)) * 0xD6E8FEB86659FD93ull;
    Known& k = known[(unsigned)(h >> 40) & (kKnown - 1)];
    if (k.used && k.x == a && k.y == b) return k.value;
    float value = o_Noise(x, y);
    k.x = a; k.y = b; k.value = value; k.used = 1;
    return value;
}

// ---------------------------------------------------------------- closest cell
typedef int*(__thiscall * Cell_t)(void* world, int* out, int x, int y);
static Cell_t o_Cell = nullptr;

static int Shift14(int v) { return (v + (v < 0 ? 0x3FFF : 0)) >> 14; }
static unsigned RoundToFloat(uint64_t v) {  // as a float would keep it: 24 bits, half to even
    int drop = 0;
    while ((v >> drop) >= (1u << 24)) ++drop;
    if (!drop) return (unsigned)v;
    uint64_t kept = v >> drop, rest = v & ((1ull << drop) - 1), half = 1ull << (drop - 1);
    if (rest > half || (rest == half && (kept & 1))) ++kept;
    return (unsigned)(kept << drop);
}

static int* __fastcall FastCell(void* world, void* /*edx*/, int* out, int x, int y) {
    // The borders are bent by noise. volatile: rounded to float at each step, as the game does.
    volatile float bendX = FastNoise((double)y * 0.0005, 3423.0), bendY = FastNoise((double)x * 0.0005, 23421.0);
    bendX = bendX * 3.0f; bendX = bendX * 256.0f;
    bendY = bendY * 3.0f; bendY = bendY * 256.0f;
    volatile float fx = (float)x, fy = (float)y;
    fx = fx + bendX; fy = fy + bendY;
    int px = (int)fx, py = (int)fy;
    out[0] = out[1] = -1;
    int best = 0;
    bool any = false;
    int x1 = Shift14(x + 0x4000), y0 = Shift14(y - 0x4000), y1 = Shift14(y + 0x4000);
    for (int cx = Shift14(x - 0x4000); cx <= x1; ++cx)
        for (int cy = y0; cy <= y1; ++cy) {
            if (cx < 0 || cy < 0 || cx >= 0x400 || cy >= 0x400) continue;
            int* cell = Field<int*>(world, 0x4000BC + ((unsigned)cx * 0x400 + (unsigned)cy) * 4);
            if (!cell) continue;
            int64_t dx = (int64_t)cell[0] - px, dy = (int64_t)cell[1] - py;
            int d = (int)RoundToFloat((uint64_t)RoundToFloat((uint64_t)(dx * dx)) + RoundToFloat((uint64_t)(dy * dy)));
            if (any && d >= best) continue;
            any = true;
            best = d;
            out[0] = cx; out[1] = cy;
        }
    return out;
}

// ---------------------------------------------------------------- size of a column
typedef void*(__cdecl * Realloc_t)(void* p, size_t size);
static Realloc_t g_realloc = nullptr;  // of the game's own C runtime, where its new and delete go
typedef void(__thiscall * Resize_t)(Column* c, int count, int below);
static Resize_t o_Resize = nullptr;

static void __fastcall FastResize(Column* c, void* /*edx*/, int count, int below) {
    int had = c->count;
    if (count <= had || had <= 0 || !c->blocks || below < 0 || count > 0x100000) { o_Resize(c, count, below); return; }
    auto p = (Byte*)g_realloc(c->blocks, (size_t)count * 4);
    if (!p) { o_Resize(c, count, below); return; }
    if (below) {
        memmove(p + below * 4, p, (size_t)had * 4);
        memset(p, 0, (size_t)below * 4);
    }
    if (count > had + below) memset(p + (had + below) * 4, 0, (size_t)(count - had - below) * 4);
    c->blocks = p;
    c->base -= below;
    c->count = count;
}

// ---------------------------------------------------------------- light
// A block: [0] light, [1] next light, [2] light now, [3] kind (low 5 bits; 0 air, 2 water, 13 lamp).
// Open sky is 255; every pass, air takes 85% of the brightest of its six neighbours.
typedef Column*(__thiscall * GetColumn_t)(void* world, int x, int y, void* zone);
typedef void(__thiscall * Light_t)(void* world, int x0, int y0, int x1, int y1, int margin, void* zone);
static Light_t o_Light = nullptr;

static inline bool Open(const Byte* b) { int kind = b[3] & 0x1F; return kind == 0 || kind == 2; }
static inline int Shine(const Byte* b) {
    int kind = b[3] & 0x1F;
    if (kind == 13) return 255;
    if (kind != 0 && kind != 2) return 0;
    return b[2] < 5 ? 5 : b[2];
}
struct Outside { int none, above, ground; };  // what the game answers where there is no block
static inline int ShineAt(const Column* c, int z, const Outside& o) {
    if (!c || z < c->base) return o.none;
    if (z >= c->base + c->count) return z > 0 ? o.above : o.ground;
    const Byte* b = c->blocks + (z - c->base) * 4;
    if (!(b[3] & 0x1F) && z <= 0 && !(b[3] & 0x40)) return o.ground;
    return Shine(b);
}

static void __fastcall FastLight(void* world, void* /*edx*/, int x0, int y0, int x1, int y1, int margin, void* zone) {
    const int ax = x0 - margin, ay = y0 - margin, w = x1 + margin - ax, h = y1 + margin - ay;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) { o_Light(world, x0, y0, x1, y1, margin, zone); return; }
    const Outside out = { Shine((Byte*)Addr(0x76B7D4)), Shine((Byte*)Addr(0x76B7D0)), Shine((Byte*)Addr(0x76B7CC)) };
    // With a frame of one column around, for the neighbours.
    const int row = h + 2;
    std::vector<Column*> col((size_t)(w + 2) * row);
    std::vector<Byte> now(col.size(), 0), next(col.size(), 0);
    for (int x = -1; x <= w; ++x)
        for (int y = -1; y <= h; ++y) col[(size_t)((x + 1) * row + y + 1)] = ((GetColumn_t)Addr(0x4347A0))(world, ax + x, ay + y, zone);
    for (int x = 1; x <= w; ++x)
        for (int y = 1; y <= h; ++y) {
            Column* c = col[(size_t)(x * row + y)];
            if (!c) continue;
            bool sky = true;
            bool dark = false;
            for (int i = c->count - 1; i >= 0; --i) {
                Byte* b = c->blocks + i * 4;
                if (!Open(b)) { sky = false; continue; }
                b[1] = b[2] = sky ? 255 : 0;
                dark |= !sky;
            }
            now[(size_t)(x * row + y)] = dark ? 1 : 0;  // worth looking at in the first pass
        }
    // Only what is next to something that changed in the last pass can change in this one.
    const std::vector<Byte> hollow = now;
    std::vector<Byte> changed(col.size(), 1);  // all of them, the first time; never the frame after it
    for (int pass = 0; pass < 16; ++pass) {
        bool any = false;
        for (int x = 1; x <= w; ++x)
            for (int y = 1; y <= h; ++y) {
                const size_t at = (size_t)(x * row + y);
                next[at] = 0;
                if (!hollow[at] || !(changed[at] | changed[at - 1] | changed[at + 1] | changed[at - (size_t)row] | changed[at + (size_t)row])) continue;
                Column* c = col[at];
                const Column *n0 = col[at - (size_t)row], *n1 = col[at + (size_t)row], *n2 = col[at - 1], *n3 = col[at + 1];
                for (int i = 0; i < c->count; ++i) {
                    Byte* b = c->blocks + i * 4;
                    if (!Open(b) || b[2] == 255) continue;
                    const int z = c->base + i;
                    int m = ShineAt(n0, z, out), v;
                    if ((v = ShineAt(n1, z, out)) > m) m = v;
                    if ((v = ShineAt(n2, z, out)) > m) m = v;
                    if ((v = ShineAt(n3, z, out)) > m) m = v;
                    if ((v = ShineAt(c, z - 1, out)) > m) m = v;
                    if ((v = ShineAt(c, z + 1, out)) > m) m = v;
                    b[1] = (Byte)(m * 85 / 100);
                    if (b[1] != b[2]) next[at] = 1;
                }
                any |= next[at] != 0;
            }
        if (!any) break;
        if (!pass) std::fill(changed.begin(), changed.end(), (Byte)0);
        for (size_t at = 0; at < col.size(); ++at) {
            if (!next[at]) continue;
            Column* c = col[at];
            for (int i = 0; i < c->count; ++i) { Byte* b = c->blocks + i * 4; if (Open(b)) b[2] = b[1]; }
        }
        changed.swap(next);
    }
    for (int x = margin + 1; x <= w - margin; ++x)
        for (int y = margin + 1; y <= h - margin; ++y) {
            Column* c = col[(size_t)(x * row + y)];
            if (c) for (int i = 0; i < c->count; ++i) { Byte* b = c->blocks + i * 4; if (Open(b)) b[0] = b[2]; }
        }
}

void InstallFastGen() {
    if (!Cfg().fastWorld) { Log("Mundo mais rapido: desligado"); return; }
    static const Byte noise[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C };
    static const Byte cell[] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x84, 0x00, 0x00, 0x00 };
    static const Byte resize[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08 };
    static const Byte light[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x28 };
    g_tls = TlsAlloc();
    HMODULE crt = GetModuleHandleW(L"msvcr110.dll");
    g_realloc = crt ? (Realloc_t)(void*)GetProcAddress(crt, "realloc") : nullptr;
    if (g_tls != TLS_OUT_OF_INDEXES) o_Noise = (Noise_t)Detour(0x4C0EF0, noise, sizeof(noise), (void*)FastNoise);
    if (o_Noise) o_Cell = (Cell_t)Detour(0x5CADE0, cell, sizeof(cell), (void*)FastCell);
    if (g_realloc) o_Resize = (Resize_t)Detour(0x450C50, resize, sizeof(resize), (void*)FastResize);
    o_Light = (Light_t)Detour(0x59A0E0, light, sizeof(light), (void*)FastLight);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Mundo mais rapido: ruido=%s regiao=%s colunas=%s luz=%s", st(o_Noise != nullptr), st(o_Cell != nullptr), st(o_Resize != nullptr), st(o_Light != nullptr));
}

} // namespace cwe
