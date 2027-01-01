// Cube World Expanded - missions given by the cities, and the reputation in each one
//
// Every city has a board near its middle (a market stand, an object of the game: WorldObject in
// campfire.cpp). It offers four requests a day, always the same ones for that city and that day:
//   hunt       monsters in a place of the region
//   deliver    materials taken from the bag
//   dungeon    the challenge of dungeon.cpp in a given place
//   explore    go to a place
// The reward is given back at the board. Reputation makes rewards bigger and travelling there cheaper.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"
#include <algorithm>

namespace cwe {
using namespace game;

enum { kHunt, kDeliver, kDungeon, kExplore };
static const int kOffers = 4, kActive = 3;
struct Quest {
    int kind, cellX, cellY, day, slot;            // who asked, when, which of the offers
    int need, done, material, difficulty;         // material: index in kMaterials
    double x, y, radius;                          // where
    int coins, points;
    std::string place, city;
};
struct Reputation { int cellX, cellY, points; std::string city; };
struct BoardSpot { int seed, cellX, cellY; double x, y, z; };

static std::vector<Quest> g_active;
static std::vector<Reputation> g_known;
static std::vector<Quest> g_taken;                // of today, so they are not offered again
static std::vector<BoardSpot> g_boards;
static Place g_city = {};                         // the player is in it; type 0 = none
static BoardSpot g_board = {};                    // its board; z 0 = not placed yet
static std::vector<Quest> g_offers;
static int g_offerDay = -1, g_seed = 0;
static char g_name[17] = "";

struct Goods { int subtype, material; const char* name; int least, most, price; };
static const Goods kMaterials[] = { { 1, 2, "toras de madeira", 8, 20, 6 }, { 5, 21, "fibras vegetais", 8, 20, 6 }, { 0, 1, "pepitas de ferro", 6, 15, 9 },
                                       { 10, 2, "cubos de madeira", 5, 12, 10 }, { 10, 1, "cubos de ferro", 4, 10, 16 } };
static const int kSteps[] = { 0, 100, 250, 500, 1000 };
static const char* const kTitles[] = { "Desconhecido", "Conhecido", "Respeitado", "Honrado", "Herói" };

static int Standing(int points) { int l = 0; while (l < 4 && points >= kSteps[l + 1]) ++l; return l; }
static Reputation* Known(int cellX, int cellY) {
    for (auto& r : g_known) if (r.cellX == cellX && r.cellY == cellY) return &r;
    return nullptr;
}
static int PointsIn(int cellX, int cellY) { Reputation* r = Known(cellX, cellY); return r ? r->points : 0; }

// ---------------------------------------------------------------- files
static std::wstring FilePath() { return CweDir() + L"quests.txt"; }
static std::wstring BoardsPath() { return CweDir() + L"boards.txt"; }
static std::string Mine() { char t[64]; snprintf(t, sizeof(t), "%d:%.16s|", g_seed, g_name); return t; }

static void Save() {  // one line per thing: world:character|kind ...
    std::vector<std::string> others;
    char line[512];
    const std::string mine = Mine();
    if (FILE* f = _wfopen(FilePath().c_str(), L"r")) {
        while (fgets(line, sizeof(line), f)) if (strncmp(line, mine.c_str(), mine.size()) != 0) others.push_back(line);
        fclose(f);
    }
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& s : others) fputs(s.c_str(), f);
    for (auto& r : g_known) fprintf(f, "%sR %d %d %d %s\n", mine.c_str(), r.cellX, r.cellY, r.points, r.city.c_str());
    for (int pass = 0; pass < 2; ++pass)
        for (auto& q : pass ? g_taken : g_active)
            fprintf(f, "%s%c %d %d %d %d %d %d %d %d %d %.1f %.1f %.1f %d %d %s;%s\n", mine.c_str(), pass ? 'T' : 'Q', q.kind, q.cellX, q.cellY, q.day, q.slot,
                    q.need, q.done, q.material, q.difficulty, q.x, q.y, q.radius, q.coins, q.points, q.place.c_str(), q.city.c_str());
    fclose(f);
}
static void Load() {
    g_active.clear(); g_known.clear(); g_taken.clear(); g_offers.clear();
    g_offerDay = -1;
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    char line[512];
    const std::string mine = Mine();
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, mine.c_str(), mine.size()) != 0) continue;
        const char* p = line + mine.size();
        line[strcspn(line, "\r\n")] = 0;
        int used = 0;
        if (*p == 'R') {
            Reputation r;
            if (sscanf(p + 1, "%d %d %d %n", &r.cellX, &r.cellY, &r.points, &used) >= 3 && used) { r.city = p + 1 + used; g_known.push_back(r); }
        } else if (*p == 'Q' || *p == 'T') {
            Quest q;
            if (sscanf(p + 1, "%d %d %d %d %d %d %d %d %d %lf %lf %lf %d %d %n", &q.kind, &q.cellX, &q.cellY, &q.day, &q.slot, &q.need, &q.done, &q.material,
                       &q.difficulty, &q.x, &q.y, &q.radius, &q.coins, &q.points, &used) < 14 || !used) continue;
            if (q.kind < 0 || q.kind > 3 || q.material < 0 || q.material > 4) continue;
            std::string names = p + 1 + used;
            size_t cut = names.find(';');
            if (cut == std::string::npos) continue;
            q.place = names.substr(0, cut); q.city = names.substr(cut + 1);
            (*p == 'Q' ? g_active : g_taken).push_back(q);
        }
    }
    fclose(f);
}
static void LoadBoards() {
    g_boards.clear();
    FILE* f = _wfopen(BoardsPath().c_str(), L"r");
    if (!f) return;
    BoardSpot b;
    while (fscanf(f, "%d %d %d %lf %lf %lf", &b.seed, &b.cellX, &b.cellY, &b.x, &b.y, &b.z) == 6) g_boards.push_back(b);
    fclose(f);
}

