// Cube World Expanded - the list a zone keeps of what lives in it
//
// zone+0x18 is a vector of SpawnData*: +0x10 position, +0x28 hostility, +0x2C species, +0x34 level,
// +0x48 id. The world update (0x60FBAB) creates the ones close to the player that are missing,
// except the ones killed not long ago: +0x38 = ms left (a death sets 20 minutes) and +0x3C = day of
// the death; the next day they are back anyway.
#pragma once
#include "gameapi.h"

namespace cwe { namespace game {

typedef void*(__thiscall * ZoneAt_t)(void* world, int zoneX, int zoneY);
inline void* ZoneAt(int zoneX, int zoneY) { return ((ZoneAt_t)Addr(0x434D10))(World(), zoneX, zoneY); }

template <typename F> inline void EachSpawn(void* zone, F f) {
    char **first = Field<char**>(zone, 0x18), **last = Field<char**>(zone, 0x1C);
    for (; first && first < last; ++first) if (*first) f(*first);
}
// Takes a creature that belongs to a zone out of the world until the next day. World locked.
inline void RemoveSpawn(int64_t id) {
    if (id <= 0) return;
    void* zone = ZoneAt((int)((id >> 8) & 0xFFFF), (int)(id >> 24));
    if (zone) EachSpawn(zone, [&](char* s) { if (Field<int64_t>(s, 0x48) == id) { Field<int>(s, 0x38) = 0x7FFFFFFF; Field<int>(s, 0x3C) = Today(); } });
    void* c = Find(id);
    if (c && Field<float>(c, kLife) > 0) DismissFollower(World(), id);
}

}} // namespace cwe::game
