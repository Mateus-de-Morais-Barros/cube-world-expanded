// Cube World Expanded - attacks of the bosses that are announced on the ground
//
// The boss of a dungeon and the wandering one keep the AI of their species. From time to time they
// also mark an area, and what is still there when it fills up is hit:
//   slam: a circle around the boss    line: from the boss through the player    rain: several circles
// Who was inside a slam or a line and left in time makes the boss dizzy: it stops and takes twice
// the damage. With half of its life it calls two monsters, starts using the rain and gets faster.
//
// Hits need two lists that only exist inside the world update (0x60C510): the events for the
// client, its second parameter, and the changed zones, built at 0x60CD0B. The hook is there.
#include "spawns.h"
#include "gameui.h"
#include "imgui.h"
#include <vector>

namespace cwe {
using namespace game;

enum { kSlam, kLine, kRain };
struct Mark {
    int kind;
    double x, y, z, dx, dy, radius, length;   // line: direction, half width and length
    DWORD born, hit;
    float part;                               // of the life of who is hit
    bool inside;                              // the player, when it began
    float ring[33][3];                        // the edge on the ground; line: left and right in turns
    int points;
};
struct Fight { int64_t id; DWORD next, dizzy, called; bool half; int last; int64_t pull[2]; Mark marks[8]; int count; };
static Fight g_fights[2];

static unsigned Dice(unsigned n) { return (unsigned)EventsRandom((int)n); }
typedef void(__thiscall * PlayAt_t)(void* gc, int id, const void* pos, float volume, float pitch);
static void SoundAt(int id, void* creature, float volume, float pitch) { ((PlayAt_t)Addr(0x484350))(Gc(), id, &Field<char>(creature, kPos), volume, pitch); }

bool BossDizzy(int64_t id) {
    for (auto& f : g_fights) if (f.id && f.id == id) return f.dizzy && (int)(f.dizzy - GetTickCount()) > 0;
    return false;
}

static void Edge(Mark& m) {
    m.points = 0;
    auto add = [&](double x, double y) {
        float* p = m.ring[m.points++];
        double up = GroundAt(x, y, m.z) - 0.35 - m.z;
        if (fabs(up) > 2.5) up = 0.15;  // the top of a wall or the bottom of a pit
        p[0] = (float)(x - m.x); p[1] = (float)(y - m.y); p[2] = (float)up;
    };
    if (m.kind == kLine) {
        for (int i = 0; i < 16; ++i) {
            double along = m.length * i / 15;
            add(m.x + m.dx * along - m.dy * m.radius, m.y + m.dy * along + m.dx * m.radius);
            add(m.x + m.dx * along + m.dy * m.radius, m.y + m.dy * along - m.dx * m.radius);
        }
    } else for (int i = 0; i < 32; ++i) add(m.x + cos(i * 0.19635) * m.radius, m.y + sin(i * 0.19635) * m.radius);
}
static bool In(const Mark& m, void* c) {
    double x = Coord(c, 0) - m.x, y = Coord(c, 1) - m.y;
    if (fabs(Coord(c, 2) - m.z) > (m.kind == kLine ? 9 : 6)) return false;
    if (m.kind != kLine) return x * x + y * y < m.radius * m.radius;
    double along = x * m.dx + y * m.dy, side = -x * m.dy + y * m.dx;
    return along > -1 && along < m.length && fabs(side) < m.radius;
}
static void Put(Fight& f, int kind, double x, double y, double z, double radius, int wait, float part) {
    if (f.count >= 8) return;
    Mark& m = f.marks[f.count++];
    m = Mark();
    m.kind = kind; m.x = x; m.y = y; m.z = z; m.radius = radius; m.part = part;
    m.born = GetTickCount(); m.hit = m.born + (DWORD)wait;
}

static void Begin(Fight& f, void* boss, void* player) {
    double x = Coord(boss, 0), y = Coord(boss, 1), z = GroundAt(x, y, Coord(boss, 2) - 0.5);
    double px = Coord(player, 0), py = Coord(player, 1), pz = GroundAt(px, py, Coord(player, 2) - 0.5);
    double off = hypot(px - x, py - y);
    const int wait = f.half ? 1250 : 1500;
    int kind = off < 9 ? (Dice(3) ? kSlam : kLine) : kLine;
    if (f.half && Dice(5) < 2) kind = kRain;
    if (kind == f.last && kind != kSlam && off < 9) kind = kSlam;
    f.last = kind;
    f.count = 0;
    if (kind == kSlam) Put(f, kSlam, x, y, z, 5.0 + std::fmin(3.0, Field<float>(boss, 0x80)), wait, 0.34f);
    else if (kind == kLine) {
        Put(f, kLine, x, y, z, 2.2, wait, 0.30f);
        Mark& m = f.marks[0];
        m.dx = off > 0.1 ? (px - x) / off : 1; m.dy = off > 0.1 ? (py - y) / off : 0;
        m.length = std::fmin(24.0, std::fmax(14.0, off + 7));
    } else {
        Put(f, kRain, px, py, pz, 3.0, wait, 0.22f);
        for (int i = 1; i < 6; ++i) {
            double angle = i * 1.2566 + Dice(100) * 0.01, away = 4.5 + Dice(40) * 0.1, qx = px + cos(angle) * away, qy = py + sin(angle) * away;
            Put(f, kRain, qx, qy, GroundAt(qx, qy, pz), 2.7, wait + i * 220, 0.22f);
        }
    }
    for (int i = 0; i < f.count; ++i) { Edge(f.marks[i]); f.marks[i].inside = In(f.marks[i], player); }
    SoundAt(55, boss, 1.0f, 0.7f);
}

typedef void(__thiscall * ApplyHit_t)(void* world, void* hit, void* events, void* zones);
typedef void(__thiscall * PushHit_t)(void* events, void* hit);
static void Strike(void* world, void* events, void* zones, void* boss, void* who, const Mark& m) {
    unsigned char hit[0x48] = {};
    double x = Coord(who, 0) - m.x, y = Coord(who, 1) - m.y, off = hypot(x, y);
    if (m.kind == kLine) { x = m.dx; y = m.dy; off = 1; }
    int above = Field<int>(boss, kLevel) - Field<int>(Player(), kLevel);
    float level = 1 + 0.06f * (float)above;
    level = level < 0.5f ? 0.5f : level > 1.8f ? 1.8f : level;
    Field<int64_t>(hit, 0x00) = Field<int64_t>(boss, kId);
    Field<int64_t>(hit, 0x08) = Field<int64_t>(who, kId);
    Field<float>(hit, 0x10) = MaxLife(who) * m.part * level * (who == Player() ? 1.0f : 0.6f);
    memcpy(hit + 0x20, &Field<char>(who, kPos), 24);
    if (off > 0.1) { Field<float>(hit, 0x38) = (float)(x / off * 6); Field<float>(hit, 0x3C) = (float)(y / off * 6); }
    Field<float>(hit, 0x40) = 5;
    ((PushHit_t)Addr(0x486290))(events, hit);
    ((ApplyHit_t)Addr(0x595A60))(world, hit, events, zones);
}

static void Resolve(void* world, void* events, void* zones, Fight& f, int index, void* boss) {
    const Mark m = f.marks[index];
    void* player = Player();
    const int64_t mine = Field<int64_t>(player, kId);
    std::vector<int64_t> hurt;
    bool caught = false;
    EachCreature([&](void* c) {
        if (Field<float>(c, kLife) <= 0 || !In(m, c)) return;
        if (c == player) { caught = true; hurt.push_back(mine); }
        else if (Field<int64_t>(c, kOwner) == mine && Dice(2)) hurt.push_back(Field<int64_t>(c, kId));  // half of the time they jump away
    });
    SoundAt(m.kind == kRain ? 81 : 12, boss, 1.0f, m.kind == kRain ? 1.2f : 0.9f);
    if (m.kind != kRain && m.inside && !caught) {
        f.dizzy = (GetTickCount() + 4000) | 1;
        Field<int>(boss, 0x12C) = 4000;  // ms it cannot do anything
    }
    for (int64_t id : hurt) if (void* who = Find(id)) Strike(world, events, zones, boss, who, m);
}

// Two monsters of the place come to the boss; if none is left, two of those killed there.
static void CallHelp(Fight& f, void* boss) {
    int n = 0;
    const int64_t mine = Field<int64_t>(Player(), kId);
    auto known = [&](int64_t id) { return id == f.pull[0] || id == f.pull[1]; };
    f.pull[0] = f.pull[1] = 0;
    EachCreature([&](void* c) {
        double d = Distance(c, boss);
        if (n < 2 && c != boss && Field<unsigned char>(c, kHostility) == 1 && Field<float>(c, kLife) > 0 && d > 8 && d < 90 && Field<int64_t>(c, kOwner) != mine) f.pull[n++] = Field<int64_t>(c, kId);
    });
    const int zx = (int)Coord(boss, 0) >> 8, zy = (int)Coord(boss, 1) >> 8;
    if (void* zone = n < 2 ? ZoneAt(zx, zy) : nullptr)
        EachSpawn(zone, [&](char* s) {
            int64_t id = Field<int64_t>(s, 0x48);
            if (n < 2 && Field<int>(s, 0x28) == 1 && Field<int>(s, 0x38) > 0 && id != f.id && !known(id)) { Field<int>(s, 0x38) = 0; f.pull[n++] = id; }
        });
    f.called = GetTickCount();
    if (n) OverlaySetStatus("O chefe ficou furioso e pediu ajuda!");
    else OverlaySetStatus("O chefe ficou furioso!");
    SoundAt(43, boss, 1.0f, 0.8f);
}

static void Tick(void* world, void* events, void* zones) {
    void* player = Player();
    const int64_t ids[2] = { DungeonBossId(), WanderingBossId() };
    const DWORD now = GetTickCount();
    for (int n = 0; n < 2; ++n) {
        Fight& f = g_fights[n];
        if (f.id != ids[n]) { f = Fight(); f.id = ids[n]; }
        void* boss = f.id ? Find(f.id) : nullptr;
        if (!boss || Field<float>(boss, kLife) <= 0) { f.count = 0; continue; }
        const float life = Field<float>(boss, kLife) / MaxLife(boss);
        if (f.half && life > 0.95f) f.half = false;  // it recovered: a new fight
        for (int64_t& id : f.pull) {
            void* c = id ? Find(id) : nullptr;
            if (c && Field<float>(c, kLife) > 0) {
                double angle = Dice(628) * 0.01, x = Coord(boss, 0) + cos(angle) * 5, y = Coord(boss, 1) + sin(angle) * 5;
                Field<int64_t>(c, kPos) = (int64_t)(x * 65536.0);
                Field<int64_t>(c, kPos + 8) = (int64_t)(y * 65536.0);
                Field<int64_t>(c, kPos + 16) = (int64_t)((GroundAt(x, y, Coord(boss, 2)) + 1.5) * 65536.0);
                id = 0;
            } else if (now - f.called > 10000) id = 0;
        }
        for (int i = 0; i < f.count; ++i) {
            Mark& m = f.marks[i];
            if (m.hit && (int)(now - m.hit) >= 0) { Resolve(world, events, zones, f, i, boss); m.hit = 0; }
        }
        while (f.count && !f.marks[f.count - 1].hit) --f.count;
        if (!Cfg().bossAttacks || Field<float>(player, kLife) <= 0) { f.count = 0; continue; }
        const bool near_ = Distance(boss, player) < 26 && fabs(Coord(boss, 2) - Coord(player, 2)) < 14;
        if (!near_) { f.next = now + 2500; continue; }
        if (life > 0.999f && Distance(boss, player) > 14) { f.next = now + 2500; continue; }  // it has not noticed him
        if (!f.half && life < 0.5f) { f.half = true; CallHelp(f, boss); f.next = now + 2000; }
        if (!f.next) f.next = now + 2500;
        if (f.count || BossDizzy(f.id) || (int)(now - f.next) < 0) continue;
        Begin(f, boss, player);
        f.next = now + (f.half ? 4500 : 6500) + Dice(2000);
    }
}

typedef void*(__thiscall * NewZones_t)(void* zones);
static void* __fastcall Hook_NewZones(void* zones, void* /*edx*/) {
    void* r = ((NewZones_t)Addr(0x608F40))(zones);
    if (InWorld() && BossTickEvents()) Tick(World(), BossTickEvents(), zones);
    return r;
}

// ---------------------------------------------------------------- on the screen
void BossFightDraw() {
    if (!InWorld() || BigMapVisible()) return;
    auto dl = ImGui::GetBackgroundDrawList();
    const DWORD now = GetTickCount();
    for (auto& f : g_fights) {
        for (int i = 0; i < f.count; ++i) {
            const Mark& m = f.marks[i];
            if (!m.hit) continue;
            float t = (float)(now - m.born) / (float)(m.hit - m.born);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const ImU32 back = IM_COL32(230, 40, 20, 70), full = IM_COL32(255, 70, 20, 120), line = IM_COL32(255, 200, 60, 230);
            auto at = [&](float x, float y, float z, ImVec2* out) { return ScreenPoint(m.x + x, m.y + y, m.z + z, &out->x, &out->y); };
            if (m.kind == kLine) {
                for (int k = 0; k + 3 < m.points; k += 2) {
                    ImVec2 p[4];
                    bool ok = true;
                    for (int j = 0; j < 4; ++j) ok &= at(m.ring[k + j][0], m.ring[k + j][1], m.ring[k + j][2], &p[j]);
                    if (!ok) continue;
                    dl->AddQuadFilled(p[0], p[1], p[3], p[2], (float)k / 30 < t ? full : back);
                    dl->AddLine(p[0], p[2], line, 2); dl->AddLine(p[1], p[3], line, 2);
                }
                continue;
            }
            ImVec2 centre;
            if (!at(0, 0, 0.15f, &centre)) continue;
            for (int k = 0; k < m.points; ++k) {
                const float *a = m.ring[k], *b = m.ring[(k + 1) % m.points];
                ImVec2 p, q, s, u;
                if (!at(a[0], a[1], a[2], &p) || !at(b[0], b[1], b[2], &q)) continue;
                dl->AddTriangleFilled(centre, p, q, back);
                if (at(a[0] * t, a[1] * t, a[2] * t, &s) && at(b[0] * t, b[1] * t, b[2] * t, &u)) dl->AddTriangleFilled(centre, s, u, full);
                dl->AddLine(p, q, line, 2);
            }
        }
        if (!BossDizzy(f.id)) continue;
        void* boss = Find(f.id);
        ImVec2 p;
        if (boss && ScreenPoint(Coord(boss, 0), Coord(boss, 1), Coord(boss, 2) + Field<float>(boss, 0x88) + 1, &p.x, &p.y)) ui::Label(dl, p, ui::kGreen, "TONTO: dano em dobro!");
    }
}

void InstallBossFight() {
    bool ok = PatchCallSite(0x60CD0B, 0x608F40, (void*)Hook_NewZones);
    Log("Chefes: golpes avisados=%s", ok ? "ok" : "FALHOU");
}

} // namespace cwe
