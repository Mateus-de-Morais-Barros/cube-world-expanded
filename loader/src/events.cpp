// Cube World Expanded - things that happen in the world: contracts, hunting night, wandering boss
//
// Nothing is created from scratch: the hunting night and the boss pick monsters that the game has
// already placed near the player and make them stronger. Creature fields used for that:
//   +0x80 size (3 floats), +0x178 health, +0x180 damage multipliers, +0x190 level
// Kills come from Hook_Kill (pets.cpp), inside the world update.
#include "gameapi.h"
#include <algorithm>
#include <vector>

namespace cwe {
using namespace game;

enum : unsigned { kSize = 0x80, kHealthTimes = 0x178, kDamageTimes = 0x180 };

struct Contract { int species, need, done, level, coins; };  // species -1 = any monster
static Contract g_offers[3], g_active;                       // need 0 = none
static int g_seed = 0;
static bool g_night = false;
static int g_nightDay = -1, g_nightKills = 0;
static const int kNightGoal = 8;
static std::vector<int64_t> g_hunted;  // monsters already made stronger tonight
static int64_t g_boss = 0;
static int g_bossSpecies = 0, g_bossLevel = 0;
static double g_bossX = 0, g_bossY = 0;
static DWORD g_bossNext = 0;
static void* g_worldPlayer = nullptr;
static CRITICAL_SECTION g_cs;

static int Random(int n) {
    static unsigned s = GetTickCount() | 1;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (int)(s % (unsigned)n);
}
int EventsRandom(int n) { return Random(n); }
static bool Monster(void* c) { return Field<unsigned char>(c, kHostility) == 1 && Field<float>(c, kLife) > 0; }

// ---------------------------------------------------------------- rewards
static void RewardItem(int level, int rarity) {
    // subtype, material: what the game itself generates
    static const unsigned char weapons[][2] = { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 }, { 4, 1 }, { 5, 1 }, { 6, 2 }, { 7, 2 }, { 8, 2 },
                                                { 10, 2 }, { 11, 12 }, { 12, 12 }, { 15, 1 }, { 16, 1 }, { 17, 1 } };
    unsigned char item[0x118] = {};
    if (Random(2)) {
        int i = Random((int)(sizeof(weapons) / 2));
        item[0] = 3; item[1] = weapons[i][0]; item[0x0D] = weapons[i][1];
    } else {
        static const unsigned char cloth[] = { 1, 25, 26, 27 };  // iron, silk, linen, cotton
        item[0] = (unsigned char)(4 + Random(4)); item[0x0D] = cloth[Random(4)];
    }
    *(int*)(item + 4) = Random(1 << 20);
    item[0x0C] = (unsigned char)rarity;
    *(short*)(item + 0x10) = (short)level;
    GiveItem(item);
}
void EventsReward(int level, int rarity) { RewardItem(level, rarity); }
static void Coins(int n) { Field<int>(Player(), kCoins) += n; }

// ---------------------------------------------------------------- contracts
static std::wstring FilePath() { return CweDir() + L"contract.txt"; }
static void SaveContract() {
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    if (g_active.need) fprintf(f, "%d %.16s| %d %d %d %d %d\n", g_seed, &Field<char>(Player(), 0x1168), g_active.species, g_active.need, g_active.done, g_active.level, g_active.coins);
    fclose(f);
}
static void LoadContract() {
    g_active = Contract();
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    int seed;
    char name[32] = {};
    Contract c;
    if (fscanf(f, "%d %31[^|]| %d %d %d %d %d", &seed, name, &c.species, &c.need, &c.done, &c.level, &c.coins) == 7 &&
        seed == g_seed && strncmp(name, &Field<char>(Player(), 0x1168), 16) == 0) g_active = c;
    fclose(f);
}