// ---------------------------------------------------------------- the board in the city
typedef char*(__thiscall * GetColumn_t)(void* world, int x, int y, void* zone);
static bool Top(int x, int y, int* z) {  // open ground: height of the first free block
    char* c = ((GetColumn_t)Addr(0x4347A0))(World(), x, y, nullptr);
    if (!c || Field<int>(c, 0x1C) <= 0) return false;
    const unsigned char* blocks = Field<unsigned char*>(c, 0x18);
    int i = Field<int>(c, 0x1C) - 1;
    while (i > 0 && !(blocks[i * 4 + 3] & 0x1F)) --i;
    int kind = blocks[i * 4 + 3] & 0x1F;
    if (!kind || kind == 2 || kind == 7 || kind == 8) return false;  // water, trunk, leaves (11 is the pavement)
    for (int k = 1; k <= 12 && k <= i; ++k) if (!(blocks[(i - k) * 4 + 3] & 0x1F)) return false;  // hollow: a roof, a bridge
    *z = Field<int>(c, 0x10) + i + 1;
    return true;
}
static bool FindSpot(BoardSpot* b) {  // flat and close to the middle
    double best = 1e9;
    for (int r = 6; r <= 120; r += 3)
        for (int a = 0; a < 16; ++a) {
            int x = (int)(g_city.x + cos(a * 0.3927) * r), y = (int)(g_city.y + sin(a * 0.3927) * r), z, other;
            if (!Top(x, y, &z)) continue;
            bool flat = true;
            for (int i = -3; i <= 3 && flat; ++i) for (int j = -3; j <= 3 && flat; ++j) flat = Top(x + i, y + j, &other) && abs(other - z) <= (abs(i) < 3 && abs(j) < 3 ? 0 : 1);
            double score = r;
            if (flat && score < best) { best = score; b->x = x + 0.5; b->y = y + 0.5; b->z = z; }
        }
    return best < 1e9;
}
static void BoardTick() {
    if (g_board.cellX != g_city.cellX || g_board.cellY != g_city.cellY || g_board.seed != g_seed) {
        g_board = { g_seed, g_city.cellX, g_city.cellY, 0, 0, 0 };
        for (auto& b : g_boards) if (b.seed == g_seed && b.cellX == g_city.cellX && b.cellY == g_city.cellY) g_board = b;
    }
    if (g_board.z == 0) {
        if (Distance2(g_city.x, g_city.y) > 200) return;  // the middle must be loaded
        int z;
        for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) if (!((GetColumn_t)Addr(0x4347A0))(World(), (int)g_city.x + i * 64, (int)g_city.y + j * 64, nullptr)) return;
        (void)z;
        if (!FindSpot(&g_board)) { g_board.x = g_city.x; g_board.y = g_city.y; g_board.z = -1; }  // no room: the middle itself, without an object
        g_boards.push_back(g_board);
        if (FILE* f = _wfopen(BoardsPath().c_str(), L"a")) { fprintf(f, "%d %d %d %.1f %.1f %.1f\n", g_board.seed, g_board.cellX, g_board.cellY, g_board.x, g_board.y, g_board.z); fclose(f); }
        Log("Missoes: banca de %s em %.0f %.0f %.0f", g_city.name.c_str(), g_board.x, g_board.y, g_board.z);
    }
    if (g_board.z > 0) {
        static const float size[3] = { 4, 3, 5 };
        int64_t pos[3] = { (int64_t)(g_board.x * 65536), (int64_t)(g_board.y * 65536), (int64_t)(g_board.z * 65536) };
        WorldObject(kBoardObject, size, pos, 0);
    }
}
static bool AtBoard() { return g_city.type && g_board.z != 0 && Distance2(g_board.x, g_board.y) < (g_board.z > 0 ? 7 : 20); }

