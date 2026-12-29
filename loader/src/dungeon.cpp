// Cube World Expanded - dungeons at the player's level, with a choice of difficulty
//
// Ruins, catacombs, palaces, great trees and rocks (places of type 5, 11, 12 and 14) come with
// monsters all at the level of the place, which can be 3 or 300, and a boss twice as big. The
// challenge brings them to the player's level plus the difficulty, brings back the ones killed
// lately (spawns.h), marks the boss and gives a choice of three prizes when it falls.
#include "spawns.h"
#include "gameui.h"
#include "imgui.h"
#include <algorithm>
#include <map>

namespace cwe {
using namespace game;

struct Difficulty { const char *name, *text; int levels; float health, damage; int rarity, share; };  // share: % of a level from the boss
static const Difficulty kDifficulties[] = {
    { "Normal", "Monstros no seu nível.", 0, 1.0f, 1.0f, 1, 30 },
    { "Difícil", "Um nível acima, 50% mais vida.", 1, 1.5f, 1.15f, 2, 50 },
    { "Heroico", "3 níveis acima, o dobro da vida.", 3, 2.0f, 1.3f, 3, 80 },
    { "Lendário", "5 níveis acima, o triplo da vida.", 5, 3.0f, 1.5f, 4, 120 },
};
static const char* const kRarity[] = { "comum", "verde", "azul", "roxo", "amarelo" };
static const ImU32 kRarityColor[] = { ui::kWhite, IM_COL32(90, 230, 90, 255), IM_COL32(90, 150, 255, 255), IM_COL32(190, 90, 255, 255), IM_COL32(255, 220, 60, 255) };

struct Run { bool on; Place place; int difficulty, level, kills; int64_t boss; int bossSpecies; double bossX, bossY; DWORD start, away; };
static Run g_run = {};
static Place g_here = {};                     // type 0 = not in a dungeon
static std::map<int64_t, void*> g_changed;    // monsters already adjusted, and the object they were
static unsigned char g_prize[3][0x118];
static bool g_prizeWaiting = false;
static int g_prizeDifficulty = 0;
static int g_best = -1, g_wins = 0;           // hardest one beaten by this character
static char g_name[17] = "";

static bool IsDungeon(int type) { return type == 5 || type == 11 || type == 12 || type == 14; }
static double Reach(const Place& p) { return p.radius + 25; }

static std::wstring FilePath() { return CweDir() + L"dungeons.txt"; }  // character|hardest wins
static void Load() {
    g_best = -1; g_wins = 0;
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    char line[128];
    const std::string mine = std::string(g_name) + "|";
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, mine.c_str(), mine.size()) == 0) sscanf(line + mine.size(), "%d %d", &g_best, &g_wins);
    fclose(f);
}
static void Save() {
    std::vector<std::string> others;
    char line[128];
    const std::string mine = std::string(g_name) + "|";
    if (FILE* f = _wfopen(FilePath().c_str(), L"r")) {
        while (fgets(line, sizeof(line), f)) if (strncmp(line, mine.c_str(), mine.size()) != 0) others.push_back(line);
        fclose(f);
    }
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& s : others) fputs(s.c_str(), f);
    fprintf(f, "%s%d %d\n", mine.c_str(), g_best, g_wins);
    fclose(f);
}

// ---------------------------------------------------------------- monsters
static bool Monster(void* c) { return Field<unsigned char>(c, kHostility) == 1 && Field<float>(c, kLife) > 0; }
static bool Inside(void* c, const Place& p) { return hypot(Coord(c, 0) - p.x, Coord(c, 1) - p.y) < Reach(p); }

