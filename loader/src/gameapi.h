// Cube World Expanded - what the newer modules share to talk to the running game
// (addresses explained in docs/cube-exe.md; virtual addresses with base 0x400000)
#pragma once
#include "common.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace cwe { namespace game {

inline ULONG_PTR Addr(ULONG_PTR va) { return va - 0x400000 + (ULONG_PTR)GetModuleHandleW(nullptr); }
template <typename T> inline T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

typedef void*(__thiscall * FindCreature_t)(void* world, const int64_t* id);
typedef float(__thiscall * CreatureFloat_t)(void* creature);
typedef void(__thiscall * World_t)(void* world);
typedef void(__thiscall * UiSound_t)(void* gc, int id);
typedef void(__thiscall * AddItem_t)(void* pages, const void* item, int tab);

// Creature fields
enum : unsigned {
    kId = 0x08, kPos = 0x10, kHostility = 0x60, kSpecies = 0x64, kAction = 0x68, kActionTime = 0x6C, kClass = 0x140,
    kLife = 0x16C, kLevel = 0x190, kXp = 0x194, kOwner = 0x198, kMainPet = 0x11C8, kPages = 0x11DC, kCoins = 0x1304,
};

inline void* Gc() { return GameControllerPtr(); }
inline void* World() { return (char*)Gc() + 0x2E4; }                       // only with Gc() != nullptr
inline void* Player() { void* gc = Gc(); return gc ? Field<void*>(gc, 0x8006D0) : nullptr; }
// In a world of our own (not on the title screen nor on a remote server).
inline bool InWorld() {
    void* p = Player();
    return p && Field<void*>(World(), 0xB8) == p && !Field<unsigned char>(World(), 0xB4) && MiniMapVisible();
}
inline void* Find(int64_t id) { return id ? ((FindCreature_t)Addr(0x42F000))(World(), &id) : nullptr; }
inline float MaxLife(void* creature) { return ((CreatureFloat_t)Addr(0x444DB0))(creature); }
inline double Coord(void* creature, int axis) { return (double)Field<int64_t>(creature, kPos + axis * 8) / 65536.0; }
inline double Distance(void* a, void* b) {
    double x = Coord(a, 0) - Coord(b, 0), y = Coord(a, 1) - Coord(b, 1);
    return sqrt(x * x + y * y);
}
inline double Distance2(double x, double y) { return hypot(Coord(Player(), 0) - x, Coord(Player(), 1) - y); }  // from the player
inline int Today() { return Field<int>(World(), 0x800160); }
inline void Sound(int id = 0x55) { ((UiSound_t)Addr(0x484320))(Gc(), id); }
inline int Seed() { return Field<int>(Gc(), 0x800A50); }
inline void GiveItem(const void* item) {
    ((AddItem_t)Addr(0x46EBE0))(&Field<char>(Player(), kPages), item, -1);
}

// Do not use inside the world update, which already holds the lock.
struct Lock {
    void* world;
    Lock() : world(World()) { ((World_t)Addr(0x601CB0))(world); }
    ~Lock() { ((World_t)Addr(0x601E90))(world); }
};

// Every creature of the world (std::map<id, Creature*> at world+4). Lock first.
template <typename F> inline void EachCreature(F f) {
    char* head = Field<char*>(World(), 4);
    char* stack[128];
    int n = 0;
    stack[n++] = Field<char*>(head, 4);
    while (n) {
        char* node = stack[--n];
        if (node[0x0D]) continue;  // nil
        void* c = Field<void*>(node, 0x18);
        if (n < 126) { stack[n++] = Field<char*>(node, 0); stack[n++] = Field<char*>(node, 8); }
        if (c) f(c);
    }
}

// Inventory stacks: f(int* count, unsigned char* item) -> false stops.
template <typename F> inline void EachStack(F f) {
    char** pages = &Field<char*>(Player(), kPages);
    if (!pages[0]) return;
    int count = (int)((pages[1] - pages[0]) / 12);
    for (int p = 0; p < count && p < 32; ++p) {
        auto page = (char**)(pages[0] + p * 12);
        for (char* s = page[0]; s + 0x11C <= page[1]; s += 0x11C)
            if (*(int*)s > 0 && !f((int*)s, (unsigned char*)s + 4)) return;
    }
}

}} // namespace cwe::game