// ---------------------------------------------------------------- offers
static unsigned g_roll;
static int Roll(int n) { g_roll ^= g_roll << 13; g_roll ^= g_roll >> 17; g_roll ^= g_roll << 5; return (int)(g_roll % (unsigned)n); }

static void MakeOffers() {
    g_offers.clear();
    g_offerDay = Today();
    g_roll = (unsigned)(g_seed * 7919 + g_city.cellX * 104729 + g_city.cellY * 1299709 + g_offerDay * 15485863) | 1;
    for (int i = 0; i < 8; ++i) Roll(2);
    std::vector<Place> dungeons, lands;
    for (auto& p : PlacesAround(g_city.x, g_city.y, 2)) {
        if (p.type == 5 || p.type == 11 || p.type == 12 || p.type == 14) { if (!DungeonBeaten(p.x, p.y)) dungeons.push_back(p); }
        else if (p.type != 1) lands.push_back(p);
    }
    const int level = Field<int>(Player(), kLevel), standing = Standing(PointsIn(g_city.cellX, g_city.cellY));
    const int unit = 8 + 3 * level;
    for (int slot = 0; slot < kOffers; ++slot) {
        Quest q = {};
        q.kind = slot == 0 ? kHunt : slot == 1 ? kDeliver : slot == 2 ? kDungeon : Roll(2) ? kExplore : kHunt;
        q.cellX = g_city.cellX; q.cellY = g_city.cellY; q.city = g_city.name;
        q.day = g_offerDay; q.slot = slot;
        std::vector<Place>& from = q.kind == kDungeon ? dungeons : lands;
        if (q.kind != kDeliver) {
            if (from.empty()) { q.kind = kDeliver; }
            else {
                const Place& p = from[(size_t)Roll((int)from.size())];
                q.x = p.x; q.y = p.y; q.radius = p.radius; q.place = p.name;
            }
        }
        if (q.kind == kHunt) { q.need = 6 + 2 * Roll(4); q.coins = q.need * unit; q.points = 30; }
        else if (q.kind == kDeliver) {
            q.material = Roll(5);
            const Goods& m = kMaterials[q.material];
            q.need = m.least + Roll(m.most - m.least + 1);
            q.coins = q.need * m.price * (10 + level) / 10;
            q.points = 25;
        } else if (q.kind == kDungeon) {
            q.need = 1;
            q.difficulty = std::min(standing, Roll(standing + 1) + (standing > 2 ? 1 : 0));
            q.coins = unit * (15 + 10 * q.difficulty);
            q.points = 60 + 20 * q.difficulty;
        } else { q.need = 1; q.coins = unit * 6; q.points = 25; }
        q.coins = q.coins * (10 + standing) / 10;
        bool taken = false;
        for (auto& t : g_taken) taken |= t.cellX == q.cellX && t.cellY == q.cellY && t.day == q.day && t.slot == slot;
        if (!taken) g_offers.push_back(q);
    }
}

