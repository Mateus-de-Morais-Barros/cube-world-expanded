// Cube World Expanded - things built by the player: campfire, bed, stations
//
// The crafting window has a panel of ours at its right with what can be built. After choosing,
// the real object goes ahead of the player (wheel turns it) until a click fixes it.
//
// Objects of the world (stations, chests, furniture...) are 0x188 byte entries of a vector in the
// zone that holds them (zone+0x0C); a campfire is type 0x41, a bed 0x13. The game itself handles
// using them ([R] over the object). World generation makes one at
// 0x5AD3CB: constructor 0x58EAA0, type, position (+8, int64 x y z), quarter turns (+0x20), size
// (+0x24) and 0x5A0E00 to append it. We do the same. Zones are generated again each time they
// are loaded, so ours are listed in cwe\campfires.txt (by world seed) and put back.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"

namespace cwe {
using namespace game;

static const int kEntry = 0x188, kMost = 200;
// Materials: items of type 11 by subtype and material.
struct Material { const char* name; int subtype, material; };
static const Material kMaterials[] = { { "Wood Log", 1, 2 }, { "Plant Fiber", 5, 21 }, { "Iron Nugget", 0, 1 } };
struct Kind { int type; const char *name, *text; float size[3]; int cost[3]; bool station; };  // sizes: the ones of the cities
static const Kind kKinds[] = {
    { 0x41, "Fogueira", "Para cozinhar. Aparece no mapa e dá para viajar até ela.", { 2.4f, 2.4f, 0.5f }, { 5, 2, 0 }, true },
    { 0x13, "Cama", "Dormir recupera a vida e deixa esperar até a hora que você quiser. Dá para viajar até ela pelo mapa.", { 2, 3, 1 }, { 8, 10, 0 }, false },
    { 0x4C, "Bancada", "Fabrica itens de madeira e outros.", { 1.8f, 1.8f, 1.2f }, { 10, 0, 2 }, true },
    { 0x47, "Fornalha", "Derrete minérios.", { 3, 3, 6 }, { 5, 0, 12 }, true },
    { 0x48, "Bigorna", "Forja armas e armaduras de metal.", { 1, 1, 1 }, { 0, 0, 15 }, true },
    { 0x4B, "Serra", "Transforma toras em cubos de madeira.", { 1.5f, 1.5f, 1 }, { 8, 0, 6 }, true },
    { 0x49, "Roca", "Transforma fibras em fios.", { 1.5f, 1.5f, 1 }, { 8, 6, 0 }, true },
    { 0x4A, "Tear", "Tece armaduras de tecido.", { 1.5f, 1.5f, 3 }, { 10, 8, 0 }, true },
    { kMirrorObject, "Espelho", "Muda a raça, o rosto e o cabelo do personagem.", { 1.6f, 0.4f, 3 }, { 8, 0, 6 }, false },
    { 0x4D, "Bancada de armas", "Personaliza armas com cubos.", { 1.8f, 1.8f, 1.2f }, { 12, 0, 8 }, false },
};
static const int kKindCount = sizeof(kKinds) / sizeof(kKinds[0]);
static const Kind& KindOf(int type) {
    for (auto& k : kKinds) if (k.type == type) return k;
    return kKinds[0];
}
struct Fire { int seed; int64_t pos[3]; int turn, type; };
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
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        c.type = 0x41;  // files of the first version had only campfires and no type
        if (sscanf(line, "%d %lf %lf %lf %d %d", &c.seed, &x, &y, &z, &c.turn, &c.type) < 5) continue;
        c.pos[0] = (int64_t)(x * 65536.0); c.pos[1] = (int64_t)(y * 65536.0); c.pos[2] = (int64_t)(z * 65536.0);
        g_fires.push_back(c);
    }
    fclose(f);
}
static void SaveFires() {
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& c : g_fires)
        fprintf(f, "%d %.4f %.4f %.4f %d %d\n", c.seed, (double)c.pos[0] / 65536.0, (double)c.pos[1] / 65536.0, (double)c.pos[2] / 65536.0, c.turn, c.type);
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
        if (*(int*)o == c.type && memcmp(o + 8, c.pos, 16) == 0) return o;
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

