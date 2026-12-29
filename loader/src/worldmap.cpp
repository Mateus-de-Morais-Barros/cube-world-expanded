// Cube World Expanded - world map: waypoints and walking to a point
//
// Both the big map and the minimap are drawn by 0x5FC1B0 (thiscall, 10 arguments): centre
// (int64 x,y,z, 16.16 blocks), screen centre x/y, screen w/h, rotation, scale, ... Every map
// piece is drawn through 0x4482A0(world, view, projection); we copy view and projection there
// and use them to turn world positions into pixels and clicks into world positions.
// One map unit = 8 blocks (piece translation = 32 * (block - centre) / 256, see 0x5FD1E2).
//
// Walking: the camera yaw (GameController+0x1B8, degrees) is pointed at the target and W is
// held (dinput_hooks.cpp). Forward is (sin yaw, -cos yaw). There is no path finding in the
// game: when the player stops advancing we jump and then try walking around the obstacle.
#include "common.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }
template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

// ---------------------------------------------------------------- map transforms
struct View { float v[16], p[16]; double cx, cy; int w, h; DWORD tick; bool valid; };
static View g_views[2];         // 0 = big map, 1 = minimap
static View* g_current = nullptr;

typedef void(__thiscall * DrawMap_t)(void*, const int64_t*, int, int, int, int, void*, DWORD, void*, int, int);
typedef void(__thiscall * SetMatrices_t)(void*, const float*, const float*, const float*);
static const ULONG_PTR kFnDrawMap = 0x5FC1B0, kFnSetMatrices = 0x4482A0;

static void DrawMap(int which, void* self, const int64_t* c, int x, int y, int w, int h, void* rot, DWORD scale, void* t, int n, int f) {
    View& view = g_views[which];
    view.cx = (double)c[0] / 65536.0;
    view.cy = (double)c[1] / 65536.0;
    view.w = w;
    view.h = h;
    g_current = &view;
    ((DrawMap_t)Addr(kFnDrawMap))(self, c, x, y, w, h, rot, scale, t, n, f);
    g_current = nullptr;
}
static void __fastcall Hook_BigMap(void* s, void*, const int64_t* c, int x, int y, int w, int h, void* r, DWORD k, void* t, int n, int f) {
    DrawMap(0, s, c, x, y, w, h, r, k, t, n, f);
}
static void __fastcall Hook_MiniMap(void* s, void*, const int64_t* c, int x, int y, int w, int h, void* r, DWORD k, void* t, int n, int f) {
    DrawMap(1, s, c, x, y, w, h, r, k, t, n, f);
}
static void __fastcall Hook_Matrices(void* self, void*, const float* world, const float* view, const float* proj) {
    if (g_current) {
        memcpy(g_current->v, view, 64);
        memcpy(g_current->p, proj, 64);
        g_current->tick = GetTickCount();
        g_current->valid = true;
    }
    ((SetMatrices_t)Addr(kFnSetMatrices))(self, world, view, proj);
}

// The big map also has an "open" flag of its own, so a slow frame must not make it look closed.
static bool Fresh(const View& v) { return v.valid && GetTickCount() - v.tick < (&v == &g_views[0] ? 2500u : 700u); }

static void Combined(const View& v, float m[16]) {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            m[r * 4 + c] = 0;
            for (int k = 0; k < 4; ++k) m[r * 4 + c] += v.v[r * 4 + k] * v.p[k * 4 + c];
        }
}

static bool Project(const View& v, double bx, double by, float* sx, float* sy) {
    float m[16];
    Combined(v, m);
    float x = (float)((bx - v.cx) / 8.0), y = (float)((by - v.cy) / 8.0);
    float w = x * m[3] + y * m[7] + m[15];
    if (w <= 0.001f) return false;
    *sx = ((x * m[0] + y * m[4] + m[12]) / w + 1) * 0.5f * v.w;
    *sy = (1 - (x * m[1] + y * m[5] + m[13]) / w) * 0.5f * v.h;
    return true;
}

// Inverse of Project on the plane at the player's height: two linear equations in x, y.
static bool Unproject(const View& v, float sx, float sy, double* bx, double* by) {
    float m[16];
    Combined(v, m);
    double nx = sx / v.w * 2.0 - 1.0, ny = 1.0 - sy / v.h * 2.0;
    double a = m[0] - nx * m[3], b = m[4] - nx * m[7], e = nx * m[15] - m[12];
    double c = m[1] - ny * m[3], d = m[5] - ny * m[7], f = ny * m[15] - m[13];
    double det = a * d - b * c;
    if (fabs(det) < 1e-9) return false;
    double x = (e * d - b * f) / det, y = (a * f - e * c) / det;
    if (x * m[3] + y * m[7] + m[15] <= 0) return false;  // above the horizon
    *bx = v.cx + x * 8.0;
    *by = v.cy + y * 8.0;
    return *bx > 0 && *by > 0 && *bx < 16777216.0 && *by < 16777216.0;
}