static void Adjust(void* c, bool boss) {
    const Difficulty& d = kDifficulties[g_run.difficulty];
    Field<int>(c, kLevel) = g_run.level;
    const bool plain = Field<float>(c, 0x178) < 150;  // the real bosses have 400 to 600 (the usual is 100)
    Field<float>(c, 0x178) *= d.health * (boss && plain ? 4.0f : 1.0f);
    Field<float>(c, 0x180) *= d.damage * (boss && plain ? 1.3f : 1.0f);
    if (boss && Field<float>(c, 0x80) < 1.6f) for (int i = 0; i < 3; ++i) Field<float>(c, 0x80 + i * 4) *= 1.7f;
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

static void Finish(const char* text) {
    OverlaySetStatus(text);
    g_run = Run();
    g_changed.clear();
}

void DungeonTick(void* player) {  // once per second, world locked
    if (strncmp(g_name, &Field<char>(player, 0x1168), 16) != 0) {
        memcpy(g_name, &Field<char>(player, 0x1168), 16);
        g_run = Run(); g_changed.clear(); g_prizeWaiting = false;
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
    if (!g_run.on) return;
    const DWORD now = GetTickCount();
    const double off = hypot(g_run.place.x - x, g_run.place.y - y);
    if (off < Reach(g_run.place) + 60) g_run.away = 0;
    else if (!g_run.away) { g_run.away = now | 1; OverlaySetStatus("Você saiu da masmorra. Volte em 1 minuto ou o desafio termina"); }
    else if (now - g_run.away > 60000) { Finish("O desafio da masmorra terminou"); return; }

    if (!g_run.boss && now - g_run.start > 2500) {  // after the refilled ones are there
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
            if (g_changed.count(id)) { Field<float>(best, 0x178) /= kDifficulties[g_run.difficulty].health; Field<float>(best, 0x180) /= kDifficulties[g_run.difficulty].damage; }
            g_run.boss = id;
            g_run.bossSpecies = Field<int>(best, kSpecies);
            Adjust(best, true);
            g_changed[id] = best;
            Log("Masmorra: chefe especie %d, vida %.0f", g_run.bossSpecies, MaxLife(best));
        } else if (now - g_run.start > 20000) { Finish("Não há monstros aqui agora"); return; }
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

void DungeonKill(void* victim, void* kill) {  // inside the world update
    if (!g_run.on || !g_changed.count(Field<int64_t>(victim, kId))) return;
    const Difficulty& d = kDifficulties[g_run.difficulty];
    if (Field<int64_t>(victim, kId) != g_run.boss) { ++g_run.kills; return; }
    typedef int(__thiscall * NextXp_t)(void* creature);
    int share = ((NextXp_t)Addr(0x444D60))(Player()) * d.share / 100;
    int& xp = Field<int>(kill, 0x14);
    if (xp < share) xp = share;
    int kills = std::min(g_run.kills, 40);
    int coins = (60 + 25 * g_run.level) * (g_run.difficulty + 1) + kills * (3 + g_run.level) * (g_run.difficulty + 2) / 2;
    Field<int>(Player(), kCoins) += coins;
    for (int i = 0; i < 3; ++i) MakePrize(g_prize[i], i, g_run.level, d.rarity);
    g_prizeWaiting = true;
    g_prizeDifficulty = g_run.difficulty;
    if (g_run.difficulty > g_best) g_best = g_run.difficulty;
    ++g_wins;
    Save();
    QuestDungeon(g_run.place, g_run.difficulty);
    char text[200];
    snprintf(text, sizeof(text), "%s vencida! +%d moedas. Tecla %s: escolha o seu prêmio", g_run.place.name.c_str(), coins, Cfg().missionKey.c_str());
    Log("Masmorra: vencida (%s), %d mortes, %d moedas, %d de experiencia", d.name, g_run.kills, coins, xp);
    Finish(text);
}

// ---------------------------------------------------------------- the player's side
static void Begin(int difficulty) {
    Lock lock;
    g_run = Run();
    g_changed.clear();
    g_run.on = true;
    g_run.place = g_here;
    g_run.difficulty = difficulty;
    g_run.level = Field<int>(Player(), kLevel) + kDifficulties[difficulty].levels;
    g_run.start = GetTickCount();
    Refill();
    Sound();
    Log("Masmorra: %s (tipo %d, nivel %d), %s, nivel %d", g_run.place.name.c_str(), g_run.place.type, g_run.place.level, kDifficulties[difficulty].name, g_run.level);
    OverlaySetStatus("O desafio começou: encontre e derrote o chefe");
}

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
    ui::Text(ui::kCyan, "Prêmio da masmorra (%s)", kDifficulties[g_prizeDifficulty].name);
    ui::Note("Escolha um. Os três são do seu tipo de personagem.");
    int taken = -1;
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(i);
        ui::Text(kRarityColor[g_prize[i][0x0C] & 7], "%s, nível %d", ItemLabel(g_prize[i]).c_str(), *(short*)(g_prize[i] + 0x10));
        PrizeStats(g_prize[i]);
        if (ui::Button("Escolher")) taken = i;
        ImGui::PopID();
    }
    if (taken < 0) return;
    { Lock lock; GiveItem(g_prize[taken]); }
    g_prizeWaiting = false;
    Sound();
    OverlaySetStatus("O prêmio está no inventário");
    CloseMenu();
}

static void DungeonDialog() {
    if (g_prizeWaiting) { PrizeDialog(); return; }
    if (g_run.on) {
        ui::Text(ui::kCyan, "%s", g_run.place.name.c_str());
        ui::Text(ui::kWhite, "Desafio %s, monstros nível %d", kDifficulties[g_run.difficulty].name, g_run.level);
        ui::Text(ui::kGrey, "Derrotados: %d. Cada um aumenta as moedas do prêmio (até 40).", g_run.kills);
        if (g_run.boss) ui::Text(ui::kOrange, "Chefe: %s", SpeciesName(g_run.bossSpecies).c_str());
        if (ui::Button("Desistir")) { Lock lock; Finish("Você desistiu do desafio"); CloseMenu(); }
        return;
    }
    if (!g_here.type) { CloseMenu(); return; }
    ui::Text(ui::kCyan, "%s", g_here.name.c_str());
    ui::Text(ui::kGrey, "Nível original: %d. O desafio traz os monstros para o seu nível.", g_here.level);
    int mine = Field<int>(Player(), kLevel);
    for (int i = 0; i < 4; ++i) {
        const Difficulty& d = kDifficulties[i];
        bool open = i <= g_best + 1;
        ImGui::PushID(i);
        ui::Heading(d.name);
        ui::Text(ui::kWhite, "%s", d.text);
        ui::Text(kRarityColor[d.rarity], "Prêmio: 1 de 3 itens (%s), nível %d", kRarity[d.rarity], mine + d.levels);
        if (!open) ui::Text(ui::kRed, "Vença uma masmorra em %s para liberar", kDifficulties[i - 1].name);
        else if (ui::Button("Começar")) { Begin(i); CloseMenu(); }
        ImGui::PopID();
    }
}

bool DungeonKey() {  // the mission key: true when there was something to open
    if (!g_prizeWaiting && !g_run.on && !g_here.type) return false;
    OpenDialog(DungeonDialog);
    return true;
}

bool DungeonLine(char* text, size_t size, bool* urgent) {  // for the list under the minimap
    *urgent = false;
    if (g_prizeWaiting) { snprintf(text, size, "Prêmio da masmorra: tecla %s", Cfg().missionKey.c_str()); *urgent = true; return true; }
    if (g_run.on) {
        if (g_run.boss && g_run.bossX) {
            double dx = g_run.bossX - Coord(Player(), 0), dy = g_run.bossY - Coord(Player(), 1);
            snprintf(text, size, "%s: chefe a %d m, %d derrotados", kDifficulties[g_run.difficulty].name, (int)(sqrt(dx * dx + dy * dy) * 0.5), g_run.kills);
        } else snprintf(text, size, "%s: procurando o chefe", kDifficulties[g_run.difficulty].name);
        return true;
    }
    if (!g_here.type) return false;
    snprintf(text, size, "[%s] Desafio: %s", Cfg().missionKey.c_str(), g_here.name.c_str());
    return true;
}
bool DungeonBoss(double* x, double* y) {
    if (!g_run.on || !g_run.boss || !g_run.bossX) return false;
    *x = g_run.bossX; *y = g_run.bossY;
    return true;
}
bool DungeonVisible() { return g_prizeWaiting || g_run.on || g_here.type; }
void DungeonReset() { g_run = Run(); g_here = Place(); g_changed.clear(); g_name[0] = 0; }
int DungeonRecord(int* wins) { *wins = g_wins; return g_best; }
const char* DungeonDifficulty(int i) { return i >= 0 && i < 4 ? kDifficulties[i].name : "nenhuma"; }

} // namespace cwe