static void Put(void* zone, const Fire& c, const float* size = nullptr) {
    static unsigned char object[0x200];  // its own vector (+0x48) stays empty: nothing to free
    memset(object, 0, sizeof(object));
    ((NewObject_t)Addr(0x58EAA0))(object);
    Field<int>(object, 0x00) = c.type;
    memcpy(object + 8, c.pos, sizeof(c.pos));
    Field<int>(object, 0x20) = c.turn;
    memcpy(object + 0x24, size ? size : KindOf(c.type).size, 12);
    ((PushObject_t)Addr(0x5A0E00))((char*)zone + 0x0C, object);
    Regrid(zone, -1);
    Cell* cells = Field<Cell*>(zone, 0xAC);
    if (!cells) return;
    int x = (int)(c.pos[0] >> 19) & 31, y = (int)(c.pos[1] >> 19) & 31;
    int index = (int)((Field<char*>(zone, 0x10) - Field<char*>(zone, 0x0C)) / kEntry) - 1;
    Entry entry = { Field<char*>(zone, 0x0C) + index * kEntry, Field<int>(zone, 0x60), Field<int>(zone, 0x64), index };
    ((PushEntry_t)Addr(0x5F4B50))(&cells[y * 32 + x], &entry);
}

// For quests.cpp. World locked. False while the zone is not loaded.
bool WorldObject(int type, const float* size, const int64_t* pos, int turn) {
    Fire c = {};
    c.type = type; c.turn = turn;
    memcpy(c.pos, pos, sizeof(c.pos));
    void* zone = ZoneOf(c);
    if (!zone) return false;
    if (!FindIn(zone, c)) Put(zone, c, size);
    return true;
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

// Fairly flat ground ahead of the player, with room for the whole thing.
static const char* FindPlace(Fire& c) {
    void* player = Player();
    const Kind& k = KindOf(c.type);
    float hx = k.size[c.turn & 1] * 0.5f, hy = k.size[1 - (c.turn & 1)] * 0.5f, ahead = 2.0f + (hx > hy ? hx : hy);
    float yaw = Field<float>(Gc(), 0x1AC) * 3.14159265f / 180.0f;
    // Whole half blocks, so it does not tremble with the camera.
    double px = floor((Coord(player, 0) + sinf(yaw) * ahead) * 2 + 0.5) * 0.5, py = floor((Coord(player, 1) - cosf(yaw) * ahead) * 2 + 0.5) * 0.5;
    c.pos[0] = (int64_t)(px * 65536.0);
    c.pos[1] = (int64_t)(py * 65536.0);
    int x = (int)floor(px), y = (int)floor(py), z = (int)(Field<int64_t>(player, kPos + 16) >> 16) + 2;
    c.seed = Seed();
    if (!ZoneOf(c)) return "Este lugar ainda está carregando";
    int ground = z;
    while (ground > z - 9 && !Solid(x, y, ground)) { if (Water(x, y, ground)) return "Não dá para construir na água"; --ground; }
    if (ground == z || ground == z - 9) return "Não há chão livre aí na frente";
    int uneven = 0, cells = 0;  // a gentle slope will do
    for (int i = (int)floor(px - hx); i <= (int)floor(px + hx); ++i)
        for (int j = (int)floor(py - hy); j <= (int)floor(py + hy); ++j, ++cells) uneven += Solid(i, j, ground + 1) || !Solid(i, j, ground);
    if (uneven * 5 > cells * 2) return "O chão precisa ser mais plano";
    c.pos[2] = (int64_t)(ground + 1) << 16;
    for (auto& o : g_fires) {
        if (o.seed != c.seed) continue;
        const Kind& other = KindOf(o.type);
        double dx = fabs((double)(o.pos[0] - c.pos[0]) / 65536.0), dy = fabs((double)(o.pos[1] - c.pos[1]) / 65536.0), dz = fabs((double)(o.pos[2] - c.pos[2]) / 65536.0);
        if (dz < 3 && dx < hx + other.size[o.turn & 1] * 0.5 && dy < hy + other.size[1 - (o.turn & 1)] * 0.5) return "Já existe uma construção aí";
    }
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

static bool Affordable(const Kind& k) {
    for (int m = 0; m < 3; ++m) if (Count(kMaterials[m].subtype, kMaterials[m].material) < k.cost[m]) return false;
    return true;
}

// Placing: the object itself, not saved yet, is the preview.
static bool g_placing = false, g_shown = false, g_armed = false;
static Fire g_ghost;
static const char* g_problem = nullptr;

static void HideGhost() {  // world locked
    if (!g_shown) return;
    g_shown = false;
    void* zone = ZoneOf(g_ghost);
    if (zone) TakeOut(zone, g_ghost);
}

bool BuildPlacing() { return g_placing; }
void BuildTurn(int way) { if (g_placing) { Lock lock; HideGhost(); g_ghost.turn = (g_ghost.turn + way) & 3; } }
void BuildCancel() {
    if (!g_placing) return;
    g_placing = false;
    if (World()) { Lock lock; HideGhost(); }
}

static void BuildStart(int type) {
    BuildCancel();
    g_ghost = Fire();
    g_ghost.type = type;
    g_placing = true;
    g_armed = false;  // the click on the button must end first
    CloseCrafting(Gc());
}

static void BuildConfirm() {
    const Kind& k = KindOf(g_ghost.type);
    if (!g_shown) { OverlaySetStatus(g_problem ? g_problem : "Não dá para construir aí"); return; }
    {
        Lock lock;
        if (!Affordable(k)) { HideGhost(); g_placing = false; OverlaySetStatus("Faltam materiais"); return; }
        for (int m = 0; m < 3; ++m) if (k.cost[m]) Spend(kMaterials[m].subtype, kMaterials[m].material, k.cost[m]);
    }
    g_shown = g_placing = false;  // it stays where it is
    g_fires.push_back(g_ghost);
    SaveFires();
    Sound();
    char text[96];
    snprintf(text, sizeof(text), "%s: construção pronta", k.name);
    OverlaySetStatus(text);
    Log("Construcao %02X em %.1f %.1f %.1f", k.type, (double)g_ghost.pos[0] / 65536.0, (double)g_ghost.pos[1] / 65536.0, (double)g_ghost.pos[2] / 65536.0);
}

static void TakeApart(int index) {
    Fire c = g_fires[index];
    const Kind& k = KindOf(c.type);
    {
        Lock lock;
        void* zone = ZoneOf(c);
        if (zone) TakeOut(zone, c);
        for (int m = 0; m < 3; ++m) {
            unsigned char item[0x118] = {};
            item[0] = 11; item[1] = (unsigned char)kMaterials[m].subtype; item[0x0D] = (unsigned char)kMaterials[m].material; item[0x10] = 1;
            for (int i = 0; i < (k.cost[m] + 1) / 2; ++i) GiveItem(item);
        }
    }
    g_fires.erase(g_fires.begin() + index);
    SaveFires();
    Sound();
    char text[96];
    snprintf(text, sizeof(text), "%s: desmontada, metade dos materiais de volta", k.name);
    OverlaySetStatus(text);
}

void BuildUpdate(bool focused) {
    if (!g_placing) return;
    if (!InWorld() || Field<float>(Player(), kLife) <= 0 || MenuOpen() || StrategyOn()) { BuildCancel(); return; }
    static bool left = false, right = false;
    bool l = focused && (GetAsyncKeyState(VK_LBUTTON) & 0x8000), r = focused && (GetAsyncKeyState(VK_RBUTTON) & 0x8000);
    if (!g_armed) { g_armed = !l && !r; left = l; right = r; return; }
    static DWORD last = 0;
    if (GetTickCount() - last > 80) {
        last = GetTickCount();
        Lock lock;
        Fire next = g_ghost;
        g_problem = FindPlace(next);
        if (g_problem) HideGhost();
        else if (!g_shown || memcmp(next.pos, g_ghost.pos, sizeof(next.pos)) != 0) {
            HideGhost();
            g_ghost = next;
            Put(ZoneOf(g_ghost), g_ghost);
            g_shown = true;
        }
    }
    if (l && !left) BuildConfirm();
    else if (r && !right) BuildCancel();
    left = l; right = r;
}

bool CampfirePrompt(char* text, size_t size) {
    if (!g_placing) return false;
    if (g_problem) snprintf(text, size, "%s: %s   Botão direito: cancelar", KindOf(g_ghost.type).name, g_problem);
    else snprintf(text, size, "%s   Clique: construir   Roda do mouse: girar   Botão direito: cancelar", KindOf(g_ghost.type).name);
    return true;
}

// The panel at the right of the crafting window.
void BuildDraw() {
    if (!Cfg().campfires || !InWorld()) return;
    LoadFires();
    static int chosen = 0;
    ImGuiIO& io = ImGui::GetIO();
    float w = 350;  // as wide as the game's window, at any resolution
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.7917f, io.DisplaySize.y * 0.236f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    if (ui::Begin("###cwebuild", ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
        ui::Text(ui::kCyan, "Construções");
        float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        for (int i = 0; i < kKindCount; ++i) {
            if (i & 1) ImGui::SameLine();
            if (ui::Button(kKinds[i].name, ImVec2(i == kKindCount - 1 && !(i & 1) ? ImGui::GetContentRegionAvail().x : half, 0), i == chosen)) chosen = i;
        }
        const Kind& k = kKinds[chosen];
        ui::Heading(k.name);
        ImGui::TextWrapped("%s", k.text);
        for (int m = 0; m < 3; ++m) {
            if (!k.cost[m]) continue;
            int have = Count(kMaterials[m].subtype, kMaterials[m].material);
            ui::Text(have >= k.cost[m] ? ui::kGreen : ui::kRed, "%s %d/%d", kMaterials[m].name, have, k.cost[m]);
        }
        int start = -1, apart = -1;
        bool use = false;
        if ((int)g_fires.size() >= kMost) ui::Text(ui::kRed, "Limite de construções atingido");
        else if (!Affordable(k)) ui::Text(ui::kGrey, "Faltam materiais");
        else if (ui::Button("Construir")) start = k.type;
        int here = Nearest(6.0);
        if (here >= 0) {
            const Kind& built = KindOf(g_fires[here].type);
            ui::Heading("Perto de você");
            ui::Text(ui::kGrey, "%s", built.name);
            if (built.station) { use = ui::Button("Usar"); ImGui::SameLine(); }
            if (ui::Button("Desmontar")) apart = here;
        }
        if (use) { Lock lock; StationRecipes(Gc(), KindOf(g_fires[here].type).type); }
        if (apart >= 0) TakeApart(apart);
        if (start >= 0) BuildStart(start);
    }
    ui::End();
}

std::vector<City> Campfires() {
    std::vector<City> list;
    if (!Cfg().campfires || !Gc()) return list;
    LoadFires();
    for (auto& c : g_fires)
        if (c.seed == Seed() && (c.type == 0x41 || c.type == 0x13)) { City p; p.name = KindOf(c.type).name; p.x = (double)c.pos[0] / 65536.0; p.y = (double)c.pos[1] / 65536.0; p.radius = 0; list.push_back(p); }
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