bool BigMapVisible() {
    void* gc = GameControllerPtr();
    return gc && Field<unsigned char>(gc, 0x8006E4) && Fresh(g_views[0]);
}
bool MiniMapVisible() { return !BigMapVisible() && Fresh(g_views[1]); }
bool MapToScreen(bool big, double x, double y, float* sx, float* sy) {
    const View& v = g_views[big ? 0 : 1];
    return Fresh(v) && Project(v, x, y, sx, sy);
}
bool ScreenToMap(float sx, float sy, double* x, double* y) { return Fresh(g_views[0]) && Unproject(g_views[0], sx, sy, x, y); }

bool PlayerPosition(double* x, double* y) {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (!player) return false;
    *x = (double)Field<int64_t>(player, 0x10) / 65536.0;
    *y = (double)Field<int64_t>(player, 0x18) / 65536.0;
    return true;
}

// ---------------------------------------------------------------- waypoints
// cwe\waypoints.txt: one "seed x y number visited" per line (number 0 = last death). Shared by all characters of a world.
static std::vector<Waypoint> g_all;
static bool g_loaded = false;

static int Seed() {
    void* gc = GameControllerPtr();
    return gc ? Field<int>(gc, 0x800A50) : 0;
}
static std::wstring FilePath() { return CweDir() + L"waypoints.txt"; }

static void Load() {
    g_loaded = true;
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        Waypoint w = { 0, 0, 0, 0, 0 };  // files of the first version have no "visited"
        if (sscanf(line, "%d %lf %lf %d %d", &w.seed, &w.x, &w.y, &w.number, &w.visited) >= 4) g_all.push_back(w);
    }
    fclose(f);
}
static void Save() {
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) { Log("Waypoints: nao consegui salvar"); return; }
    for (auto& w : g_all) fprintf(f, "%d %.1f %.1f %d %d\n", w.seed, w.x, w.y, w.number, w.visited);
    fclose(f);
}

std::vector<Waypoint> Waypoints() {
    if (!g_loaded) Load();
    std::vector<Waypoint> out;
    int seed = Seed();
    for (auto& w : g_all) if (w.seed == seed) out.push_back(w);
    return out;
}
void AddWaypoint(double x, double y) {
    auto here = Waypoints();
    int number = 1;
    for (bool used = true; used;) {
        used = false;
        for (auto& w : here) if (w.number == number) { used = true; ++number; break; }
    }
    Waypoint w = { Seed(), x, y, number, 0 };
    g_all.push_back(w);
    Save();
}
void RemoveWaypoint(int number) {
    int seed = Seed();
    for (size_t i = 0; i < g_all.size(); ++i)
        if (g_all[i].seed == seed && g_all[i].number == number) { g_all.erase(g_all.begin() + i); break; }
    Save();
}

void MapUpdate() {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    static void* who = nullptr;
    static bool alive = false;
    double px, py;
    if (!player || !PlayerPosition(&px, &py)) { who = nullptr; alive = false; return; }
    if (player != who) { who = player; alive = false; }
    if (!g_loaded) Load();
    int seed = Seed();
    bool now = Field<float>(player, 0x16C) > 0;
    if (alive && !now) {
        StopWalking(nullptr);
        if (Cfg().deathMarker) {  // only the last one is kept
            for (size_t i = g_all.size(); i-- > 0;)
                if (g_all[i].seed == seed && g_all[i].number == 0) g_all.erase(g_all.begin() + i);
            Waypoint w = { seed, px, py, 0, 1 };
            g_all.push_back(w);
            Save();
            Log("Mapa: ultima morte em %.0f, %.0f", px, py);
        }
    }
    alive = now;
    for (auto& w : g_all)
        if (now && w.seed == seed && !w.visited && hypot(w.x - px, w.y - py) < 60.0) {
            w.visited = 1;
            Save();
        }
}

// ---------------------------------------------------------------- cities
// The map (gc+0x800D44) keeps one 0x34 byte entry per zone (256 blocks), with bit 0 of +0x30 set
// once the player has been there, and one place per 8x8 zones: +0 x, +8 y (int64), +0x10 radius,
// +0x18 type (1 = city). The game draws the city's icon and name on the big map by itself.
struct GameString { union { wchar_t buf[8]; wchar_t* ptr; }; unsigned len, cap; };  // MSVC 2012 std::wstring
typedef char*(__thiscall * MapCell_t)(void* map, int x, int y);
typedef void*(__thiscall * PlaceName_t)(void* names, void* out, void* world, void* place);
typedef void(__cdecl * GameFree_t)(void*);