static std::string Text(const Quest& q) {
    char t[200];
    if (q.kind == kHunt) snprintf(t, sizeof(t), "Derrote %d monstros: %s", q.need, q.place.c_str());
    else if (q.kind == kDeliver) snprintf(t, sizeof(t), "Entregue %d %s", q.need, kMaterials[q.material].name);
    else if (q.kind == kDungeon) snprintf(t, sizeof(t), "Derrote o chefe: %s", q.place.c_str());
    else snprintf(t, sizeof(t), "Explore: %s", q.place.c_str());
    return t;
}
static int Carried(const Quest& q) {
    int n = 0;
    const Goods& m = kMaterials[q.material];
    EachStack([&](int* count, unsigned char* item) { if (item[0] == 11 && item[1] == m.subtype && item[0x0D] == m.material) n += *count; return true; });
    return n;
}
static int Done(const Quest& q) { return q.kind == kDeliver ? std::min(Carried(q), q.need) : q.done; }

// ---------------------------------------------------------------- what happens in the world
static void Advance(Quest& q) {
    if (q.done >= q.need) return;
    if (++q.done >= q.need) {
        char text[220];
        snprintf(text, sizeof(text), "Missão cumprida: %s. Volte à banca da %s", Text(q).c_str(), q.city.c_str());
        OverlaySetStatus(text);
    } else if (!Cfg().missionTracker) {
        char text[220];
        snprintf(text, sizeof(text), "%s (%d/%d)", Text(q).c_str(), q.done, q.need);
        OverlaySetStatus(text);
    }
    Save();
}
void QuestKill(void* victim) {
    for (auto& q : g_active)
        if (q.kind == kHunt && hypot(Coord(victim, 0) - q.x, Coord(victim, 1) - q.y) < q.radius + 80) Advance(q);
}
void QuestDungeon(const Place& p) {
    for (auto& q : g_active) if (q.kind == kDungeon && fabs(p.x - q.x) < 1 && fabs(p.y - q.y) < 1) Advance(q);
}
void QuestTick(void* player) {  // once per second, world locked
    if (g_seed != Seed() || strncmp(g_name, &Field<char>(player, 0x1168), 16) != 0) {
        g_seed = Seed();
        memcpy(g_name, &Field<char>(player, 0x1168), 16);
        Load();
        LoadBoards();
        g_board = BoardSpot();
    }
    for (auto& q : g_active) if (q.kind == kExplore && Distance2(q.x, q.y) < std::max(q.radius * 0.6, 60.0)) Advance(q);
    Place city = {};
    for (auto& p : PlacesAround(Coord(player, 0), Coord(player, 1), 1)) if (p.type == 1 && Distance2(p.x, p.y) < p.radius) city = p;
    g_city = city;
    if (g_city.type) BoardTick();
}

// ---------------------------------------------------------------- at the board
static void Claim(size_t index) {
    Quest q = g_active[index];
    {
        Lock lock;
        if (q.kind == kDeliver) {
            if (Carried(q) < q.need) return;
            const Goods& m = kMaterials[q.material];
            int left = q.need;
            EachStack([&](int* count, unsigned char* item) {
                if (item[0] != 11 || item[1] != m.subtype || item[0x0D] != m.material) return true;
                int take = std::min(*count, left);
                *count -= take; left -= take;
                if (*count <= 0) { *count = 0; item[0] = item[1] = 0; }
                return left > 0;
            });
        }
        Field<int>(Player(), kCoins) += q.coins;
        Reputation* r = Known(q.cellX, q.cellY);
        if (!r) { g_known.push_back({ q.cellX, q.cellY, 0, q.city }); r = &g_known.back(); }
        int before = Standing(r->points);
        r->points += q.points;
        int now = Standing(r->points);
        char text[200];
        if (now > before) {
            EventsReward(Field<int>(Player(), kLevel), now);
            snprintf(text, sizeof(text), "Você agora é %s na %s! +%d moedas e um item de presente", kTitles[now], q.city.c_str(), q.coins);
        } else snprintf(text, sizeof(text), "+%d moedas e +%d de reputação na %s", q.coins, q.points, q.city.c_str());
        OverlaySetStatus(text);
    }
    g_active.erase(g_active.begin() + (int)index);
    Save();
    Sound();
}

