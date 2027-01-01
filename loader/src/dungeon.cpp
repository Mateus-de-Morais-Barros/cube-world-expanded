// Cube World Expanded - dungeons: each one can be beaten once, and its boss gives one of three prizes
//
// Ruins, catacombs, palaces, great trees and rocks (places of type 5, 11, 12 and 14) come with
// monsters all at the level of the place, which can be 3 or 300, and a boss twice as big. Walking
// in is enough to begin: a place below the player's level is brought up to it (plus 0 to 3), one
// above stays as it is, and the monsters killed there lately come back (spawns.h). Dying or leaving
// only interrupts: the boss heals and the hired ones who fell return. A place already beaten is
// left alone.
#include "spawns.h"
#include "gameui.h"
#include "imgui.h"
#include <algorithm>
#include <map>

namespace cwe {
using namespace game;

static const char* const kRarity[][2] = { { "comum", "comuns" }, { "verde", "verdes" }, { "azul", "azuis" }, { "roxo", "roxos" }, { "amarelo", "amarelos" } };
static const ImU32 kRarityColor[] = { ui::kWhite, IM_COL32(90, 230, 90, 255), IM_COL32(90, 150, 255, 255), IM_COL32(190, 90, 255, 255), IM_COL32(255, 220, 60, 255) };

struct Run { bool on, out; Place place; int level, kills; int64_t boss; int bossSpecies; double bossX, bossY; DWORD start, away; };
static Run g_run = {};
static Place g_here = {};                     // type 0 = not in a dungeon
static bool g_hereDone = false;
static std::map<int64_t, void*> g_changed;    // monsters already adjusted, and the object they were
static unsigned char g_prize[3][0x118];
static bool g_prizeWaiting = false;
static DWORD g_prizeOpen = 0, g_prizeShown = 0;  // when the window opens by itself; when it did
static int g_wins = 0;
static char g_name[17] = "";
struct Beaten { int seed; double x, y; };
static std::vector<Beaten> g_beaten;          // by this character

static bool IsDungeon(int type) { return type == 5 || type == 11 || type == 12 || type == 14; }
static double Reach(const Place& p) { return p.radius + 25; }
bool DungeonBeaten(double x, double y) {
    for (auto& b : g_beaten) if (b.seed == Seed() && fabs(b.x - x) < 2 && fabs(b.y - y) < 2) return true;
    return false;
}

static std::wstring FilePath() { return CweDir() + L"dungeons-beaten.txt"; }  // character|seed x y
static std::wstring PrizePath() {  // one file for each character, by a number made from the name
    unsigned h = 2166136261u;
    for (const char* p = g_name; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    wchar_t name[40];
    wsprintfW(name, L"dungeon-prize-%08x.dat", h);
    return CweDir() + name;
}
static void Load() {
    g_wins = 0;
    g_beaten.clear();
    char line[128];
    const std::string mine = std::string(g_name) + "|";
    if (FILE* f = _wfopen(FilePath().c_str(), L"r")) {
        while (fgets(line, sizeof(line), f)) {
            Beaten b;
            if (strncmp(line, mine.c_str(), mine.size()) == 0 && sscanf(line + mine.size(), "%d %lf %lf", &b.seed, &b.x, &b.y) == 3) g_beaten.push_back(b);
        }
        fclose(f);
    }
    g_wins = (int)g_beaten.size();
    g_prizeWaiting = false;
    if (FILE* f = _wfopen(PrizePath().c_str(), L"rb")) {
        g_prizeWaiting = fread(g_prize, 1, sizeof(g_prize), f) == sizeof(g_prize);
        fclose(f);
    }
}

// ---------------------------------------------------------------- monsters
static bool Monster(void* c) { return Field<unsigned char>(c, kHostility) == 1 && Field<float>(c, kLife) > 0; }
static bool Inside(void* c, const Place& p) { return hypot(Coord(c, 0) - p.x, Coord(c, 1) - p.y) < Reach(p); }

// More life only makes a fight longer: the monsters keep theirs, and the bosses get a limit.
static void Adjust(void* c, bool boss) {
    Field<int>(c, kLevel) = g_run.level;
    if (boss) {
        const bool plain = Field<float>(c, 0x178) < 150;  // the real bosses have 400 to 600 (the usual is 100)
        Field<float>(c, 0x178) *= plain ? 2.4f : 0.6f;
        if (plain) Field<float>(c, 0x180) *= 1.3f;
        if (Field<float>(c, 0x80) < 1.6f) for (int i = 0; i < 3; ++i) Field<float>(c, 0x80 + i * 4) *= 1.7f;
        FitBossLife(c);
    }
    Field<float>(c, kLife) = MaxLife(c);
}

static void Refill() {  // the ones killed lately come back
    const Place& p = g_run.place;
    int r = (int)Reach(p), n = 0;
    for (int zx = ((int)p.x - r) >> 8; zx <= ((int)p.x + r) >> 8; ++zx)
        for (int zy = ((int)p.y - r) >> 8; zy <= ((int)p.y + r) >> 8; ++zy) {
            void* zone = ZoneAt(zx, zy);
            if (zone) EachSpawn(zone, [&](char* s) { if (Field<int>(s, 0x28) == 1 && Field<int>(s, 0x38) > 0) { Field<int>(s, 0x38) = 0; ++n; } });
        }
    if (n) Log("Masmorra: %d monstros de volta", n);
}

static void Forget() { g_run = Run(); g_changed.clear(); }

static void Begin() {
    Forget();
    g_run.on = true;
    g_run.place = g_here;
    const int mine = Field<int>(Player(), kLevel);
    const unsigned mix = (unsigned)((int)g_here.x * 73856093) ^ (unsigned)((int)g_here.y * 19349663);
    g_run.level = g_here.level > mine ? g_here.level : mine + (int)((mix >> 7) % 4);
    g_run.start = GetTickCount();
    Refill();
    Log("Masmorra: %s (tipo %d, nivel %d), nivel %d", g_run.place.name.c_str(), g_run.place.type, g_run.place.level, g_run.level);
    char text[200];
    snprintf(text, sizeof(text), "%s, nível %d. Derrote o chefe para escolher um prêmio", g_run.place.name.c_str(), g_run.level);
    OverlaySetStatus(text);
}
static void Interrupt(const char* text) {
    g_run.out = true;
    g_run.away = GetTickCount() | 1;
    if (void* boss = Find(g_run.boss)) if (Field<float>(boss, kLife) > 0) Field<float>(boss, kLife) = MaxLife(boss);
    if (text) OverlaySetStatus(text);
}

void DungeonTick(void* player) {  // once per second, world locked
    if (strncmp(g_name, &Field<char>(player, 0x1168), 16) != 0) {
        memcpy(g_name, &Field<char>(player, 0x1168), 16);
        Forget();
        Load();
    }
    const double x = Coord(player, 0), y = Coord(player, 1);
    Place here = {};
    double nearest = 1e9;
    for (auto& p : PlacesAround(x, y, 1)) {
        double d = hypot(p.x - x, p.y - y);
        if (IsDungeon(p.type) && d < Reach(p) && d < nearest) { nearest = d; here = p; }
    }
    g_here = here;
    g_hereDone = here.type && DungeonBeaten(here.x, here.y);
    const DWORD now = GetTickCount();
    const bool alive = Field<float>(player, kLife) > 0;
    if (g_run.on && !alive && !g_run.out) Interrupt(nullptr);
    if (!alive) return;
    if (here.type && !g_hereDone && (!g_run.on || hypot(here.x - g_run.place.x, here.y - g_run.place.y) > 2)) Begin();
    if (!g_run.on) return;
    const double off = hypot(g_run.place.x - x, g_run.place.y - y);
    if (g_run.out) {
        if (off < Reach(g_run.place)) {
            g_run.out = false;
            g_run.away = 0;
            if (void* boss = Find(g_run.boss)) if (Field<float>(boss, kLife) > 0) Field<float>(boss, kLife) = MaxLife(boss);
            OverlaySetStatus("De volta à masmorra. O chefe recuperou a vida");
        }
        else if (now - g_run.away > 20 * 60000) Forget();  // by then the game has brought everybody back
        return;
    }
    if (off < Reach(g_run.place) + 60) g_run.away = 0;
    else if (!g_run.away) { g_run.away = now | 1; OverlaySetStatus("Você saiu da masmorra. Em 1 minuto o chefe recupera a vida"); }
    else if (now - g_run.away > 60000) { Interrupt("Você deixou a masmorra. Volte quando quiser"); return; }

    if (!g_run.boss && now - g_run.start > 2500 && off < std::max(30.0, g_run.place.radius * 0.8)) {
        void* best = nullptr;
        float most = 0;
        EachCreature([&](void* c) {
            if (!Monster(c) || !Inside(c, g_run.place)) return;
            if (Field<int>(c, kLevel) != g_run.place.level && !g_changed.count(Field<int64_t>(c, kId))) return;
            float value = MaxLife(c);  // several big ones guard the place; its lord is the toughest
            if (value > most) { most = value; best = c; }
        });
        if (best) {
            int64_t id = Field<int64_t>(best, kId);
            g_run.boss = id;
            g_run.bossSpecies = Field<int>(best, kSpecies);
            Adjust(best, true);
            g_changed[id] = best;
            Log("Masmorra: chefe especie %d, vida %.0f", g_run.bossSpecies, MaxLife(best));
        }
    }
    EachCreature([&](void* c) {
        if (!Monster(c)) return;
        int64_t id = Field<int64_t>(c, kId);
        auto at = g_changed.find(id);
        if (at != g_changed.end() && at->second == c) return;
        // Those of the place have its level; the others only passed by. A known one is a monster
        // that the game created again after the player went away and came back.
        if (at == g_changed.end() && (Field<int>(c, kLevel) != g_run.place.level || !Inside(c, g_run.place))) return;
        Adjust(c, id == g_run.boss);
        g_changed[id] = c;
    });
    if (void* boss = Find(g_run.boss)) { g_run.bossX = Coord(boss, 0); g_run.bossY = Coord(boss, 1); }
}

// ---------------------------------------------------------------- prizes
static void MakePrize(unsigned char* item, int kind, int level, int rarity) {  // 0 weapon, 1 armour, 2 jewel
    static const unsigned char weapons[4][4][2] = {  // subtype, material, by class
        { { 0, 1 }, { 15, 1 }, { 16, 1 }, { 17, 1 } }, { { 6, 2 }, { 7, 2 }, { 8, 2 }, { 6, 2 } },
        { { 10, 2 }, { 11, 12 }, { 12, 12 }, { 10, 2 } }, { { 3, 1 }, { 4, 1 }, { 5, 1 }, { 3, 1 } } };
    static const unsigned char cloth[4] = { 1, 26, 25, 27 };
    int job = Field<unsigned char>(Player(), kClass) - 1;
    if (job < 0 || job > 3) job = 0;
    memset(item, 0, 0x118);
    int r = EventsRandom(4);
    if (kind == 0) { item[0] = 3; item[1] = weapons[job][r][0]; item[0x0D] = weapons[job][r][1]; }
    else if (kind == 1) { item[0] = (unsigned char)(4 + r); item[0x0D] = cloth[job]; }
    else { item[0] = (unsigned char)(8 + (r & 1)); item[0x0D] = (unsigned char)(11 + EventsRandom(2)); }  // gold, silver
    *(int*)(item + 4) = EventsRandom(1 << 20);
    item[0x0C] = (unsigned char)rarity;
    *(short*)(item + 0x10) = (short)level;
}

// Which qualities come out of the box. The higher the boss was above the player, the better.
static void RollPrizes(int level, int above) {
    static const struct { int upTo; int rarity[3]; } box[] = { { 45, { 0, 0, 1 } }, { 75, { 0, 1, 2 } }, { 90, { 1, 1, 2 } }, { 98, { 1, 2, 3 } }, { 1000, { 2, 3, 4 } } };
    int roll = EventsRandom(100) + std::min(30, std::max(0, above) * 3), which = 0;
    while (roll >= box[which].upTo) ++which;
    int order[3] = { 0, 1, 2 };
    for (int i = 2; i > 0; --i) std::swap(order[i], order[EventsRandom(i + 1)]);
    for (int i = 0; i < 3; ++i) MakePrize(g_prize[i], i, level, box[which].rarity[order[i]]);
    g_prizeWaiting = true;
    if (FILE* f = _wfopen(PrizePath().c_str(), L"wb")) { fwrite(g_prize, 1, sizeof(g_prize), f); fclose(f); }
}

int64_t DungeonBossId() { return g_run.on && !g_run.out ? g_run.boss : 0; }
bool DungeonFighting() { return g_run.on && !g_run.out; }

void DungeonKill(void* victim, void* kill) {  // inside the world update
    if (!g_run.on || !g_changed.count(Field<int64_t>(victim, kId))) return;
    if (Field<int64_t>(victim, kId) != g_run.boss) { ++g_run.kills; return; }
    int& xp = Field<int>(kill, 0x14);
    xp = std::max(xp, BossExperience(g_run.level, 50 + EventsRandom(51)));
    int kills = std::min(g_run.kills, 40);
    int coins = 2 * (60 + 25 * g_run.level) + kills * (3 + g_run.level);
    Field<int>(Player(), kCoins) += coins;
    RollPrizes(g_run.level, g_run.level - Field<int>(Player(), kLevel));
    g_prizeOpen = (GetTickCount() + 1800) | 1;
    BossKilled(g_run.boss);
    g_beaten.push_back({ Seed(), g_run.place.x, g_run.place.y });
    ++g_wins;
    if (FILE* f = _wfopen(FilePath().c_str(), L"a")) { fprintf(f, "%s|%d %.1f %.1f\n", g_name, Seed(), g_run.place.x, g_run.place.y); fclose(f); }
    QuestDungeon(g_run.place);
    char text[200];
    snprintf(text, sizeof(text), "%s vencida! +%d XP, +%d moedas", g_run.place.name.c_str(), xp, coins);
    OverlaySetStatus(text);
    Log("Masmorra: vencida, %d mortes, %d moedas, %d de experiencia", g_run.kills, coins, xp);
    Forget();
    g_hereDone = true;
}

// ---------------------------------------------------------------- the player's side
static void PrizeStats(const unsigned char* item) {
    typedef float(__thiscall * Stat_t)(const void* item);
    static const struct { ULONG_PTR fn; const char* name; bool percent; } stats[] = { { 0x4C7F60, "Dano", false }, { 0x4C70B0, "Vida", false }, { 0x4C6A90, "Armadura", false }, { 0x4C7AF0, "Resistência", false },
                       { 0x4C7C00, "Crítico", true }, { 0x4C6BA0, "Velocidade", true }, { 0x4C78C0, "Regeneração", true } };
    std::string line;
    for (auto& s : stats) {
        float v = ((Stat_t)Addr(s.fn))(item);
        char one[48];
        if (s.percent) v *= 100;
        if (v < 0.05f) continue;
        snprintf(one, sizeof(one), s.percent ? "%s%s %.1f%%" : "%s%s %.1f", line.empty() ? "" : ", ", s.name, v);
        line += one;
    }
    ui::Text(ui::kGrey, "%s", line.c_str());
}

static void PrizeDialog() {
    if (!g_prizeWaiting) { CloseMenu(); return; }
    int count[5] = {};
    for (auto& p : g_prize) ++count[p[0x0C] > 4 ? 4 : p[0x0C]];
    std::string line;
    for (int r = 0; r < 5; ++r) if (count[r]) line += (line.empty() ? "" : ", ") + std::to_string(count[r]) + " " + kRarity[r][count[r] > 1];
    ui::Text(ui::kCyan, "Prêmio do chefe");
    ui::Text(ui::kGrey, "O sorteio trouxe: %s. Escolha um dos três.", line.c_str());
    int taken = -1;
    static int heard = 0;
    const int shown = std::min(3, (int)((GetTickCount() - g_prizeShown) / 650));  // one at a time
    if (shown < heard) heard = 0;
    if (shown > heard) { heard = shown; Sound(g_prize[shown - 1][0x0C] >= 2 ? 0x1E : 0x3A); }
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(i);
        if (i >= shown) { ui::Text(ui::kGrey, "???"); ui::Text(ui::kGrey, " "); ImGui::Dummy(ImVec2(1, ui::Px(40))); ImGui::PopID(); continue; }
        ui::Text(kRarityColor[g_prize[i][0x0C] & 7], "%s (%s), nível %d", ItemLabel(g_prize[i]).c_str(), kRarity[g_prize[i][0x0C] & 7][0], *(short*)(g_prize[i] + 0x10));
        PrizeStats(g_prize[i]);
        if (ui::Button("Escolher") && shown == 3) taken = i;
        ImGui::PopID();
    }
    if (taken < 0) return;
    { Lock lock; GiveItem(g_prize[taken]); }
    g_prizeWaiting = false;
    DeleteFileW(PrizePath().c_str());
    Sound();
    OverlaySetStatus("O prêmio está no inventário");
    CloseMenu();
}

static void OpenPrize() { g_prizeOpen = 0; g_prizeShown = GetTickCount(); OpenDialog(PrizeDialog); }

void DungeonFrame() {  // once per frame: the window opens by itself after the boss falls
    if (!g_prizeOpen || !InWorld()) return;
    if (!g_prizeWaiting || Field<float>(Player(), kLife) <= 0) { g_prizeOpen = 0; return; }  // dead: later, with the key
    if ((int)(GetTickCount() - g_prizeOpen) < 0 || MenuOpen()) return;
    OpenPrize();
}

bool DungeonKey() {  // the mission key: true when there was something to open
    if (!g_prizeWaiting) return false;
    OpenPrize();
    return true;
}

bool DungeonLine(char* text, size_t size, bool* urgent) {  // for the list under the minimap
    *urgent = false;
    if (g_prizeWaiting) { snprintf(text, size, "Aperte %s para escolher o prêmio do chefe", Cfg().missionKey.c_str()); *urgent = true; return true; }
    if (g_run.on && !g_run.out) {
        if (g_run.boss && g_run.bossX) {
            double dx = g_run.bossX - Coord(Player(), 0), dy = g_run.bossY - Coord(Player(), 1);
            snprintf(text, size, "Chefe nv %d: %s a %d m", g_run.level, SpeciesName(g_run.bossSpecies).c_str(), (int)(sqrt(dx * dx + dy * dy) * 0.5));
        } else snprintf(text, size, "Masmorra nv %d: encontre o chefe", g_run.level);
        return true;
    }
    if (!g_here.type || !g_hereDone) return false;
    snprintf(text, size, "%s: concluída", g_here.name.c_str());
    return true;
}
bool DungeonBoss(double* x, double* y) {
    if (!g_run.on || g_run.out || !g_run.boss || !g_run.bossX) return false;
    *x = g_run.bossX; *y = g_run.bossY;
    return true;
}
bool DungeonVisible() { return g_prizeWaiting || g_run.on || g_here.type; }
void DungeonReset() { Forget(); g_here = Place(); g_hereDone = false; g_prizeOpen = 0; g_name[0] = 0; }
int DungeonRecord() { return g_wins; }

} // namespace cwe