void ContractsRefresh() {  // three offers, with monsters that live around here
    if (!InWorld()) return;
    std::vector<int> species;
    { Lock lock; EachCreature([&](void* c) { if (Monster(c)) species.push_back(Field<int>(c, kSpecies)); }); }
    int level = Field<int>(Player(), kLevel);
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < 3; ++i) {
        Contract c;
        c.species = i == 0 || species.empty() ? -1 : species[(size_t)Random((int)species.size())];
        c.need = c.species < 0 ? 10 + 5 * Random(2) : 4 + Random(4);
        c.done = 0;
        c.level = std::max(1, level + (c.species < 0 ? -2 : 0) + (i == 2 ? 1 : 0));
        if (c.species >= 0) c.level = 1;  // that kind, whatever its level
        c.coins = (c.species < 0 ? c.need : c.need * 2) * (8 + 3 * level);
        g_offers[i] = c;
    }
    LeaveCriticalSection(&g_cs);
}
std::string ContractText(int species, int need, int level) {
    char text[128];
    if (species < 0) snprintf(text, sizeof(text), "Derrote %d monstros nível %d+", need, level);
    else snprintf(text, sizeof(text), "Derrote %d: %s", need, SpeciesName(species).c_str());
    return text;
}
bool ContractOffer(int i, std::string* text, int* coins) {
    const Contract& c = g_offers[i];
    if (!c.need) return false;
    *text = ContractText(c.species, c.need, c.level);
    *coins = c.coins;
    return true;
}
bool ContractActive(std::string* text, int* done, int* need, int* coins) {
    if (!g_active.need) return false;
    *text = ContractText(g_active.species, g_active.need, g_active.level);
    *done = g_active.done; *need = g_active.need; *coins = g_active.coins;
    return true;
}
void ContractAccept(int i) {
    EnterCriticalSection(&g_cs);
    g_active = g_offers[i];
    LeaveCriticalSection(&g_cs);
    SaveContract();
    Sound();
}
void ContractDrop() { g_active = Contract(); SaveContract(); }

// ---------------------------------------------------------------- monsters made stronger
static void Strengthen(void* c, int levels, float health, float damage, float size) {
    Field<int>(c, kLevel) += levels;
    Field<float>(c, kHealthTimes) *= health;
    Field<float>(c, kDamageTimes) *= damage;
    for (int i = 0; i < 3; ++i) Field<float>(c, kSize + i * 4) *= size;
    Field<float>(c, kLife) = MaxLife(c);
}

static void Night(void* player) {
    int time = Field<int>(World(), 0x80015C), day = Field<int>(World(), 0x800160);
    double hour = time / 3600000.0;
    bool dark = hour >= 21.0 || hour < 5.0;
    int night = hour < 12.0 ? day - 1 : day;  // the night that began yesterday
    unsigned roll = (unsigned)(night * 7919 + g_seed * 104729);
    roll ^= roll >> 13; roll *= 0x5bd1e995u; roll ^= roll >> 15;
    bool hunt = dark && Cfg().huntNight && (int)(roll % 100) < Cfg().huntNightChance;
    if (hunt && (!g_night || night != g_nightDay)) {
        g_night = true;
        if (night != g_nightDay) g_nightKills = 0;
        g_nightDay = night;
        g_hunted.clear();
        OverlaySetStatus("Noite de caça! Os monstros estão mais fortes e valem o dobro até as 5:00");
        Log("Eventos: noite de caca (dia %d)", night);
    } else if (!hunt && g_night) {
        g_night = false;
        OverlaySetStatus("A noite de caça terminou");
    }
    if (!g_night) return;
    EachCreature([&](void* c) {
        if (!Monster(c) || Distance(c, player) > 120 || Field<int64_t>(c, kId) == g_boss) return;
        int64_t id = Field<int64_t>(c, kId);
        if (std::find(g_hunted.begin(), g_hunted.end(), id) != g_hunted.end()) return;
        g_hunted.push_back(id);
        Strengthen(c, 1, 1.25f, 1.15f, 1.12f);
    });
}

static void MakeBoss(void* player) {
    void* best = nullptr;
    double bestD = 1e9;
    const int mine = Field<int>(player, kLevel), most = mine + 10;
    EachCreature([&](void* c) {
        double d = Distance(c, player);
        if (!Monster(c) || d < 35 || d > 180 || Field<float>(c, kSize) > 3.0f) return;
        d = -MaxLife(c);  // the toughest one around, of those that fit under the limit
        if (Field<int>(c, kLevel) >= most) d = 1e6 + Field<int>(c, kLevel);
        if (d < bestD) { bestD = d; best = c; }
    });
    if (!best) return;
    int level = Field<int>(best, kLevel), goal = level + 1;
    if (goal < mine + 2) goal = mine + 2;
    if (goal > most) goal = most;  // a region of much stronger monsters: it comes down to the limit
    int raise = goal - level;
    Strengthen(best, raise, 6.0f, 1.35f, 2.0f);
    g_boss = Field<int64_t>(best, kId);
    g_bossSpecies = Field<int>(best, kSpecies);
    g_bossLevel = Field<int>(best, kLevel);
    std::string text = "Um chefe errante apareceu: " + SpeciesName(g_bossSpecies) + ". Veja no mapa!";
    OverlaySetStatus(text.c_str());
    Log("Eventos: chefe especie %d nivel %d", g_bossSpecies, g_bossLevel);
}

