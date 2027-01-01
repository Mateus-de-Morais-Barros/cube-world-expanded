// Cube World Expanded - creatures that fight for the player: spirits of the summoner, monsters
// raised by the necromancer and hired mercenaries; and the orders of the strategy mode
//
// They are made like the extra pets (CreateFollower in pets.cpp). The AI of a pet has two parts:
//   attack 0x42CB20: takes the heaviest entry of the owner's map of creatures it hit (+0x13AC)
//   follow 0x43ACE0: walks towards the owner (0x43AD19 finds it by id) and stops 4 blocks away
// To send one somewhere, both get a stand-in for the owner: a copy of the player with another
// position and with a map of our own, holding only the target of the order.
#include "spawns.h"
#include "gameui.h"
#include "imgui.h"
#include <vector>

namespace cwe {
using namespace game;

enum { kSpirit = 1, kRaised = 2, kMercenary = 3 };
struct Ally { int64_t id; int kind; DWORD until; int mercenary; bool hidden; };
static const int kMostAllies = 16;
static Ally g_allies[kMostAllies];

bool AllyId(int64_t id) {
    if (id) for (auto& a : g_allies) if (a.id == id) return true;
    return false;
}
static int CountOf(int kind) {
    int n = 0;
    for (auto& a : g_allies) n += a.id && a.kind == kind;
    return n;
}
static Ally* Free() {
    for (auto& a : g_allies) if (!a.id) return &a;
    return nullptr;
}

// ---------------------------------------------------------------- orders
struct Order { int64_t id; double x, y, z; int64_t target; };
static Order g_orders[24];
struct Node { Node *left, *parent, *right; char color, nil; short pad; int64_t key; float value; };  // MSVC std::map<int64, float>
struct Map { Node* head; int size; };
static Node g_head, g_entry;
static unsigned char g_double[0x1E60];
static void* g_following = nullptr;

static Order* OrderOf(int64_t id) {
    if (id) for (auto& o : g_orders) if (o.id == id) return &o;
    return nullptr;
}
bool HasOrder(int64_t id) { return OrderOf(id) != nullptr; }
void ClearOrder(int64_t id) { if (Order* o = OrderOf(id)) o->id = 0; }
void GiveOrder(int64_t id, double x, double y, double z, int64_t target) {
    Order* o = OrderOf(id);
    for (auto& f : g_orders) if (!o && !f.id) o = &f;
    if (!o) return;
    o->x = x; o->y = y; o->z = z; o->target = target;
    o->id = id;
}
static bool Hostile(void* c) { return c && Field<unsigned char>(c, kHostility) == 1 && Field<float>(c, kLife) > 0; }

static void* StandIn(void* creature, const Order& o, int64_t target) {
    memcpy(g_double, Player(), sizeof(g_double));
    Field<int64_t>(g_double, kPos) = (int64_t)(o.x * 65536.0);
    Field<int64_t>(g_double, kPos + 8) = (int64_t)(o.y * 65536.0);
    Field<int64_t>(g_double, kPos + 16) = (int64_t)(o.z * 65536.0);
    Field<unsigned char>(g_double, kAction) = 0;
    (void)creature;
    g_head.color = 1; g_head.nil = 1;
    g_head.left = g_head.parent = g_head.right = &g_head;
    if (target) {
        g_entry.left = g_entry.parent = g_entry.right = &g_head;
        g_entry.color = 1; g_entry.nil = 0;
        g_entry.key = target;
        g_entry.value = 1000.0f;
        g_head.left = g_head.parent = g_head.right = &g_entry;
    }
    Field<Node*>(g_double, 0x13AC) = &g_head;
    Field<int>(g_double, 0x13B0) = target ? 1 : 0;
    return g_double;
}

void* __cdecl AiOwner(void* creature, void* owner) {
    Order* o = OrderOf(Field<int64_t>(creature, kId));
    if (!o || owner != Player()) return owner;
    int64_t target = 0;
    if (o->target) {
        if (Hostile(Find(o->target))) target = o->target;
        else {  // done: stay where it is
            o->target = 0;
            o->x = Coord(creature, 0); o->y = Coord(creature, 1); o->z = Coord(creature, 2);
        }
    }
    double dx = Coord(creature, 0) - o->x, dy = Coord(creature, 1) - o->y;
    if (!target && dx * dx + dy * dy < 14 * 14) {  // in place: takes on whatever comes close
        double best = 16;
        EachCreature([&](void* c) {
            double d = Hostile(c) ? Distance(c, creature) : 1e9;
            if (d < best) { best = d; target = Field<int64_t>(c, kId); }
        });
    }
    return StandIn(creature, *o, target);
}

// ---------------------------------------------------------------- not on top of the player
// The follow behaviour goes straight to the player and stops 4 blocks away: everybody ends in the
// same place. While the player stands still each one takes a spot of its own, 3 to 7 blocks away,
// and now and then another one; walking, each one keeps to its side.
struct Spot { int64_t id; double angle, radius, best; DWORD until, gained; bool there; };
static Spot g_spots[24];
static Order g_goal;               // where the one being moved goes
static bool g_hasGoal = false;
static double g_lastX = 0, g_lastY = 0;
static DWORD g_moved = 0;

static void WatchPlayer(void* player) {  // every update
    double x = Coord(player, 0), y = Coord(player, 1);
    if (hypot(x - g_lastX, y - g_lastY) > 0.5) { g_lastX = x; g_lastY = y; g_moved = GetTickCount(); }
}
static bool TakesSpots(int64_t id) {
    if (AllyId(id)) return true;
    for (int i = 0; i < kPetSlots; ++i) if (id && PetSlotCreature(i) == id) return true;
    return false;
}
static double Turn(int n) { return EventsRandom(n) * 0.001; }
static void NewSpot(Spot& s, void* c, void* player, DWORD now) {
    // The widest gap between the others, seen from the player.
    double best = -1;
    for (int k = 0; k < 10; ++k) {
        double angle = Turn(6283), radius = 3.4 + Turn(3200), nearest = 99;
        double x = Coord(player, 0) + cos(angle) * radius, y = Coord(player, 1) + sin(angle) * radius;
        for (auto& o : g_spots) if (o.id && o.id != s.id) nearest = std::fmin(nearest, hypot(Coord(player, 0) + cos(o.angle) * o.radius - x, Coord(player, 1) + sin(o.angle) * o.radius - y));
        double value = std::fmin(nearest, 5.0) - 0.15 * hypot(Coord(c, 0) - x, Coord(c, 1) - y);
        if (fabs(GroundAt(x, y, Coord(player, 2) - 0.5) - Coord(player, 2)) > 3) value -= 6;  // a wall or a hole
        if (value > best || k == 0) { best = value; s.angle = angle; s.radius = radius; }
    }
    s.until = now + 9000 + (DWORD)EventsRandom(16000);
    s.there = false;
    s.best = 1e9;
    s.gained = now;
}
// Decides where the creature goes now; false = it stays where it is.
static bool Wander(void* c, void* player) {
    const DWORD now = GetTickCount();
    const int64_t id = Field<int64_t>(c, kId);
    Spot* s = nullptr;
    for (auto& o : g_spots) if (o.id == id) s = &o;
    if (!s) {
        for (auto& o : g_spots) if (!s && (!o.id || !Find(o.id))) s = &o;
        if (!s) s = &g_spots[0];
        *s = Spot();
        s->id = id;
        NewSpot(*s, c, player, now);
    }
    const double x = Coord(c, 0), y = Coord(c, 1), px = Coord(player, 0), py = Coord(player, 1), away = hypot(x - px, y - py);
    const bool still = now - g_moved > 900;
    if (still && (int)(now - s->until) > 0) NewSpot(*s, c, player, now);
    const double sx = px + cos(s->angle) * (still ? s->radius : 3.0), sy = py + sin(s->angle) * (still ? s->radius : 3.0), off = hypot(sx - x, sy - y);
    if (!still) s->there = false;
    // Stuck behind something for a while: shows up at its spot.
    if (off < s->best - 0.7 || off < 4) { s->best = off; s->gained = now; }
    if (away > 22 && now - s->gained > 5000) {
        Field<int64_t>(c, kPos) = (int64_t)(sx * 65536.0);
        Field<int64_t>(c, kPos + 8) = (int64_t)(sy * 65536.0);
        Field<int64_t>(c, kPos + 16) = (int64_t)((GroundAt(sx, sy, Coord(player, 2) - 0.5) + 1.5) * 65536.0);
        s->best = 1e9; s->gained = now;
        return false;
    }
    if (still && (off < 1.1 || (now - s->gained > 2500 && away > 2.5 && away < 7.5))) s->there = true;
    if (s->there && away > 2.2 && away < 8.5) return false;
    if (s->there) NewSpot(*s, c, player, now);
    if (!still && away < 4.5) return false;
    // The behaviour stops 4 blocks before its goal: put it that much beyond the spot.
    double beyond = still && off > 0.1 ? 3.7 / off : 0;
    g_goal = Order();
    g_goal.x = sx + (sx - x) * beyond; g_goal.y = sy + (sy - y) * beyond; g_goal.z = Coord(player, 2);
    return true;
}

typedef void*(__thiscall * FindNode_t)(void* map, void** out, const int64_t* id);
typedef bool(__thiscall * Follow_t)(void* behaviour, void* creature, void* world, int ms, void* a);
static Follow_t o_Follow = nullptr;
static bool __fastcall Hook_Follow(void* behaviour, void* /*edx*/, void* creature, void* world, int ms, void* a) {
    g_following = creature;
    void* player = Player();
    int64_t id = Field<int64_t>(creature, kId);
    if (player && creature != player && !OrderOf(id) && TakesSpots(id) && Field<int64_t>(creature, kOwner) == Field<int64_t>(player, kId)) {
        g_hasGoal = true;
        if (!Wander(creature, player)) { g_goal = Order(); g_goal.x = Coord(creature, 0); g_goal.y = Coord(creature, 1); g_goal.z = Coord(creature, 2); }
    }
    bool busy = o_Follow(behaviour, creature, world, ms, a);
    g_following = nullptr;
    g_hasGoal = false;
    return busy;
}
static void* __fastcall Hook_FollowWhom(void* map, void* /*edx*/, void** out, const int64_t* id) {
    void* r = ((FindNode_t)Addr(0x477D90))(map, out, id);
    Order* o = g_hasGoal ? &g_goal : g_following ? OrderOf(Field<int64_t>(g_following, kId)) : nullptr;
    if (!o || !Player() || *id != Field<int64_t>(Player(), kId)) return r;
    static struct { char pad[0x18]; void* creature; } node;
    Order go = *o;
    if (void* t = o->target ? Find(o->target) : nullptr) { go.x = Coord(t, 0); go.y = Coord(t, 1); go.z = Coord(t, 2); }
    node.creature = StandIn(g_following, go, 0);
    *out = &node;
    return r;
}

// ---------------------------------------------------------------- the hero on its own
// The game can already lead the player along a path: with 0x76B040 set, the keys are ignored and
// every frame (0x498085) the path search of the player goes on and its path is walked. Nothing in
// the game asks for a path, though. We run the two behaviours of the pets on the player: they
// walk straight when nothing is in the way and search a path (A*, 0x5A9F90) otherwise.
static bool g_heroLed = false, g_heroThere = false, g_heroNew = true;
struct AttackAi { DWORD table; int time; float range; int b, c; };   // as 0x42C550 builds it
struct FollowAi { DWORD table; int unused; int64_t owner; };         // as 0x43AB80
typedef void(__thiscall * ClearPath_t)(void* creature);

static void HeroTick(void* world, void* player) {
    int64_t me = Field<int64_t>(player, kId);
    Order* o = OrderOf(me);
    bool led = o && Field<float>(player, kLife) > 0;
    if (led != g_heroLed) {
        g_heroLed = led;
        g_heroNew = true;
        *(unsigned char*)Addr(0x76B040) = led ? 1 : 0;
        ((ClearPath_t)Addr(0x42EF10))(player);
    }
    static DWORD last = 0;
    DWORD now = GetTickCount();
    int ms = (int)(now - last);
    last = now;
    if (!led) return;
    if (ms > 100) ms = 100;
    if (ms < 1) ms = 1;
    if (StrategyOn()) {
        // As a pet of itself, so that AiOwner is asked for the target. Without the bag: the AI
        // would drink the potions in it.
        AttackAi ai = { (DWORD)Addr(0x6FD310), 0x4E20, 20.0f, 0, 0 };
        unsigned char side = Field<unsigned char>(player, kHostility);
        int64_t owner = Field<int64_t>(player, kOwner);
        void* bag = Field<void*>(player, kPages);
        Field<unsigned char>(player, kHostility) = 5;
        Field<int64_t>(player, kOwner) = me;
        Field<void*>(player, kPages) = Field<void*>(player, kPages + 4);
        bool busy = ((Follow_t)Addr(0x42CB20))(&ai, player, world, ms, nullptr);
        Field<void*>(player, kPages) = bag;
        Field<unsigned char>(player, kHostility) = side;
        Field<int64_t>(player, kOwner) = owner;
        if (busy) { g_heroNew = true; return; }
    }
    // Nothing to fight: walk to the point and then stand still, also when there is no way to get
    // closer. The follow behaviour alone keeps walking to and fro 3 to 4 blocks from the point.
    double x = Coord(player, 0), y = Coord(player, 1), off = hypot(x - o->x, y - o->y);
    static double goalX, goalY, nearest, fromX, fromY;
    static DWORD gained = 0, sample = 0;
    if (g_heroNew || goalX != o->x || goalY != o->y) {
        g_heroNew = g_heroThere = false;
        goalX = o->x; goalY = o->y; nearest = off; fromX = x; fromY = y; gained = sample = now;
    }
    if (o->target) gained = sample = now;
    else if (g_heroThere) return;
    if (off < nearest - 0.5) { nearest = off; gained = now; }
    bool stop = !o->target && (off < 1.4 || (off < 6 && now - gained > 500) || now - gained > 10000);
    if (now - sample > 4000) {
        if (now - gained > 4000 && hypot(x - fromX, y - fromY) < 5) stop = true;
        fromX = x; fromY = y; sample = now;
    }
    if (stop && !o->target) { g_heroThere = true; ((ClearPath_t)Addr(0x42EF10))(player); return; }
    FollowAi ai = { (DWORD)Addr(0x6FD868), 0, me };
    // It stops some 4 blocks before whom it follows (and overshoots at the speed of the hero): for
    // the last steps, follow someone a little beyond the point.
    Order real = *o;
    if (!o->target && off < 8 && off > 0.1) { o->x += (o->x - x) / off * 4; o->y += (o->y - y) / off * 4; }
    Hook_Follow(&ai, nullptr, player, world, ms, nullptr);
    o->x = real.x; o->y = real.y;
}

typedef unsigned char*(__thiscall * GetBlock_t)(void* world, int x, int y, int z, void* zone);
bool SolidBlock(int x, int y, int z) {
    unsigned char* b = ((GetBlock_t)Addr(0x42F7E0))(World(), x, y, z, nullptr);
    return b && (b[3] & 0x1F) != 0;
}
static int Kind(int x, int y, int z) {
    unsigned char* b = ((GetBlock_t)Addr(0x42F7E0))(World(), x, y, z, nullptr);
    return b ? b[3] & 0x1F : 0;
}
static bool Terrain(int x, int y, int z) {  // solid, but not leaves (8, 11)
    int kind = Kind(x, y, z);
    return kind && kind != 8 && kind != 11;
}
double GroundAt(double x, double y, double z) {  // the surface closest to one block under that height
    int bx = (int)floor(x), by = (int)floor(y), bz = (int)floor(z);
    if (Kind(bx, by, bz) == 7) return z - 1;  // inside a trunk: the same height as before it
    for (int i = 0; i < 60; ++i)
        for (int s = -1; s <= 1; s += 2) {
            int k = bz + s * i;
            if (Terrain(bx, by, k - 1) && !Terrain(bx, by, k) && !Terrain(bx, by, k + 1)) return k + 0.5;
        }
    return z;
}

bool RockAbove(double x, double y, double z) {
    for (int i = 3; i < 60; ++i) {
        int kind = Kind((int)floor(x), (int)floor(y), (int)floor(z) + i);
        if (kind && kind != 7 && kind != 8 && kind != 11) return true;
    }
    return false;
}

// ---------------------------------------------------------------- mercenaries
// met != 0: a traveller found in the world, with its own looks and equipment (a copy of creature
// +0x10..+0x1178, plain data, kept in cwe\travelers\<seed>.dat). It is the id it had in world `world`.
static const int kCopied = 0x1168;
struct Mercenary { bool used; int job, species, seed; DWORD back; int64_t met; int world; char name[16]; std::vector<unsigned char> looks; bool joining, fallen; };  // fallen: in a dungeon, until the player dies, wins or leaves
static Mercenary g_mercs[kMercenaries];
static char g_name[17] = "";
static int g_seed = 0;
static void* g_player = nullptr;
static const char* const kJobs[] = { "Guerreiro", "Arqueiro", "Mago", "Ladino" };

static std::wstring FilePath() { return CweDir() + L"mercenaries.txt"; }
static void SaveMercs() {  // one line per mercenary: character|job species look
    std::vector<std::string> others;
    char line[160];
    std::string mine = std::string(g_name) + "|";
    if (FILE* f = _wfopen(FilePath().c_str(), L"r")) {
        while (fgets(line, sizeof(line), f)) if (strncmp(line, mine.c_str(), mine.size()) != 0) others.push_back(line);
        fclose(f);
    }
    FILE* f = _wfopen(FilePath().c_str(), L"w");
    if (!f) return;
    for (auto& s : others) fputs(s.c_str(), f);
    for (auto& m : g_mercs) if (m.used) fprintf(f, "%s%d %d %d %lld %d %s\n", mine.c_str(), m.job, m.species, m.seed, (long long)m.met, m.world, m.name);
    fclose(f);
}
static std::wstring LooksPath(int seed) {
    CreateDirectoryW((CweDir() + L"travelers").c_str(), nullptr);
    return CweDir() + L"travelers\\" + std::to_wstring(seed) + L".dat";
}
static bool LoadLooks(Mercenary& m) {
    m.looks.resize(kCopied);
    FILE* f = _wfopen(LooksPath(m.seed).c_str(), L"rb");
    if (!f) return false;
    bool ok = fread(m.looks.data(), 1, kCopied, f) == (size_t)kCopied;
    fclose(f);
    return ok;
}
static void LoadMercs() {
    for (auto& m : g_mercs) m = Mercenary();
    FILE* f = _wfopen(FilePath().c_str(), L"r");
    if (!f) return;
    char line[160];
    std::string mine = std::string(g_name) + "|";
    int n = 0;
    while (n < kMercenaries && fgets(line, sizeof(line), f)) {
        Mercenary m = {};
        long long met = 0;
        if (strncmp(line, mine.c_str(), mine.size()) != 0 || sscanf(line + mine.size(), "%d %d %d %lld %d %15s", &m.job, &m.species, &m.seed, &met, &m.world, m.name) < 3) continue;
        m.met = met;
        if (m.job < 0 || m.job > 3) continue;
        if (m.met && !LoadLooks(m)) { m.met = 0; m.name[0] = 0; }  // its file is gone: an ordinary one
        m.used = true;
        g_mercs[n++] = m;
    }
    fclose(f);
}

static void Equip(void* c, unsigned slot, int type, int subtype, int material, int level, int seed) {
    unsigned char* item = &Field<unsigned char>(c, slot);
    memset(item, 0, 0x118);
    item[0] = (unsigned char)type; item[1] = (unsigned char)subtype; item[0x0C] = 1; item[0x0D] = (unsigned char)material;
    *(int*)(item + 4) = seed;
    *(short*)(item + 0x10) = (short)level;
}
typedef void(__cdecl * Appearance_t)(int* species, void* look, int flag);
static void PrepareMerc(void* c, void* data) {
    auto& m = *(Mercenary*)data;
    int level = Field<int>(Player(), kLevel);
    if (m.met) {
        int64_t home = Field<int64_t>(c, 0x1B0);  // zone it belongs to: none
        unsigned char here[24];
        memcpy(here, &Field<char>(c, kPos), 24);
        memcpy(&Field<char>(c, 0x10), m.looks.data(), kCopied);
        if (!m.joining) memcpy(&Field<char>(c, kPos), here, 24);
        Field<int64_t>(c, 0x1B0) = home;
        memset(&Field<char>(c, 0x34), 0, 0x24);  // speed, acceleration
        Field<unsigned char>(c, kAction) = 0;
        Field<int>(c, kActionTime) = 0;
        memset(&Field<char>(c, 0x124), 0, 0x1C);  // flags, stun, effects
        Field<int>(c, kLevel) = level;
        for (int i = 0; i < 9; ++i) {
            unsigned char* item = &Field<unsigned char>(c, 0x418 + i * 0x118);
            if (item[0]) *(short*)(item + 0x10) = (short)level;
        }
        snprintf(&Field<char>(c, 0x1168), 16, "%s", m.name);
        return;
    }
    Field<int>(c, kSpecies) = m.species;
    Field<int>(c, kLevel) = level;
    GameSeed((unsigned)m.seed);  // the same face every time
    ((Appearance_t)Addr(0x43F7C0))(&Field<int>(c, kSpecies), &Field<char>(c, 0x78), 0);
    Field<unsigned char>(c, kClass) = (unsigned char)(m.job + 1);
    static const int cloth[] = { 1, 26, 25, 27 };  // iron, linen, silk, cotton
    Equip(c, 0x530, 4, 0, cloth[m.job], level, m.seed);
    Equip(c, 0x648, 6, 0, cloth[m.job], level, m.seed);
    Equip(c, 0x760, 5, 0, cloth[m.job], level, m.seed);
    Equip(c, 0x878, 7, 0, cloth[m.job], level, m.seed);
    if (m.job == 0) Equip(c, 0xAA8, 3, 15, 1, level, m.seed);       // greatsword
    else if (m.job == 1) Equip(c, 0x990, 3, 6, 2, level, m.seed);   // bow
    else if (m.job == 2) Equip(c, 0xAA8, 3, 10, 2, level, m.seed);  // staff
    else { Equip(c, 0xAA8, 3, 3, 1, level, m.seed); Equip(c, 0x990, 3, 3, 1, level, m.seed); }  // daggers
    snprintf(&Field<char>(c, 0x1168), 16, "%s", kJobs[m.job]);
}

const char* MercenaryName(int i) { return g_mercs[i].name; }
int MercenaryPrice(bool company) { return (75 + 30 * Field<int>(Player(), kLevel)) * (company ? 3 : 1); }
const char* MercenaryJob(int job) { return kJobs[job & 3]; }
bool MercenaryAt(int i, int* job, float* life, float* maxLife, int* seconds) {
    auto& m = g_mercs[i];
    if (!m.used) return false;
    *job = m.job; *life = *maxLife = 0; *seconds = 0;
    int left = (int)(m.back - GetTickCount());
    if (m.back && left > 0) *seconds = left / 1000 + 1;
    if (m.fallen) *seconds = -1;
    for (auto& a : g_allies)
        if (a.id && a.kind == kMercenary && a.mercenary == i)
            if (void* c = Find(a.id)) { *life = Field<float>(c, kLife); *maxLife = MaxLife(c); }
    return true;
}
// ---------------------------------------------------------------- travellers met in the world
static const char* const kNames[] = { "Brann", "Tilda", "Orin", "Maeva", "Garrik", "Lyra", "Torvan", "Isolda", "Kael", "Nerina", "Dorian", "Freya",
                                      "Ulric", "Selma", "Hakon", "Brisa", "Alaric", "Runa", "Corvin", "Elga", "Tarik", "Vesna", "Jorund", "Mirela" };
static int64_t g_talking = 0;
static bool g_company = false;  // it travels in a group
static bool Traveler(void* c) {
    if (!c || Field<unsigned char>(c, kHostility) != 3 || Field<float>(c, kLife) <= 0) return false;
    int job = Field<unsigned char>(c, kClass);
    return job >= 1 && job <= 4;
}
static const char* NameOf(void* c) {  // the peoples come in pairs of species, male and female, and so do the names
    unsigned pair = (unsigned)((uint64_t)Field<int64_t>(c, kId) * 2654435761u >> 7) % (sizeof(kNames) / sizeof(kNames[0]) / 2);
    return kNames[pair * 2 + (Field<int>(c, kSpecies) & 1)];
}

static void Recruit(void* c) {  // world locked
    int free = -1;
    for (int i = kMercenaries - 1; i >= 0; --i) if (!g_mercs[i].used) free = i;
    int price = MercenaryPrice(g_company);
    int& coins = Field<int>(Player(), kCoins);
    if (free < 0 || coins < price) return;
    Mercenary m = {};
    m.used = true;
    m.job = Field<unsigned char>(c, kClass) - 1;
    m.species = Field<int>(c, kSpecies);
    m.seed = (int)(GetTickCount() & 0x7FFFFFFF);
    m.met = Field<int64_t>(c, kId);
    m.world = Seed();
    snprintf(m.name, sizeof(m.name), "%s", NameOf(c));
    m.looks.assign(&Field<unsigned char>(c, 0x10), &Field<unsigned char>(c, 0x10) + kCopied);
    FILE* f = _wfopen(LooksPath(m.seed).c_str(), L"wb");
    if (!f) { OverlaySetStatus("Não consegui salvar o viajante"); return; }
    fwrite(m.looks.data(), 1, kCopied, f);
    fclose(f);
    m.joining = true;  // shows up where the traveller was
    coins -= price;
    g_mercs[free] = m;
    SaveMercs();
    char text[128];
    snprintf(text, sizeof(text), "%s (%s) entrou para o grupo!", m.name, kJobs[m.job]);
    OverlaySetStatus(text);
    Log("Aliados: viajante %s contratado (especie %d, classe %d)", m.name, m.species, m.job + 1);
}

static void TravelerDialog() {
    Lock lock;
    void* c = Find(g_talking);
    if (!Traveler(c) || Distance(c, Player()) > 20) { CloseMenu(); return; }
    int job = Field<unsigned char>(c, kClass) - 1, price = MercenaryPrice(g_company), used = 0;
    for (auto& m : g_mercs) used += m.used;
    ui::Text(ui::kCyan, "%s, viajante", NameOf(c));
    ui::Text(ui::kWhite, "%s, nível %d", kJobs[job], Field<int>(c, kLevel));
    ui::Note(g_company ? "\"Já tenho companhia. Para eu deixar o meu grupo, o pagamento tem que valer a pena.\"" : "\"Estou viajando sem companhia. Por um preço justo, eu vou com você.\"");
    ui::Note("Entra com a aparência e o equipamento que tem agora e acompanha o seu nível. Se cair, volta em 60 segundos. Em uma masmorra, só volta quando você morrer, vencer ou sair.");
    if (used >= kMercenaries) ui::Text(ui::kRed, "O grupo já está completo. Dispense alguém no menu da equipe (%s).", Cfg().teamKey.c_str());
    else if (Field<int>(Player(), kCoins) < price) ui::Text(ui::kRed, "Custa %d moedas. Faltam %d.", price, price - Field<int>(Player(), kCoins));
    else {
        char label[64];
        snprintf(label, sizeof(label), "Contratar (%d moedas)", price);
        if (ui::Button(label)) { Recruit(c); Sound(); CloseMenu(); }
    }
}

// Called when the player talks to somebody. The masters of the cities are left to trainer.cpp.
bool TravelerTalk(void* c) {
    Lock lock;
    if (!Traveler(c) || AllyId(Field<int64_t>(c, kId))) return false;
    for (auto& p : PlacesAround(Coord(c, 0), Coord(c, 1), 1))
        if (p.type == 1 && hypot(p.x - Coord(c, 0), p.y - Coord(c, 1)) < p.radius) return false;
    int company = 0;
    EachCreature([&](void* o) { if (o != c && Traveler(o) && Distance(o, c) < 30) ++company; });
    g_company = company > 0;
    g_talking = Field<int64_t>(c, kId);
    OpenDialog(TravelerDialog);
    return true;
}

void DismissMercenary(int i) {
    if (g_mercs[i].met) DeleteFileW(LooksPath(g_mercs[i].seed).c_str());
    g_mercs[i].used = false;  // its creature leaves on the next update
    g_mercs[i].name[0] = 0;
    SaveMercs();
}

// ---------------------------------------------------------------- summoner and necromancer
static int g_cooldown = 0;  // tick count when the power is ready again
static bool g_summon = false;
struct Corpse { unsigned char data[0x1168]; DWORD at; };  // creature +0x10..+0x1178, plain data
static std::vector<Corpse*> g_corpses;

bool RaisedId(int64_t id) {
    if (id) for (auto& a : g_allies) if (a.id == id && a.kind == kRaised) return true;
    return false;
}

// Position of each raised one and how much of its time is left, for the mark on the screen.
int RaisedList(RaisedOne* out, int room) {
    int n = 0;
    for (auto& a : g_allies) {
        if (!a.id || a.kind != kRaised || n >= room) continue;
        void* c = Find(a.id);
        if (!c || Field<float>(c, kLife) <= 0) continue;
        int left = (int)(a.until - GetTickCount());
        out[n++] = { Coord(c, 0), Coord(c, 1), Coord(c, 2), Field<float>(c, 0x80), Field<float>(c, 0x88), left > 0 ? left / 1000 + 1 : 0 };
    }
    return n;
}

int MostSpirits() { int n = 2 + Field<int>(Player(), kLevel) / 10; return n > 5 ? 5 : n; }
int MostRaised() { int n = 2 + Field<int>(Player(), kLevel) / 8; return n > 6 ? 6 : n; }

struct SpiritFrom { int species, level; };
static void PrepareSpirit(void* c, void* data) {
    auto& f = *(SpiritFrom*)data;
    Field<int>(c, kSpecies) = f.species;
    Field<int>(c, kLevel) = f.level;
    ((Appearance_t)Addr(0x43F7C0))(&Field<int>(c, kSpecies), &Field<char>(c, 0x78), 0);
    for (int i = 0; i < 3; ++i) Field<float>(c, 0x80 + i * 4) *= 0.8f;
    snprintf(&Field<char>(c, 0x1168), 16, "Espirito");
}
static void PrepareRaised(void* c, void* data) {
    auto& corpse = *(Corpse*)data;
    memcpy(&Field<char>(c, 0x10), corpse.data, sizeof(corpse.data));
    Field<int64_t>(c, kPos + 16) += 65536;
    memset(&Field<char>(c, 0x34), 0, 0x24);                  // speed, acceleration
    Field<unsigned char>(c, kAction) = 0;
    Field<int>(c, kActionTime) = 0;
    memset(&Field<char>(c, 0x124), 0, 0x1C);                 // flags, stun, effects
    for (int i = 0; i < 3; ++i) Field<float>(c, 0x80 + i * 4) *= 0.9f;
    Field<unsigned char>(c, 0x7A) = 60; Field<unsigned char>(c, 0x7B) = 200; Field<unsigned char>(c, 0x7C) = 120;  // hair
    snprintf(&Field<char>(c, 0x1168), 16, "Erguido");
}

static void Summon(void* world, void* player) {
    // The spirits copy the pets of the player, the main one first.
    std::vector<SpiritFrom> from;
    int level = Field<int>(player, kLevel);
    if (void* pet = Find(Field<int64_t>(player, kMainPet))) from.push_back({ Field<int>(pet, kSpecies), level });
    for (int i = 0; i < kPetSlots; ++i) if (void* pet = Find(PetSlotCreature(i))) from.push_back({ Field<int>(pet, kSpecies), level });
    if (from.empty()) from.push_back({ 19, level });
    int n = MostSpirits();
    for (int i = 0; i < n; ++i) {
        Ally* a = Free();
        if (!a) break;
        Ally next = {};
        void* c = CreateFollower(world, player, PrepareSpirit, &from[(size_t)i % from.size()], &next.id);
        if (!c) break;
        next.kind = kSpirit;
        next.until = (GetTickCount() + 60000) | 1;
        *a = next;
        double angle = 6.2832 * i / n;
        Field<int64_t>(c, kPos) += (int64_t)(cos(angle) * 3 * 65536);
        Field<int64_t>(c, kPos + 8) += (int64_t)(sin(angle) * 3 * 65536);
    }
}

void PathPower() {  // the key of the path
    if (!InWorld() || Field<float>(Player(), kLife) <= 0) return;
    int left = g_cooldown - (int)GetTickCount();
    if (Cfg().path == 0) return;
    if (g_cooldown && left > 0) {
        char text[64];
        snprintf(text, sizeof(text), "Pronto de novo em %d s", left / 1000 + 1);
        OverlaySetStatus(text);
        return;
    }
    if (Cfg().path == 1) {
        g_summon = true;
        g_cooldown = (int)GetTickCount() + 75000;
    } else {
        // Gives back the raised ones for life.
        int n = 0;
        { Lock lock; for (auto& a : g_allies) if (a.id && a.kind == kRaised) { DismissFollower(World(), a.id); a.id = 0; ++n; } }
        if (!n) { OverlaySetStatus("Nenhum erguido para consumir"); return; }
        float& life = Field<float>(Player(), kLife);
        float most = MaxLife(Player());
        life += most * 0.15f * n;
        if (life > most) life = most;
        g_cooldown = (int)GetTickCount() + 5000;
        char text[96];
        snprintf(text, sizeof(text), "%d erguido%s devolvido%s: vida recuperada", n, n > 1 ? "s" : "", n > 1 ? "s" : "");
        OverlaySetStatus(text);
    }
    Sound();
}
bool PathStatus(int* count, int* most, int* cooldown) {
    if (!Cfg().path || !InWorld()) return false;
    *count = CountOf(Cfg().path == 1 ? kSpirit : kRaised);
    *most = Cfg().path == 1 ? MostSpirits() : MostRaised();
    int left = g_cooldown ? g_cooldown - (int)GetTickCount() : 0;
    *cooldown = left > 0 ? left / 1000 + 1 : 0;
    return true;
}

void AlliesKill(void* victim) {  // inside the world update
    if (Cfg().path != 2 || CountOf(kRaised) + (int)g_corpses.size() >= MostRaised() || g_corpses.size() > 4) return;
    auto c = new Corpse;
    memcpy(c->data, &Field<char>(victim, 0x10), sizeof(c->data));
    c->at = GetTickCount();
    g_corpses.push_back(c);
}

// Damage given and taken by the player's creatures.
float AllyAttack() { return Cfg().path == 1 ? 1.5f : 1.0f; }
float AllyDefense() { return Cfg().path == 1 ? 0.65f : 1.0f; }

// ---------------------------------------------------------------- every update
void AlliesBeforeTick(void* world) {
    void* player = Player();
    if (!player || Field<void*>(world, 0xB8) != player || Field<unsigned char>(world, 0xB4)) {
        memset(g_allies, 0, sizeof(g_allies));
        memset(g_orders, 0, sizeof(g_orders));
        g_player = nullptr;
        return;
    }
    if (g_player != player || g_seed != Seed() || strncmp(g_name, &Field<char>(player, 0x1168), 16) != 0) {
        g_player = player;
        g_seed = Seed();
        memcpy(g_name, &Field<char>(player, 0x1168), 16);
        memset(g_allies, 0, sizeof(g_allies));
        memset(g_orders, 0, sizeof(g_orders));
        for (auto c : g_corpses) delete c;
        g_corpses.clear();
        g_cooldown = 0;
        g_heroLed = false;
        *(unsigned char*)Addr(0x76B040) = 0;
        LoadMercs();
    }
    HeroTick(world, player);
    WatchPlayer(player);
    if (!MiniMapVisible()) return;
    DWORD now = GetTickCount();
    bool alive = Field<float>(player, kLife) > 0;
    // Without the main pet the game would adopt one of ours: hide the owner (see PetsBeforeTick).
    bool hide = Field<unsigned char>(player, 0x1020) == 0x13 && !Find(Field<int64_t>(player, kMainPet));
    for (auto& a : g_allies) {
        if (!a.id) continue;
        if (Field<int64_t>(player, kMainPet) == a.id) Field<int64_t>(player, kMainPet) = 0;
        void* c = Find(a.id);
        bool dead = !c || Field<float>(c, kLife) <= 0;
        bool over = a.until && (int)(now - a.until) >= 0;
        if (a.kind == kMercenary && !g_mercs[a.mercenary].used) over = true;
        if (a.kind == kSpirit && Cfg().path != 1) over = true;
        if (a.kind == kRaised && Cfg().path != 2) over = true;
        if (dead || over) {
            if (c) DismissFollower(world, a.id);
            if (c && dead && a.kind == kMercenary) {
                Mercenary& m = g_mercs[a.mercenary];
                if (DungeonFighting()) { m.fallen = true; OverlaySetStatus(((*m.name ? std::string(m.name) : std::string(kJobs[m.job])) + " caiu. Só volta quando você morrer, vencer ou sair").c_str()); }
                else m.back = (now + 60000) | 1;
            }
            ClearOrder(a.id);
            a = Ally();
            continue;
        }
        if (hide != a.hidden) { Field<int64_t>(c, kOwner) = hide ? 0 : Field<int64_t>(player, kId); a.hidden = hide; }
        if (!HasOrder(a.id) && alive && Distance(c, player) > 80) memcpy(&Field<char>(c, kPos), &Field<char>(player, kPos), 24);
    }
    for (auto& o : g_orders) if (o.id && !Find(o.id)) o.id = 0;
    static DWORD looked = 0;
    if (now - looked > 500) {  // the traveller itself leaves the road, today and any other day
        looked = now;
        for (auto& m : g_mercs) if (m.used && m.met && m.world == Seed() && Find(m.met)) RemoveSpawn(m.met);
    }
    // Out of the dungeon, or back from death: the ones who fell there return with the player.
    static bool died = false;
    if (!alive) died = true;
    else if (died || !DungeonFighting()) {
        for (auto& m : g_mercs) if (m.used && (m.fallen || (died && m.back))) { m.fallen = false; m.back = (now + 1500) | 1; }
        died = false;
    }
    if (!alive || hide) return;

    if (g_summon) { g_summon = false; Summon(world, player); }
    for (size_t i = 0; i < g_corpses.size();) {
        Corpse* corpse = g_corpses[i];
        if (now - corpse->at < 1500) { ++i; continue; }
        g_corpses.erase(g_corpses.begin() + (int)i);
        Ally* a = Free();
        if (a && Cfg().path == 2) {
            Ally next = {};
            if (CreateFollower(world, player, PrepareRaised, corpse, &next.id)) {
                next.kind = kRaised;
                next.until = (now + 90000) | 1;
                *a = next;
            }
        }
        delete corpse;
    }
    for (int i = 0; i < kMercenaries; ++i) {
        auto& m = g_mercs[i];
        if (!m.used || m.fallen || (m.back && (int)(now - m.back) < 0)) continue;
        bool here = false;
        for (auto& a : g_allies) here |= a.id && a.kind == kMercenary && a.mercenary == i;
        Ally* a = here ? nullptr : Free();
        if (!a) continue;
        Ally next = {};
        void* c = CreateFollower(world, player, PrepareMerc, &m, &next.id);
        if (!c) continue;
        next.kind = kMercenary; next.mercenary = i;
        m.joining = false;
        m.back = 0;
        *a = next;
        Field<unsigned char>(c, kClass) = (unsigned char)(m.job + 1);
        Log("Aliados: %s (especie %d, nivel %d)", kJobs[m.job], m.species, Field<int>(c, kLevel));
    }
}

void InstallAllies() {
    auto code = (unsigned char*)Addr(0x43ACE0);
    static const unsigned char expected[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
    bool ok = memcmp(code, expected, 6) == 0 && PatchCallSite(0x43AD19, 0x477D90, (void*)Hook_FollowWhom);
    auto t = ok ? (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE) : nullptr;
    DWORD old;
    if (t && VirtualProtect(code, 6, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(t, code, 6);
        t[6] = 0xE9;
        int back = (int)((code + 6) - (t + 11)), to = (int)((ULONG_PTR)(void*)Hook_Follow - (ULONG_PTR)(code + 5));
        memcpy(t + 7, &back, 4);
        o_Follow = (Follow_t)(void*)t;
        code[0] = 0xE9;
        memcpy(code + 1, &to, 4);
        code[5] = 0x90;
        VirtualProtect(code, 6, old, &old);
        FlushInstructionCache(GetCurrentProcess(), code, 6);
    } else ok = false;
    Log("Aliados: ordens=%s", ok ? "ok" : "FALHOU");
}

} // namespace cwe