static std::string PlaceName(void* gc, void* place) {
    GameString out;
    memset(&out, 0, sizeof(out));
    out.cap = 7;
    char* world = (char*)gc + 0x2E4;
    ((PlaceName_t)Addr(0x4E5590))(world + 0x30, &out, world, place);
    std::string name = Narrow(std::wstring(out.cap >= 8 ? out.ptr : out.buf, out.len));
    if (out.cap >= 8) ((GameFree_t)Addr(0x68D66E))(out.ptr);
    return name;
}

// The bright part of the map: bit 0 of each zone (256 x 256 blocks) the player has been near.
bool BeenThere(double x, double y) {
    void* gc = GameControllerPtr();
    if (!gc) return false;
    char* zone = ((MapCell_t)Addr(0x602440))((char*)gc + 0x800D44, (int)(x / 256.0), (int)(y / 256.0));
    return zone && (zone[0x30] & 1);
}

static void CitiesAround(void* gc, double bx, double by, std::vector<City>& out) {
    void* map = (char*)gc + 0x800D44;
    int cx = (int)(bx / 2048.0), cy = (int)(by / 2048.0);
    for (int x = cx - 24; x <= cx + 24; ++x)
        for (int y = cy - 24; y <= cy + 24; ++y) {
            char* place = ((MapCell_t)Addr(0x6023B0))(map, x, y);
            if (!place || Field<int>(place, 0x18) != 1) continue;
            City c;
            c.x = (double)Field<int64_t>(place, 0) / 65536.0;
            c.y = (double)Field<int64_t>(place, 8) / 65536.0;
            c.radius = Field<float>(place, 0x10);
            if (!BeenThere(c.x, c.y)) continue;
            bool known = false;
            for (auto& o : out) if (o.x == c.x && o.y == c.y) known = true;
            if (known) continue;
            c.name = PlaceName(gc, place);
            out.push_back(c);
        }
}

// Any named place within `reach` cells of 2048 blocks. Not only the ones already visited.
std::vector<Place> PlacesAround(double bx, double by, int reach) {
    std::vector<Place> out;
    void* gc = GameControllerPtr();
    if (!gc) return out;
    void* map = (char*)gc + 0x800D44;
    int cx = (int)(bx / 2048.0), cy = (int)(by / 2048.0);
    for (int x = cx - reach; x <= cx + reach; ++x)
        for (int y = cy - reach; y <= cy + reach; ++y) {
            char* at = ((MapCell_t)Addr(0x6023B0))(map, x, y);
            if (!at || !Field<int>(at, 0x18)) continue;
            Place p;
            p.cellX = x; p.cellY = y;
            p.x = (double)Field<int64_t>(at, 0) / 65536.0;
            p.y = (double)Field<int64_t>(at, 8) / 65536.0;
            p.radius = Field<float>(at, 0x10);
            p.type = Field<int>(at, 0x18);
            p.kind = Field<int>(at, 0x1C);
            p.level = Field<int>(at, 0x24);
            p.name = PlaceName(gc, at);
            out.push_back(p);
        }
    return out;
}

std::vector<City> VisitedCities() {
    static std::vector<City> list;
    static DWORD last = 0;
    static int seed = 0;
    void* gc = GameControllerPtr();
    double px, py;
    if (!gc || !PlayerPosition(&px, &py)) { list.clear(); last = 0; return list; }
    DWORD now = GetTickCount();
    if (last && seed == Seed() && now - last < 1000) return list;
    last = now;
    seed = Seed();
    list.clear();
    CitiesAround(gc, px, py, list);
    if (Fresh(g_views[0])) CitiesAround(gc, g_views[0].cx, g_views[0].cy, list);
    return list;
}