static void Boss(void* player) {
    DWORD now = GetTickCount();
    if (g_boss) {
        void* c = Find(g_boss);
        if (c && Monster(c)) { g_bossX = Coord(c, 0); g_bossY = Coord(c, 1); return; }
        if (!c) { OverlaySetStatus("O chefe errante foi embora"); }
        g_boss = 0;
        g_bossNext = now + (DWORD)Cfg().bossMinutes * 60000;
        return;
    }
    if (!Cfg().bossMinutes) return;
    if (!g_bossNext) g_bossNext = now + (DWORD)Cfg().bossMinutes * 20000;  // the first comes sooner
    if ((int)(now - g_bossNext) < 0) return;
    g_bossNext = now + 15000;  // no monster around: try again
    MakeBoss(player);
}

void EventsBeforeTick(void* world) {  // world locked by its own update
    static DWORD last = 0;
    void* player = Player();
    if (!player || Field<void*>(world, 0xB8) != player || Field<unsigned char>(world, 0xB4)) {
        if (g_worldPlayer) { DungeonReset(); QuestReset(); }
        g_worldPlayer = nullptr;
        return;
    }
    if (g_worldPlayer != player || g_seed != Seed()) {
        g_worldPlayer = player;
        g_seed = Seed();
        DungeonReset(); QuestReset();
        g_boss = 0; g_bossNext = 0; g_night = false; g_nightDay = -1;
        memset(g_offers, 0, sizeof(g_offers));
        LoadContract();
    }
    DWORD now = GetTickCount();
    if (now - last < 1000 || !MiniMapVisible()) return;
    last = now;
    Night(player);
    Boss(player);
    DungeonTick(player);
    QuestTick(player);
}

// The victim is still in the world. May raise the experience of the kill.
void EventsKill(void* victim, void* kill) {
    int64_t id = Field<int64_t>(victim, kId);
    int level = Field<int>(victim, kLevel);
    DungeonKill(victim, kill);
    QuestKill(victim);
    if (id == g_boss) {
        // Worth at least half a level, however weak the monster was before.
        int& xp = Field<int>(kill, 0x14);
        xp *= 10;
        typedef int(__thiscall * NextXp_t)(void* creature);
        int half = ((NextXp_t)Addr(0x444D60))(Player()) / 2;
        if (xp < half) xp = half;
        Log("Eventos: chefe derrotado, +%d de experiencia", xp);
        int coins = 100 + 40 * g_bossLevel;
        Coins(coins);
        RewardItem(g_bossLevel, 2 + Random(2));
        char text[160];
        snprintf(text, sizeof(text), "Chefe derrotado! +%d XP, +%d moedas e um item raro no inventário", xp, coins);
        OverlaySetStatus(text);
        g_boss = 0;
        g_bossNext = GetTickCount() + (DWORD)Cfg().bossMinutes * 60000;
    } else if (g_night && std::find(g_hunted.begin(), g_hunted.end(), id) != g_hunted.end()) {
        Field<int>(kill, 0x14) *= 2;
        Coins(5 + 2 * level);
        if (++g_nightKills == kNightGoal) {
            RewardItem(Field<int>(Player(), kLevel), 2);
            OverlaySetStatus("Caçada completa! Um item raro foi para o inventário");
        }
    }
    if (g_active.need && (g_active.species < 0 ? level >= g_active.level : Field<int>(victim, kSpecies) == g_active.species)) {
        if (++g_active.done >= g_active.need) {
            Coins(g_active.coins);
            RewardItem(Field<int>(Player(), kLevel), 1 + Random(2));
            char text[128];
            snprintf(text, sizeof(text), "Contrato cumprido! +%d moedas e um item no inventário", g_active.coins);
            OverlaySetStatus(text);
            g_active = Contract();
        }
        SaveContract();
    }
}

bool HuntNight(int* kills, int* goal) { *kills = g_nightKills; *goal = kNightGoal; return g_night; }
bool WanderingBoss(std::string* name, int* level, double* x, double* y) {
    if (!g_boss) return false;
    *name = SpeciesName(g_bossSpecies); *level = g_bossLevel; *x = g_bossX; *y = g_bossY;
    return true;
}

void InstallEvents() { InitializeCriticalSection(&g_cs); }

} // namespace cwe
