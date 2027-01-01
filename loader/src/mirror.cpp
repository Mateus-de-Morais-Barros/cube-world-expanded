// Cube World Expanded - the mirror: change race and looks somewhere in the world
//
// The game has no mirror, so this is an object type of our own. gc+0x800724 is a vector with the
// model of each object type (0x4E of them, see 0x462C14); drawing checks its size. We make it
// longer and put a model built here in the new place. A model is 0x60 bytes: constructor
// 0x4E6A20(device, 0), then 0x4E7650(width, depth, height, rgb, 1), where black is empty.
//
// Who builds one has it anywhere (campfire.cpp). In the inns, one bedside table in each inn
// becomes a mirror: those places are already against a wall, with room in front.
#include "gameapi.h"
#include <vector>

namespace cwe {
using namespace game;

static const int kEntry = 0x188, kBedside = 0x14;
static bool g_ready = false;
static double g_nearest = 1e9;

static void MakeModel() {
    char* gc = (char*)Gc();
    void*** types = &Field<void**>(gc, 0x800724);
    int count = (int)(types[1] - types[0]);
    if (!types[0] || count < 0x4E) return;  // still loading
    g_ready = true;
    if (count > kMirrorObject) return;
    const int w = 18, d = 4, h = 34;
    static unsigned char rgb[w * d * h * 3];
    auto set = [&](int x, int y, int z, int r, int g, int b) {
        unsigned char* p = rgb + (x + (y + z * d) * w) * 3;
        p[0] = (unsigned char)r; p[1] = (unsigned char)g; p[2] = (unsigned char)b;
    };
    for (int z = 0; z < h; ++z)
        for (int x = 0; x < w; ++x) {
            if (z < 3) {  // two feet
                if (x < 5 || x >= w - 5) for (int y = 0; y < d; ++y) set(x, y, z, 92 + z * 8, 54 + z * 5, 26 + z * 3);
                continue;
            }
            int side = x < w - 1 - x ? x : w - 1 - x, top = h - 1 - z, low = z - 3, edge = side;
            if (top < edge) edge = top;
            if (low < edge) edge = low;
            if (side + top < 3) continue;  // corners cut at the top
            bool frame = edge < 3 || side + top < 6;
            for (int y = 1; y < d - 1; ++y) {
                int shade = ((x * 7 + z * 13 + y * 5) % 5) * 3;
                if (frame && edge == 2) set(x, y, z, 226 - shade, 176 - shade, 62);        // a golden line around the glass
                else if (frame) set(x, y, z, 122 + shade, 72 + shade, 34 + shade / 2);
                else {
                    int light = z * 2, gleam = (x + z) % 15 < 2 || (x + z) % 15 == 4 ? 48 : 0;
                    set(x, y, z, 112 + light / 2 + gleam, 168 + light / 2 + gleam / 2, 196 + light / 2 + gleam / 3);
                }
            }
            if (frame && edge < 2) for (int y = 0; y < d; y += d - 1) set(x, y, z, 104 + z, 60 + z / 2, 28);
        }
    typedef void*(__cdecl * New_t)(unsigned size);
    typedef void*(__thiscall * NewModel_t)(void* model, void* device, int zero);
    typedef void(__thiscall * SetVoxels_t)(void* model, int w, int d, int h, const void* rgb, int flag);
    typedef void(__thiscall * Resize_t)(void* vector, int count, void* const* value);
    void* model = ((New_t)Addr(0x68D668))(0x60);
    if (!model) return;
    ((NewModel_t)Addr(0x4E6A20))(model, Field<void*>(gc, 0x300 + 0x10), 0);
    ((SetVoxels_t)Addr(0x4E7650))(model, w, d, h, rgb, 1);
    void* none = nullptr;
    Lock lock;
    ((Resize_t)Addr(0x4871E0))(types, kMirrorObject + 1, &none);
    types[0][kMirrorObject] = model;
    Log("Espelho: modelo pronto (%d tipos de objeto antes)", count);
}

bool MirrorReady() { return g_ready; }

void MirrorUpdate() {
    if (!InWorld()) { g_nearest = 1e9; return; }
    if (!g_ready) MakeModel();
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (!g_ready || now - last < 300) return;
    last = now;
    Lock lock;
    typedef void*(__thiscall * ZoneAt_t)(void* world, int x, int y);
    void* player = Player();
    int zx = (int)(Field<int64_t>(player, kPos) >> 24), zy = (int)(Field<int64_t>(player, kPos + 8) >> 24);
    double nearest = 1e9;
    static std::vector<char*> tables;
    static std::vector<std::pair<double, double>> mirrors;
    tables.clear(); mirrors.clear();
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) {
            void* zone = ((ZoneAt_t)Addr(0x434D10))(World(), zx + i, zy + j);
            if (!zone) continue;
            for (char* o = Field<char*>(zone, 0x0C); o < Field<char*>(zone, 0x10); o += kEntry) {
                double x = (double)Field<int64_t>(o, 8) / 65536.0, y = (double)Field<int64_t>(o, 16) / 65536.0, z = (double)Field<int64_t>(o, 24) / 65536.0;
                if (*(int*)o == kMirrorObject) {
                    mirrors.push_back({ x, y });
                    double off = fabs(z - Coord(player, 2)) > 5 ? 1e9 : Distance2(x, y);
                    if (off < nearest) nearest = off;
                } else if (*(int*)o == kBedside) tables.push_back(o);
            }
        }
    g_nearest = nearest;
    for (char* o : tables) {
        double x = (double)Field<int64_t>(o, 8) / 65536.0, y = (double)Field<int64_t>(o, 16) / 65536.0;
        bool has = false;
        for (auto& m : mirrors) has |= hypot(m.first - x, m.second - y) < 45;
        if (has) continue;
        *(int*)o = kMirrorObject;
        Field<float>(o, 0x24) = 1.6f; Field<float>(o, 0x28) = 0.4f; Field<float>(o, 0x2C) = 3.0f;
        mirrors.push_back({ x, y });
    }
}

bool MirrorNear() { return g_nearest < 3.2; }

} // namespace cwe
