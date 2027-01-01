// Cube World Expanded - difficulty and mount energy
//
//   * monster health: 0x444DB0 is Creature::MaxHP (thiscall -> float). It is used when a monster
//     is created, by its life bar and by healing, so scaling it keeps everything consistent.
//   * monster damage: 0x595A60(world, hit, events, float) applies a hit. The world where the
//     monsters live forwards hits on players to the player's own world (world+0xB8 = local
//     player), which applies them there; only that second step is scaled.
//     hit: +0x00 int64 attacker id, +0x08 int64 target id, +0x10 float amount.
//   * loot: 0x59B180(world, creature, float) rolls and drops the items of a dead creature.
//
// Creature: +0x08 int64 id, +0x60 hostility (0 player, 1 hostile, 5 pet), +0x1198 mount energy.
#include "common.h"
#include <cstdint>
#include <cstring>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }
template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

typedef float(__thiscall * MaxHp_t)(void* creature);
typedef void(__thiscall * ApplyHit_t)(void* world, void* hit, void* events, DWORD value);
typedef void(__thiscall * Drop_t)(void* world, void* creature, DWORD value);
static MaxHp_t o_MaxHp = nullptr;
static ApplyHit_t o_ApplyHit = nullptr;

// Jumps from the start of a function to `hook`; returns a copy of the first instructions
// followed by a jump back (nullptr if the code is not the expected one). `size` must cover
// whole instructions without relative addresses.
static void* Detour(ULONG_PTR va, const unsigned char* expected, int size, void* hook) {
    auto code = (unsigned char*)Addr(va);
    if (size < 5 || memcmp(code, expected, size) != 0) return nullptr;
    auto copy = (unsigned char*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!copy) return nullptr;
    memcpy(copy, code, size);
    copy[size] = 0xE9;
    int rel = (int)((ULONG_PTR)(code + size) - (ULONG_PTR)(copy + size + 5));
    memcpy(copy + size + 1, &rel, 4);
    DWORD old;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    // Set before the jump exists: another thread may already be running the game.
    rel = (int)((ULONG_PTR)hook - ((ULONG_PTR)code + 5));
    if (va == 0x444DB0) o_MaxHp = (MaxHp_t)copy; else o_ApplyHit = (ApplyHit_t)copy;
    code[0] = 0xE9;
    memcpy(code + 1, &rel, 4);
    VirtualProtect(code, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return copy;
}

static float __fastcall CweMaxHp(void* creature, void* /*edx*/) {
    float hp = o_MaxHp(creature);
    return Field<unsigned char>(creature, 0x60) == 1 ? hp * Cfg().mobHealth : hp;
}

// Pets choose their target in the owner's list of creatures it has hit (map at +0x13AC, id ->
// float, highest first; see 0x42CD76). Monsters that hit the player enter it too, with less
// weight than one hit of the player, so whatever the player is fighting still comes first.
typedef void*(__thiscall * FindCreature_t)(void* world, const void* id);
typedef float*(__thiscall * MapAt_t)(void* map, const void* id);
static void PetsDefend(void* world, void* player, const int64_t* attacker) {
    if (!Cfg().petsDefend) return;
    void* mob = ((FindCreature_t)Addr(0x42F000))(world, attacker);
    if (!mob || Field<unsigned char>(mob, 0x60) != 1 || Field<float>(mob, 0x16C) <= 0) return;
    float* weight = ((MapAt_t)Addr(0x468AD0))((char*)player + 0x13AC, attacker);
    if (*weight < 0.5f) *weight = 0.5f;
}

static void __fastcall CweApplyHit(void* world, void* /*edx*/, void* hit, void* events, DWORD value) {
    float scale = Cfg().mobDamage;
    bool toMob = false, toAlly = false;
    void* player = Field<void*>(world, 0xB8);
    float amount = Field<float>(hit, 0x10);
    int64_t attacker = Field<int64_t>(hit, 0x00), target = Field<int64_t>(hit, 0x08);
    if (amount > 0 && attacker != target && BossDizzy(target)) Field<float>(hit, 0x10) = amount *= 2;
    if (player && attacker && attacker != target && Field<int64_t>(player, 0x08) == target) PetsDefend(world, player, &attacker);
    if (player && amount > 0 && attacker && attacker != target && Field<int64_t>(player, 0x08) == attacker) {
        // Dealt by the player: the hit keeps the new amount, so the number on the screen matches.
        Field<float>(hit, 0x10) = amount * ProficiencyDamage(player);
        o_ApplyHit(world, hit, events, value);
        return;
    }
    if (player && attacker && attacker != target) {
        // Hits of the player's creatures: the player gets the kill too (monster+0x13A4 = map of
        // who took part in it; 0x5967F1 gives the experience to the players in it).
        auto find = (FindCreature_t)Addr(0x42F000);
        void* mine = find(world, &attacker);
        void* hurt = find(world, &target);
        toAlly = hurt && hurt != player && Field<int64_t>(hurt, 0x198) == Field<int64_t>(player, 0x08);
        if (toAlly) scale = AllyDefense() / PetSkill(target);
        if (mine && mine != player && Field<int64_t>(mine, 0x198) == Field<int64_t>(player, 0x08)) {
            void* mob = find(world, &target);
            if (mob && Field<unsigned char>(mob, 0x60) == 1) {
                float* part = ((MapAt_t)Addr(0x468AD0))((char*)mob + 0x13A4, (char*)player + 0x08);
                if (*part <= 0) *part = 0.01f;
                scale = AllyAttack() * PetSkill(attacker);
                toMob = true;
            }
        }
    }
    if (player && Field<int64_t>(player, 0x08) == target) scale *= ProficiencyDefense(player);
    if (scale == 1.0f || !player || amount <= 0 || !attacker || attacker == target || (!toMob && !toAlly && Field<int64_t>(player, 0x08) != target)) {
        o_ApplyHit(world, hit, events, value);
        return;
    }
    Field<float>(hit, 0x10) = amount * scale;
    o_ApplyHit(world, hit, events, value);
    Field<float>(hit, 0x10) = amount;
}

// Drops of a monster (0x59B180): 1 in 4 leaves one of the items it wears, and only a few kinds
// leave leftovers (type 14), which the identifier of a city turns into an item.
typedef void(__thiscall * DropItem_t)(void* world, const void* item, const void* pos, float angle, float scale, DWORD zones);
static unsigned LootDice(unsigned n) {
    static unsigned s = GetTickCount() | 1;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s % n;
}
static void DropLeftovers(void* world, void* creature, int rarity, DWORD zones) {
    unsigned char item[0x118] = {};
    item[0] = 14;
    item[0x0C] = (unsigned char)rarity;
    Field<int>(item, 4) = (int)LootDice(32768);
    Field<short>(item, 0x10) = (short)Field<int>(creature, 0x190);
    ((DropItem_t)Addr(0x59AEB0))(world, item, (char*)creature + 0x10, (float)LootDice(360), 0.75f, zones);
}

static void __fastcall CweDropLoot(void* world, void* /*edx*/, void* creature, DWORD value) {
    void* player = Field<void*>(world, 0xB8);
    // The player's own creatures leave nothing: they come back, and so would the items.
    if (player && Field<int64_t>(creature, 0x198) == Field<int64_t>(player, 0x08)) return;
    float amount = Cfg().lootAmount;
    int times = (int)amount;
    static unsigned s = 2463534242u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    if ((float)(s % 1000) < (amount - (float)times) * 1000.0f) ++times;
    if (Field<unsigned char>(creature, 0x60) != 1) times = 1;  // only monsters
    if (Field<unsigned char>(creature, 0x60) != 1) { ((Drop_t)Addr(0x59B180))(world, creature, value); return; }
    const bool boss = BossCreature(Field<int64_t>(creature, 0x08));
    static const unsigned worn[] = { 0x418, 0x530, 0x648, 0x760, 0x878, 0x990, 0xAA8 };
    for (int i = 0; i < times; ++i) {
        // What it wears: 1 in 10 instead of 1 in 4. Bosses and the named ones (flag 0x200) as before.
        unsigned char types[7];
        const bool keep = boss || (Field<unsigned short>(creature, 0x7E) & 0x200) || LootDice(10) < 4;
        for (int k = 0; k < 7; ++k) { unsigned char& type = Field<unsigned char>(creature, worn[k]); types[k] = type; if (!keep) type = 0; }
        ((Drop_t)Addr(0x59B180))(world, creature, value);
        for (int k = 0; k < 7; ++k) Field<unsigned char>(creature, worn[k]) = types[k];
        if (!boss && LootDice(100) < 4) { unsigned r = LootDice(100); DropLeftovers(world, creature, r < 72 ? 1 : r < 95 ? 2 : 3, value); }
    }
    if (boss) DropLeftovers(world, creature, LootDice(3) ? 2 : 3, value);
}

// Riding spends energy (creature+0x1198, 0..1) and the game only refills it when the pet
// touches water; at 0 the player is thrown off at once.
void MountUpdate() {
    static DWORD last = 0, spentAt = 0;
    static float before = 0;
    static void* who = nullptr;
    DWORD now = GetTickCount();
    float dt = (now - last) / 1000.0f;
    last = now;
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (!player || dt > 1.0f) return;
    float& energy = Field<float>(player, 0x1198);
    if (player != who) { who = player; before = energy; }
    if (energy < before) spentAt = now;
    if (Cfg().mountEnergy == 2) {
        energy = 1.0f;
    } else if (Cfg().mountEnergy == 1 && energy < 1.0f && now - spentAt > 1500) {
        energy += dt / 90.0f;  // empty to full in a minute and a half
        if (energy > 1.0f) energy = 1.0f;
    }
    before = energy;
}

// ---- falling while mounted ----
// On landing (0x61C27F) the game takes life from the local player only, a part of its maximum
// that depends on the height, and stuns it: +0x12C = 0x444FF0(creature), in ms. A stunned player
// leaves whatever it was doing, riding included. Mounted, there is no stun and the animal loses
// the same part of its own life. The hit pushed at 0x61C418 only tells the others about it.
typedef int(__thiscall * StunTime_t)(void* creature);
typedef void(__thiscall * PushHit_t)(void* list, void* hit);
static const ULONG_PTR kFnStunTime = 0x444FF0, kFnPushHit = 0x486290;

static bool Mounted(void* creature) { return Field<unsigned char>(creature, 0x68) == 0x6A; }

static int __fastcall CweFallStun(void* creature, void* /*edx*/) {
    if (Mounted(creature) && Field<float>(creature, 0x16C) > 0) return 0;  // killed by the fall: as in the original
    return ((StunTime_t)Addr(kFnStunTime))(creature);
}

static void __fastcall CweFallHit(void* list, void* /*edx*/, void* hit) {
    auto push = (PushHit_t)Addr(kFnPushHit);
    push(list, hit);
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (!player || Field<int64_t>(player, 0x08) != Field<int64_t>(hit, 0x08) || !Mounted(player)) return;
    void* pet = ((FindCreature_t)Addr(0x42F000))((char*)gc + 0x2E4, (char*)player + 0x11C8);
    if (!pet || pet == player) return;
    auto maxHp = (MaxHp_t)Addr(0x444DB0);
    float mine = maxHp(player), amount = Field<float>(hit, 0x10);
    float& life = Field<float>(pet, 0x16C);
    if (mine <= 0 || amount <= 0 || life <= 0) return;
    float damage = amount / mine * maxHp(pet);
    life = life > damage ? life - damage : 0.0f;
    int64_t id = Field<int64_t>(hit, 0x08);
    Field<int64_t>(hit, 0x08) = Field<int64_t>(pet, 0x08);
    Field<float>(hit, 0x10) = damage;
    push(list, hit);
    Field<int64_t>(hit, 0x08) = id;
    Field<float>(hit, 0x10) = amount;
}

void InstallDifficultyHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    static const unsigned char hp[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C }, hit[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF };
    bool a = Detour(0x444DB0, hp, sizeof(hp), (void*)CweMaxHp) != nullptr;
    bool b = Detour(0x595A60, hit, sizeof(hit), (void*)CweApplyHit) != nullptr;
    bool c = PatchCallSite(0x59622E, 0x59B180, (void*)CweDropLoot);
    bool d = PatchCallSite(0x61C331, kFnStunTime, (void*)CweFallStun);
    d &= PatchCallSite(0x61C340, kFnStunTime, (void*)CweFallStun);
    d &= PatchCallSite(0x61C418, kFnPushHit, (void*)CweFallHit);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Dificuldade: vida=%s dano=%s itens=%s queda montado=%s", st(a), st(b), st(c), st(d));
}

} // namespace cwe
