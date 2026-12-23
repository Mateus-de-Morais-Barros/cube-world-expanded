// Cube World Expanded - campfires built by the player
//
// Objects of the world (stations, chests, furniture...) are 0x188 byte entries of a vector in the
// zone that holds them (zone+0x0C); a campfire is type 0x41. World generation makes one at
// 0x5AD3CB: constructor 0x58EAA0, type, position (+8, int64 x y z), quarter turns (+0x20), size
// (+0x24) and 0x5A0E00 to append it. We do the same. Zones are generated again each time they
// are loaded, so ours are listed in cwe\campfires.txt (by world seed) and put back.
#include "gameapi.h"

namespace cwe {
using namespace game;

static const int kFire = 0x41, kEntry = 0x188, kMostFires = 60;
static const int kLogs = 5, kFibres = 2, kLogsBack = 3;
struct Fire { int seed; int64_t pos[3]; int turn; };
static std::vector<Fire> g_fires;
static bool g_loaded = false;

static std::wstring FilePath() { return CweDir() + L"campfires.txt"; }
static void LoadFires() {
    if (g_loaded) return;
    g_loaded = true;
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    Fire c;
    double x, y, z;
    while (fscanf(f, "%d %lf %lf %lf %d", &c.seed, &x, &y, &z, &c.turn) == 5) {
        c.pos[0] = (int64_t)(x * 65536.0); c.pos[1] = (int64_t)(y * 65536.0); c.pos[2] = (int64_t)(z * 65536.0);
        g_fires.push_back(c);
    }
    fclose(f);
}
static void SaveFires() {
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& c : g_fires)
        fprintf(f, "%d %.4f %.4f %.4f %d\n", c.seed, (double)c.pos[0] / 65536.0, (double)c.pos[1] / 65536.0, (double)c.pos[2] / 65536.0, c.turn);
    fclose(f);
}

// ---------------------------------------------------------------- the world
typedef void*(__thiscall * ZoneAt_t)(void* world, int zoneX, int zoneY);
typedef unsigned char*(__thiscall * GetBlock_t)(void* world, int x, int y, int z, void* zone);
typedef void*(__thiscall * NewObject_t)(void* object);
typedef void(__thiscall * PushObject_t)(void* list, void* object);

static void* ZoneOf(const Fire& c) { return ((ZoneAt_t)Addr(0x434D10))(World(), (int)(c.pos[0] >> 24), (int)(c.pos[1] >> 24)); }

static char* FindIn(void* zone, const Fire& c) {
    for (char* o = Field<char*>(zone, 0x0C); o < Field<char*>(zone, 0x10); o += kEntry)
        if (*(int*)o == kFire && memcmp(o + 8, c.pos, 16) == 0) return o;
    return nullptr;
}

// zone+0xAC: 32x32 cells of 8 blocks, each a list {head, size} of the objects in it. Aiming and
// collisions go through it, and its nodes {next, prev, object, zoneX, zoneY, index} point into the
// vector: they must be corrected whenever the vector grows or loses an entry.
struct Entry { char* object; int zoneX, zoneY, index; };
struct Node { Node *next, *prev; Entry entry; };
struct Cell { Node* head; int size; };
typedef void(__thiscall * PushEntry_t)(void* cell, const Entry* entry);
typedef void(__cdecl * Delete_t)(void*);

static void Regrid(void* zone, int removed) {  // removed: the last entry took its place
    Cell* cells = Field<Cell*>(zone, 0xAC);
    if (!cells) return;
    char* first = Field<char*>(zone, 0x0C);
    int count = (int)((Field<char*>(zone, 0x10) - first) / kEntry);
    for (int i = 0; i < 32 * 32; ++i) {
        Node* head = cells[i].head;
        if (!head) continue;
        for (Node* n = head->next; n != head;) {
            Node* next = n->next;
            if (removed >= 0 && n->entry.index == removed) {
                n->prev->next = next; next->prev = n->prev;
                --cells[i].size;
                ((Delete_t)Addr(0x68D66E))(n);
            } else {
                if (removed >= 0 && n->entry.index == count) n->entry.index = removed;
                n->entry.object = first + n->entry.index * kEntry;
            }
            n = next;
        }
    }
}