// ---------------------------------------------------------------- fast travel
int PlayerCoins() {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    return player ? Field<int>(player, 0x1304) : 0;
}
int TravelCost(double x, double y) {
    double px, py;
    if (Cfg().travelCost <= 0 || !PlayerPosition(&px, &py)) return 0;
    int cost = (int)(hypot(x - px, y - py) * Cfg().travelCost / 100.0 * QuestTravelDiscount(x, y));
    return cost < 0 ? 0 : cost;
}
// Same steps as the game's own travel between teleport stones (0x47DF5A): lock the world, write
// the position with z = 0 (the game lifts the player to the ground), unlock, close the map.
bool TravelTo(double x, double y) {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    int cost = TravelCost(x, y);
    if (!player || Field<float>(player, 0x16C) <= 0 || PlayerCoins() < cost) return false;
    StopWalking(nullptr);
    typedef void(__thiscall * Lock_t)(void* world);
    void* world = (unsigned char*)gc + 0x2E4;
    ((Lock_t)Addr(0x601CB0))(world);
    Field<int64_t>(player, 0x10) = (int64_t)(x * 65536.0);
    Field<int64_t>(player, 0x18) = (int64_t)(y * 65536.0);
    Field<int64_t>(player, 0x20) = 0;
    ((Lock_t)Addr(0x601E90))(world);
    Field<int>(player, 0x1304) -= cost;
    Field<unsigned char>(gc, 0x8006E4) = 0;
    Log("Viagem rapida para %.0f, %.0f (%d moedas)", x, y, cost);
    return true;
}

// ---------------------------------------------------------------- walking
static bool g_walking = false;
static double g_tx = 0, g_ty = 0, g_best = 0;
static DWORD g_bestTick = 0, g_checkTick = 0, g_detourUntil = 0, g_jumpUntil = 0;
static double g_lastX = 0, g_lastY = 0;
static int g_blocked = 0;
static float g_detour = 0;

void WalkTo(double x, double y) {
    double px, py;
    if (!PlayerPosition(&px, &py)) return;
    g_tx = x; g_ty = y;
    g_best = hypot(x - px, y - py);
    g_lastX = px; g_lastY = py;
    g_bestTick = g_checkTick = GetTickCount();
    g_detourUntil = g_jumpUntil = 0;
    g_blocked = 0;
    g_walking = true;
}
void StopWalking(const char* why) {
    if (g_walking && why) OverlaySetStatus(why);
    g_walking = false;
}
bool WalkTarget(double* x, double* y) { *x = g_tx; *y = g_ty; return g_walking; }
bool WalkJump() { return g_walking && GetTickCount() < g_jumpUntil; }

void WalkUpdate() {
    if (!g_walking) return;
    void* gc = GameControllerPtr();
    double px, py;
    if (!gc || !PlayerPosition(&px, &py)) { g_walking = false; return; }
    DWORD now = GetTickCount();
    double dx = g_tx - px, dy = g_ty - py, dist = hypot(dx, dy);
    if (dist < 4.0) { StopWalking("Você chegou"); return; }
    if (dist < g_best - 2.0) { g_best = dist; g_bestTick = now; }
    if (now - g_bestTick > 45000) { StopWalking("Não achei um caminho até lá"); return; }

    if (now - g_checkTick >= 600) {
        double moved = hypot(px - g_lastX, py - g_lastY);
        g_lastX = px; g_lastY = py; g_checkTick = now;
        if (moved < 1.5) {
            ++g_blocked;
            g_jumpUntil = now + 350;
            if (g_blocked >= 2) {  // jumping was not enough: go around, wider each time, both sides
                float angle = 50.0f + 25.0f * (float)((g_blocked / 2) % 4);
                g_detour = (g_blocked / 2) % 2 ? angle : -angle;
                g_detourUntil = now + 1200 + 300 * (DWORD)(g_blocked > 12 ? 12 : g_blocked);
            }
        } else if (now > g_detourUntil && g_blocked > 0) {
            --g_blocked;
        }
    }
    float yaw = (float)(atan2(dx, -dy) * 57.29577951308232);
    if (now < g_detourUntil) yaw += g_detour;
    float current = Field<float>(gc, 0x1AC);
    float turn = fmodf(yaw - current, 360.0f);
    if (turn > 180.0f) turn -= 360.0f;
    if (turn < -180.0f) turn += 360.0f;
    Field<float>(gc, 0x1B8) = current + turn;  // shortest way round
}

// ---------------------------------------------------------------- install
void InstallMapHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    bool big = PatchCallSite(0x4AE004, kFnDrawMap, (void*)Hook_BigMap);
    bool mini = PatchCallSite(0x4BABAF, kFnDrawMap, (void*)Hook_MiniMap);
    // Zoomed out / zoomed in (two passes): separate loops, same view and projection.
    bool mats = PatchCallSite(0x5FD602, kFnSetMatrices, (void*)Hook_Matrices);
    mats &= PatchCallSite(0x5FE27F, kFnSetMatrices, (void*)Hook_Matrices);
    mats &= PatchCallSite(0x5FE9B5, kFnSetMatrices, (void*)Hook_Matrices);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Mapa: mapa=%s minimapa=%s matrizes=%s", st(big), st(mini), st(mats));
}

} // namespace cwe