static void BoardDialog() {
    if (!AtBoard()) { CloseMenu(); return; }
    if (g_offerDay != Today() || g_offers.empty() || g_offers[0].cellX != g_city.cellX || g_offers[0].cellY != g_city.cellY) MakeOffers();
    char text[200];
    int points = PointsIn(g_city.cellX, g_city.cellY), standing = Standing(points);
    ui::Text(ui::kCyan, "Banca de missões: %s", g_city.name.c_str());
    if (standing < 4) ui::Text(ui::kGrey, "Reputação: %s (%d de %d para %s)", kTitles[standing], points, kSteps[standing + 1], kTitles[standing + 1]);
    else ui::Text(ui::kGrey, "Reputação: %s (%d)", kTitles[standing], points);
    int claim = -1, accept = -1;
    bool any = false;
    for (size_t i = 0; i < g_active.size(); ++i) {
        const Quest& q = g_active[i];
        if (q.cellX != g_city.cellX || q.cellY != g_city.cellY) continue;
        if (!any) ui::Heading("Suas missões daqui");
        any = true;
        int done = Done(q);
        ui::Text(done >= q.need ? ui::kGreen : ui::kWhite, "%s (%d/%d)", Text(q).c_str(), done, q.need);
        if (done >= q.need) {
            ImGui::PushID((int)i);
            snprintf(text, sizeof(text), q.kind == kDeliver ? "Entregar (%d moedas)" : "Receber (%d moedas)", q.coins);
            if (ui::Button(text)) claim = (int)i;
            ImGui::PopID();
        }
    }
    ui::Heading("Pedidos de hoje");
    if (g_offers.empty()) ui::Text(ui::kGrey, "Você já aceitou todos. Volte amanhã.");
    for (size_t i = 0; i < g_offers.size(); ++i) {
        const Quest& q = g_offers[i];
        ui::Text(ui::kWhite, "%s", Text(q).c_str());
        ui::Text(ui::kGrey, "%d moedas, +%d de reputação", q.coins, q.points);
        ImGui::PushID(100 + (int)i);
        ImGui::BeginDisabled((int)g_active.size() >= kActive);
        if (ui::Button("Aceitar")) accept = (int)i;
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ui::Heading("Contratos");
    std::string offer;
    int done, need, coins;
    if (ContractActive(&offer, &done, &need, &coins)) ui::Text(ui::kGrey, "Em andamento: %s (%d/%d)", offer.c_str(), done, need);
    else {
        if (!ContractOffer(0, &offer, &coins)) ContractsRefresh();
        for (int i = 0; i < 3; ++i) {
            if (!ContractOffer(i, &offer, &coins)) continue;
            ImGui::PushID(200 + i);
            if (ui::Button("Aceitar")) ContractAccept(i);
            ImGui::PopID();
            ImGui::SameLine();
            ui::Text(ui::kWhite, "%s (%d moedas e um item)", offer.c_str(), coins);
        }
        if (ui::Button("Outras ofertas")) ContractsRefresh();
    }
    snprintf(text, sizeof(text), "Até %d missões ao mesmo tempo. Cada nível de reputação dá um item, aumenta os prêmios em 10%% e deixa a viagem para cá 25%% mais barata.", kActive);
    ui::Note(text);
    if (claim >= 0) Claim((size_t)claim);
    if (accept >= 0) {
        Quest q = g_offers[(size_t)accept];
        for (size_t i = 0; i < g_taken.size();) if (g_taken[i].day < Today()) g_taken.erase(g_taken.begin() + (int)i); else ++i;
        g_active.push_back(q);
        g_taken.push_back(q);
        g_offers.erase(g_offers.begin() + accept);
        Save();
        Sound();
    }
}
void OpenBoard() { if (AtBoard()) OpenDialog(BoardDialog); }

// ---------------------------------------------------------------- shown elsewhere
int QuestCount() { return (int)g_active.size(); }
bool QuestLine(int i, char* text, size_t size, bool* ready) {
    if (i < 0 || i >= (int)g_active.size()) return false;
    const Quest& q = g_active[(size_t)i];
    int done = Done(q);
    *ready = done >= q.need;
    if (*ready) snprintf(text, size, "Volte à %s: %s", q.city.c_str(), Text(q).c_str());
    else if (q.kind == kDeliver) snprintf(text, size, "%s (%d/%d)", Text(q).c_str(), done, q.need);
    else if (q.kind == kHunt) snprintf(text, size, "%s (%d/%d), a %d m", Text(q).c_str(), done, q.need, (int)(Distance2(q.x, q.y) * 0.5));
    else snprintf(text, size, "%s, a %d m", Text(q).c_str(), (int)(Distance2(q.x, q.y) * 0.5));
    return true;
}
bool QuestPlace(int i, double* x, double* y, bool cities) {
    if (i < 0 || i >= (int)g_active.size()) return false;
    const Quest& q = g_active[(size_t)i];
    if (Done(q) >= q.need || q.kind == kDeliver) { *x = (q.cellX + 0.5) * 2048; *y = (q.cellY + 0.5) * 2048; return cities && Done(q) >= q.need; }
    *x = q.x; *y = q.y;
    return true;
}
bool QuestBoard(double* x, double* y, double* z) {
    if (!g_city.type || g_board.z == 0) return false;
    *x = g_board.x; *y = g_board.y;
    if (z) *z = g_board.z > 0 ? g_board.z : Coord(Player(), 2);
    return true;
}
bool QuestAtBoard() { return AtBoard(); }
float QuestTravelDiscount(double x, double y) {  // reputation in the city at that point
    for (auto& r : g_known) if ((int)(x / 2048) == r.cellX && (int)(y / 2048) == r.cellY) return 1.0f - 0.25f * Standing(r.points);
    return 1.0f;
}
static void JournalDialog() {
    if (!InWorld()) { CloseMenu(); return; }
    int drop = -1, done, need, coins;
    char text[256];
    bool ready;
    std::string contract;
    ui::Text(ui::kCyan, "Missões");
    ui::Heading("Das cidades");
    if (g_active.empty()) ui::Text(ui::kGrey, "Nenhuma missão ativa. Toda cidade tem uma banca com letreiro amarelo.");
    for (int i = 0; QuestLine(i, text, sizeof(text), &ready); ++i) {
        ui::Text(ready ? ui::kGreen : ui::kWhite, "%s", text);
        ui::Text(ui::kGrey, "%s, %d moedas", g_active[(size_t)i].city.c_str(), g_active[(size_t)i].coins);
        ImGui::PushID(300 + i);
        if (ui::Button("Desistir")) drop = i;
        ImGui::PopID();
    }
    ui::Heading("Contrato");
    if (ContractActive(&contract, &done, &need, &coins)) {
        ui::Text(ui::kWhite, "%s (%d/%d)", contract.c_str(), done, need);
        ui::Text(ui::kGrey, "%d moedas e um item, pagos na hora", coins);
        ImGui::PushID("contract");
        if (ui::Button("Desistir")) ContractDrop();
        ImGui::PopID();
    } else ui::Text(ui::kGrey, "Nenhum. As ofertas ficam na banca das cidades.");
    ui::Heading("Progresso");
    ui::Text(ui::kWhite, "Masmorras vencidas: %d", DungeonRecord());
    for (auto& r : g_known) ui::Text(ui::kGrey, "%s: %s (%d)", r.city.c_str(), kTitles[Standing(r.points)], r.points);
    if (ui::Toggle("Mostrar na tela enquanto joga", &Cfg().missionTracker)) ConfigSave();
    if (drop >= 0) { g_active.erase(g_active.begin() + drop); Save(); }
}
void OpenJournal() { OpenDialog(JournalDialog); }
void QuestReset() { g_city = Place(); g_board = BoardSpot(); g_name[0] = 0; }

} // namespace cwe