static void Put(void* zone, const Fire& c) {
    static unsigned char object[0x200];  // its own vector (+0x48) stays empty: nothing to free
    memset(object, 0, sizeof(object));
    ((NewObject_t)Addr(0x58EAA0))(object);
    Field<int>(object, 0x00) = kFire;
    memcpy(object + 8, c.pos, sizeof(c.pos));
    Field<int>(object, 0x20) = c.turn;
    Field<float>(object, 0x24) = Field<float>(object, 0x28) = 2.4f;
    Field<float>(object, 0x2C) = 0.5f;
    ((PushObject_t)Addr(0x5A0E00))((char*)zone + 0x0C, object);
    Regrid(zone, -1);
    Cell* cells = Field<Cell*>(zone, 0xAC);
    if (!cells) return;
    int x = (int)(c.pos[0] >> 19) & 31, y = (int)(c.pos[1] >> 19) & 31;
    int index = (int)((Field<char*>(zone, 0x10) - Field<char*>(zone, 0x0C)) / kEntry) - 1;
    Entry entry = { Field<char*>(zone, 0x0C) + index * kEntry, Field<int>(zone, 0x60), Field<int>(zone, 0x64), index };
    ((PushEntry_t)Addr(0x5F4B50))(&cells[y * 32 + x], &entry);
}

static void TakeOut(void* zone, const Fire& c) {
    char* o = FindIn(zone, c);
    if (!o) return;
    char* last = Field<char*>(zone, 0x10) - kEntry;
    unsigned char swap[kEntry];  // trade places with the last one and drop it
    memcpy(swap, o, kEntry); memcpy(o, last, kEntry); memcpy(last, swap, kEntry);
    Field<char*>(zone, 0x10) = last;
    Regrid(zone, (int)((o - Field<char*>(zone, 0x0C)) / kEntry));
    Field<int>(Gc(), 0x800A84) = Field<int>(Gc(), 0x800A88) = -1;  // object looked at (zone x, y, index)
}

static bool Solid(int x, int y, int z) {
    unsigned char* b = ((GetBlock_t)Addr(0x42F7E0))(World(), x, y, z, nullptr);
    return b && (b[3] & 0x1F) != 0 && (b[3] & 0x1F) != 2;
}
static bool Water(int x, int y, int z) {
    unsigned char* b = ((GetBlock_t)Addr(0x42F7E0))(World(), x, y, z, nullptr);
    return b && (b[3] & 0x1F) == 2;
}

// Fairly flat ground three blocks in front of the player.
static const char* FindPlace(Fire& c) {
    void* player = Player();
    float yaw = Field<float>(Gc(), 0x1AC) * 3.14159265f / 180.0f;
    c.pos[0] = Field<int64_t>(player, kPos) + (int64_t)(sinf(yaw) * 3.0f * 65536.0f);
    c.pos[1] = Field<int64_t>(player, kPos + 8) - (int64_t)(cosf(yaw) * 3.0f * 65536.0f);
    int x = (int)(c.pos[0] >> 16), y = (int)(c.pos[1] >> 16), z = (int)(Field<int64_t>(player, kPos + 16) >> 16) + 2;
    if (!ZoneOf(c)) return "Este lugar ainda está carregando";
    int ground = z;
    while (ground > z - 9 && !Solid(x, y, ground)) { if (Water(x, y, ground)) return "Fogueira não acende na água"; --ground; }
    if (ground == z || ground == z - 9) return "Não há chão livre aí na frente";
    int uneven = 0;  // a gentle slope will do
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy) uneven += Solid(x + dx, y + dy, ground + 1) || !Solid(x + dx, y + dy, ground);
    if (uneven > 3) return "O chão precisa ser mais plano";
    c.pos[2] = (int64_t)(ground + 1) << 16;
    c.turn = (int)(GetTickCount() / 16) & 3;
    c.seed = Seed();
    return nullptr;
}

// ---------------------------------------------------------------- materials
static bool IsMaterial(const unsigned char* item, int subtype, int material) {
    return item[0] == 11 && item[1] == subtype && item[0x0D] == material;
}
static int Count(int subtype, int material) {
    int n = 0;
    EachStack([&](int* count, unsigned char* item) { if (IsMaterial(item, subtype, material)) n += *count; return true; });
    return n;
}
static void Spend(int subtype, int material, int n) {
    EachStack([&](int* count, unsigned char* item) {
        if (!IsMaterial(item, subtype, material)) return true;
        int take = *count < n ? *count : n;
        *count -= take;
        n -= take;
        if (*count <= 0) { *count = 0; item[0] = item[1] = 0; }
        return n > 0;
    });
}

// ---------------------------------------------------------------- the player's side
static int Nearest(double reach) {
    void* player = Player();
    int best = -1;
    for (int i = 0; i < (int)g_fires.size(); ++i) {
        auto& c = g_fires[i];
        if (c.seed != Seed()) continue;
        double x = (double)c.pos[0] / 65536.0 - Coord(player, 0), y = (double)c.pos[1] / 65536.0 - Coord(player, 1), z = (double)c.pos[2] / 65536.0 - Coord(player, 2);
        double d = sqrt(x * x + y * y + z * z);
        if (d < reach) { reach = d; best = i; }
    }
    return best;
}

static DWORD g_askUntil = 0;  // first press asks, the second builds
static bool Asking() { return g_askUntil && (int)(g_askUntil - GetTickCount()) > 0; }

void CampfireKey(bool held) {
    if (!Cfg().campfires || !InWorld() || Field<float>(Player(), kLife) <= 0) return;
    LoadFires();
    int here = Nearest(5.0);
    if (here >= 0 && !held) { Lock lock; OpenCampfireCooking(Gc()); return; }
    if (here < 0 && held) return;
    if (here < 0 && !Asking()) { g_askUntil = GetTickCount() + 6000; return; }
    g_askUntil = 0;
    if (here >= 0) {
        {
            Lock lock;
            void* zone = ZoneOf(g_fires[here]);
            if (zone) TakeOut(zone, g_fires[here]);
            unsigned char log[0x118] = {};
            log[0] = 11; log[1] = 1; log[0x0D] = 2; log[0x10] = 1;
            for (int i = 0; i < kLogsBack; ++i) GiveItem(log);
        }
        g_fires.erase(g_fires.begin() + here);
        SaveFires();
        Sound();
        OverlaySetStatus("Fogueira desmontada: 3 toras de volta");
        return;
    }
    if (Count(1, 2) < kLogs || Count(5, 21) < kFibres) { OverlaySetStatus("Faltam materiais para a fogueira"); return; }
    if ((int)g_fires.size() >= kMostFires) { OverlaySetStatus("Limite de fogueiras atingido"); return; }
    Fire c;
    const char* problem;
    {
        Lock lock;
        problem = FindPlace(c);
        if (!problem) {
            Put(ZoneOf(c), c);
            Spend(1, 2, kLogs);
            Spend(5, 21, kFibres);
        }
    }
    if (problem) { OverlaySetStatus(problem); return; }
    g_fires.push_back(c);
    SaveFires();
    Sound();
    OverlaySetStatus("Fogueira montada");
    Log("Fogueira em %.1f %.1f %.1f", (double)c.pos[0] / 65536.0, (double)c.pos[1] / 65536.0, (double)c.pos[2] / 65536.0);
}

bool CampfirePrompt(char* text, size_t size) {
    if (!Cfg().campfires || !InWorld()) return false;
    LoadFires();
    const char* key = Cfg().campfireKey.c_str();
    bool here = Nearest(5.0) >= 0;
    if (Asking() && !here) snprintf(text, size, "Montar fogueira aqui? Aperte %s de novo   Wood Log %d/%d   Plant Fiber %d/%d", key, Count(1, 2), kLogs, Count(5, 21), kFibres);
    else if (here) snprintf(text, size, "[%s] cozinhar   segure [%s]: desmontar", key, key);
    else return false;
    return true;
}

std::vector<City> Campfires() {
    std::vector<City> list;
    if (!Cfg().campfires || !Gc()) return list;
    LoadFires();
    for (auto& c : g_fires)
        if (c.seed == Seed()) { City p; p.name = "Fogueira"; p.x = (double)c.pos[0] / 65536.0; p.y = (double)c.pos[1] / 65536.0; p.radius = 0; list.push_back(p); }
    return list;
}

void CampfireUpdate() {
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 500 || !Cfg().campfires || !InWorld()) return;
    last = now;
    LoadFires();
    if (g_fires.empty()) return;
    Lock lock;
    for (auto& c : g_fires) {
        void* zone = c.seed == Seed() ? ZoneOf(c) : nullptr;
        if (zone && !FindIn(zone, c)) Put(zone, c);
    }
}

} // namespace cwe
