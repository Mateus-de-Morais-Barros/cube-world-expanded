// Cube World Expanded - extra pet slots (unlocked at player levels 5, 10 and 20)
//
// A pet is an ordinary creature with hostility 5 (+0x60) and its owner's id at +0x198; its AI
// (follow, defend) is attached by 0x5EE7A0. The game creates the pet of the item equipped in
// the pet slot (player+0x1020) at 0x60E470, inside the world update, and keeps its id at
// player+0x11C8. Right after, 0x60EAB1 kills every other pet of the same owner. We create ours
// the same way and make two lookups say "no owner" for them:
//   0x60DE55  would make our pet the player's main one
//   0x60EABE  would kill it
//
// Saving: the items in our slots are written at the end of the character's own data (0x44D790
// writes it; 0x44BE40 reads it and ignores what is left), so slots and inventory are always
// saved together: no pet is lost or duplicated when the game closes unexpectedly.
//
// Level: an equipped pet has the level and the experience of its owner, so a new one is as good as
// the old. They are written in the item too, which is what the game creates the pet from.
//
// Pet Master (player+0x1138): 0x5EE7A0 multiplies the life of the main pet (+0x178, 100 for every
// creature) by 1 + 0.5 x 0x43C980(level). We keep it right for every pet, also when the skill changes
// with the pet already there, and give the same to the hits they deal and take (difficulty.cpp).
//
// Mounting: every pet whose owner is mounted (action 0x6A) is placed under the player, at
// 0x61F97B and 0x620F02, and its AI stops at 0x42CD68. Ours are left out of the three.
// Portraits: 0x4BB509 finds the main pet and 0x4BB610 draws its head on the corner of the screen.
#include "common.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }
template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

typedef void*(__thiscall * FindCreature_t)(void* world, const int64_t* id);
typedef void*(__cdecl * New_t)(size_t size);
typedef void*(__thiscall * Construct_t)(void* creature, const int64_t* id);
typedef void**(__thiscall * MapAt_t)(void* map, const int64_t* id);
typedef void(__thiscall * Reset_t)(void* creature);
typedef float(__thiscall * MaxHp_t)(void* creature);
typedef void(__cdecl * Appearance_t)(int* species, void* look, int flag);
typedef void(__thiscall * AttachPet_t)(void* world, DWORD ownerLow, DWORD ownerHigh, void* pet);
typedef void(__thiscall * World_t)(void* world);

struct Slot {
    bool used;
    unsigned char item[0x118];
    int64_t id;      // its creature (0 = none)
    bool hidden;     // owner cleared during one update
    DWORD retry;     // last attempt to create the creature
};
static const int kSlotLevel[kPetSlots] = { 5, 10, 20 };
static bool g_ok = false;
static Slot g_slots[kPetSlots];

static void* Find(void* world, int64_t id) { return id ? ((FindCreature_t)Addr(0x42F000))(world, &id) : nullptr; }

// Creatures of the player that the game does not know: pets of our slots and allies.cpp's.
static bool Extra(int64_t id) {
    for (auto& s : g_slots) if (s.id && s.id == id) return true;
    return AllyId(id);
}
int64_t PetSlotCreature(int slot) { return g_slots[slot].id; }

static void* __fastcall Hook_OwnerOf(void* world, void* /*edx*/, const int64_t* owner) {
    int64_t id = *(const int64_t*)((const char*)owner - 0x198 + 0x08);
    if (Extra(id)) return nullptr;
    return ((FindCreature_t)Addr(0x42F000))(world, owner);
}

static void* LocalPlayer() {
    void* gc = GameControllerPtr();
    return gc ? Field<void*>(gc, 0x8006D0) : nullptr;
}

// While one of these is alive the world is locked, so the game does not copy the character to
// save it in the middle of a change.
struct WorldLock {
    void* world;
    WorldLock() { world = (char*)GameControllerPtr() + 0x2E4; ((World_t)Addr(0x601CB0))(world); }
    ~WorldLock() { ((World_t)Addr(0x601E90))(world); }
};

// ---------------------------------------------------------------- creatures
void DismissFollower(void* world, int64_t id) {  // same as 0x60EADD
    void* pet = Find(world, id);
    if (!pet) return;
    ((Reset_t)Addr(0x446330))(pet);
    Field<float>(pet, 0x16C) = 0;
    Field<unsigned char>(pet, 0x60) = 3;
    Field<int>(pet, 0x6C) = 5000;
    Field<int64_t>(pet, 0x198) = 0;
}
static void Dismiss(void* world, Slot& s) {
    DismissFollower(world, s.id);
    s.id = 0;
    s.hidden = false;
}

// A creature that follows and defends the player, as in 0x60E7D6..0x60E8FC. `prepare` fills in
// species, level and looks. Its id must already be known (AllyId) when the world is updated.
void* CreateFollower(void* world, void* player, void (*prepare)(void* creature, void* data), void* data, int64_t* outId) {
    static int64_t next = -1000000;
    while (Find(world, next)) --next;
    int64_t id = next--;
    void* memory = ((New_t)Addr(0x68D668))(0x1E60);
    if (!memory) return nullptr;
    void* pet = ((Construct_t)Addr(0x43B690))(memory, &id);
    *((MapAt_t)Addr(0x468AD0))((char*)world + 4, &id) = pet;
    ((Reset_t)Addr(0x446330))(pet);
    memcpy(&Field<char>(pet, 0x10), &Field<char>(player, 0x10), 24);
    prepare(pet, data);
    Field<int64_t>(pet, 0x198) = Field<int64_t>(player, 0x08);
    Field<unsigned char>(pet, 0x60) = 5;
    *outId = id;
    // Attaches the AI, and also makes it the player's main pet: put that back.
    int64_t main = Field<int64_t>(player, 0x11C8);
    ((AttachPet_t)Addr(0x5EE7A0))(world, Field<DWORD>(player, 0x08), Field<DWORD>(player, 0x0C), pet);
    Field<int64_t>(player, 0x11C8) = main;
    Field<float>(pet, 0x16C) = ((MaxHp_t)Addr(0x444DB0))(pet);
    return pet;
}

static void FromItem(void* pet, void* data) {
    auto item = (unsigned char*)data;
    Field<int>(pet, 0x64) = item[1];
    Field<int>(pet, 0x190) = *(short*)(item + 0x10);
    Field<int>(pet, 0x194) = *(int*)(item + 4);
    int n = *(int*)(item + 0x114);
    if (n < 0 || n > 15) n = 0;
    for (int i = 0; i < n; ++i) Field<char>(pet, 0x1168 + i) = (char)item[0x17 + i * 8];
    Field<char>(pet, 0x1168 + n) = 0;
    ((Appearance_t)Addr(0x43F7C0))(&Field<int>(pet, 0x64), &Field<char>(pet, 0x78), 0);
}
static void Create(void* world, void* player, Slot& s) {
    void* pet = CreateFollower(world, player, FromItem, s.item, &s.id);
    if (pet) Log("Pets: criado (especie %d, nivel %d)", Field<int>(pet, 0x64), Field<int>(pet, 0x190));
}

static float SkillBonus(void* player) {
    typedef float(__cdecl * Skill_t)(int level);
    return 1.0f + 0.5f * ((Skill_t)Addr(0x43C980))(Field<int>(player, 0x1138));
}

float PetSkill(int64_t id) {  // of a pet that comes from an item; 1 for any other creature
    void* player = LocalPlayer();
    if (!player || !id) return 1.0f;
    bool mine = id == Field<int64_t>(player, 0x11C8);
    for (auto& s : g_slots) if (s.id == id) mine = true;
    return mine ? SkillBonus(player) : 1.0f;
}

static void FollowOwner(void* player, void* pet, unsigned char* item) {
    int level = Field<int>(player, 0x190), xp = Field<int>(player, 0x194);
    *(short*)(item + 0x10) = (short)level;
    *(int*)(item + 4) = xp;
    if (!pet) return;
    auto maxHp = (MaxHp_t)Addr(0x444DB0);
    float before = maxHp(pet);
    Field<int>(pet, 0x190) = level;
    Field<int>(pet, 0x194) = xp;
    Field<float>(pet, 0x178) = 100.0f * SkillBonus(player);
    float after = maxHp(pet);
    if (before > 0 && after != before) Field<float>(pet, 0x16C) *= after / before;  // as hurt as it was
}

void PetsBeforeTick(void* world) {
    if (!g_ok) return;
    void* player = LocalPlayer();
    if (!player || Field<void*>(world, 0xB8) != player || Field<unsigned char>(world, 0xB4)) {
        for (auto& s : g_slots) { s.id = 0; s.hidden = false; }  // left the world, or a remote server
        return;
    }
    bool equipped = Field<unsigned char>(player, 0x1020) == 0x13;
    bool alive = Field<float>(player, 0x16C) > 0;
    if (equipped) {
        // The game starts the pet over when the item differs from its copy at +0x1D48.
        unsigned char *item = &Field<unsigned char>(player, 0x1020), *copy = &Field<unsigned char>(player, 0x1D48);
        FollowOwner(player, Find(world, Field<int64_t>(player, 0x11C8)), item);
        if (copy[0] == 0x13) { memcpy(copy + 0x10, item + 0x10, 2); memcpy(copy + 4, item + 4, 4); }
    }
    for (auto& s : g_slots) {
        if (!s.used) { if (s.id) Dismiss(world, s); continue; }
        int64_t& mainId = Field<int64_t>(player, 0x11C8);
        if (mainId == s.id) mainId = 0;
        bool mainHere = Find(world, mainId) != nullptr;
        void* pet = Find(world, s.id);
        FollowOwner(player, pet, s.item);
        if (!pet) {
            s.id = 0;
            s.hidden = false;
            if ((equipped && !mainHere) || !alive || GetTickCount() - s.retry < 3000) continue;
            s.retry = GetTickCount();
            Create(world, player, s);
            continue;
        }
        // With the main pet missing, the game would adopt ours instead of creating it: hide
        // our owner for this update.
        bool hide = equipped && !mainHere;
        if (hide != s.hidden) {
            Field<int64_t>(pet, 0x198) = hide ? 0 : Field<int64_t>(player, 0x08);
            s.hidden = hide;
        }
        // Left behind (the player rides much faster): bring it next to the player.
        double dx = (double)(Field<int64_t>(pet, 0x10) - Field<int64_t>(player, 0x10)) / 65536.0;
        double dy = (double)(Field<int64_t>(pet, 0x18) - Field<int64_t>(player, 0x18)) / 65536.0;
        if (dx * dx + dy * dy > 80.0 * 80.0 && alive && Field<float>(pet, 0x16C) > 0)
            memcpy(&Field<char>(pet, 0x10), &Field<char>(player, 0x10), 24);
    }
}

// ---------------------------------------------------------------- saving
struct SavedSlots { DWORD used[kPetSlots]; unsigned char item[kPetSlots][0x118]; DWORD size; char magic[8]; };
static const char kMagic[8] = { 'C', 'W', 'E', 'P', 'E', 'T', 'S', '1' };
static SavedProficiency g_copyProf;  // written before the slots (see proficiency.cpp)
static SavedSlots g_copy;            // slots as they were when the game copied the character
static CRITICAL_SECTION g_copyLock;

// The game saves in another thread: it copies the character with the world locked (0x487568 to
// 0x4876C3) and writes the copy afterwards. This replaces the call that unlocks the world.
static void __fastcall Hook_SaveCopied(void* world, void* /*edx*/) {
    EnterCriticalSection(&g_copyLock);
    memset(&g_copy, 0, sizeof(g_copy));
    for (int i = 0; i < kPetSlots; ++i) {
        g_copy.used[i] = g_slots[i].used;
        if (g_slots[i].used) memcpy(g_copy.item[i], g_slots[i].item, 0x118);
    }
    ProficiencySave(&g_copyProf);
    g_copy.size = sizeof(g_copy);
    memcpy(g_copy.magic, kMagic, sizeof(kMagic));
    LeaveCriticalSection(&g_copyLock);
    ((World_t)Addr(0x601E90))(world);
}

struct Bytes { unsigned char *begin, *end, *cap; int pos; };
typedef void(__thiscall * Serialize_t)(Bytes** stream, void* creature);
typedef void(__thiscall * Resize_t)(Bytes* v, unsigned size);

static void __fastcall Hook_Write(Bytes** stream, void* /*edx*/, void* creature) {
    ((Serialize_t)Addr(0x44D790))(stream, creature);
    Bytes* v = *stream;
    unsigned size = (unsigned)(v->end - v->begin);
    unsigned prof = (unsigned)sizeof(SavedProficiency), slots = (unsigned)sizeof(SavedSlots);
    ((Resize_t)Addr(0x5870C0))(v, size + prof + slots);
    EnterCriticalSection(&g_copyLock);
    memcpy(v->begin + size, &g_copyProf, prof);
    memcpy(v->begin + size + prof, &g_copy, slots);
    LeaveCriticalSection(&g_copyLock);
    v->pos = (int)(size + prof + slots);
}

static void ClearSlots() { memset(g_slots, 0, sizeof(g_slots)); }

static void __fastcall Hook_Read(Bytes** stream, void* /*edx*/, void* creature) {
    ((Serialize_t)Addr(0x44BE40))(stream, creature);
    if (creature != LocalPlayer()) return;  // a portrait of the character list
    ClearSlots();
    ProficiencyReset();
    Bytes* v = *stream;
    static SavedSlots saved;
    if (v->end - v->begin < (int)sizeof(saved)) return;
    memcpy(&saved, v->end - sizeof(saved), sizeof(saved));
    if (memcmp(saved.magic, kMagic, sizeof(kMagic)) != 0 || saved.size != sizeof(saved)) return;
    if (v->end - v->begin >= (int)(sizeof(saved) + sizeof(SavedProficiency))) {
        static SavedProficiency prof;
        memcpy(&prof, v->end - sizeof(saved) - sizeof(prof), sizeof(prof));
        ProficiencyLoad(&prof);
    }
    int n = 0;
    for (int i = 0; i < kPetSlots; ++i) {
        if (!saved.used[i] || saved.item[i][0] != 0x13) continue;
        g_slots[i].used = true;
        memcpy(g_slots[i].item, saved.item[i], 0x118);
        ++n;
    }
    Log("Pets: %d nos slots extras deste personagem", n);
}

// First save of a character just created: its slots start empty.
typedef void(__thiscall * SaveCharacter_t)(void* gc, int index, void* creature);
static void __fastcall Hook_NewCharacter(void* gc, void* /*edx*/, int index, void* creature) {
    ClearSlots();
    ProficiencyReset();
    ((SaveCharacter_t)Addr(0x487520))(gc, index, creature);
}

// ---------------------------------------------------------------- experience
typedef void(__thiscall * Kill_t)(void* world, void* kill);

static void __fastcall Hook_Kill(void* world, void* /*edx*/, void* kill) {  // +0 killer, +8 victim, +0x14 experience
    void* player = LocalPlayer();
    void* killer = Find(world, Field<int64_t>(kill, 0));
    void* victim = Find(world, Field<int64_t>(kill, 8));
    if (player && killer && victim && !Field<unsigned char>(world, 0xB4) && Field<unsigned char>(victim, 0x60) == 1) {
        // Killed by one of the player's creatures: it counts as the player's.
        if (killer != player && Field<int64_t>(killer, 0x198) == Field<int64_t>(player, 8)) { memcpy(kill, (char*)player + 8, 8); killer = player; }
        if (killer == player) { EventsKill(victim, kill); AlliesKill(victim); }
    }
    ((Kill_t)Addr(0x5A0BF0))(world, kill);
    int xp = Field<int>(kill, 0x14);
    if (!g_ok || !player || Field<unsigned char>(world, 0xB4) || xp <= 0) return;
    if (Field<int64_t>(kill, 0) != Field<int64_t>(player, 8) || !Find(world, Field<int64_t>(kill, 8))) return;
    ProficiencyKill(player, xp);
}

// ---------------------------------------------------------------- portraits
static bool g_mainHead = false;
typedef void(__thiscall * DrawHead_t)(void* gc, float x, float y, void* rotation, float scale, void* model, int zero);
typedef void*(__thiscall * ModelAt_t)(void* models, int index);

static void* SlotCreature(int slot) {
    void* gc = GameControllerPtr();
    return gc && g_slots[slot].used ? Find((char*)gc + 0x2E4, g_slots[slot].id) : nullptr;
}

static void* __fastcall Hook_HeadPet(void* world, void* /*edx*/, const int64_t* id) {
    void* pet = ((FindCreature_t)Addr(0x42F000))(world, id);
    g_mainHead = pet != nullptr;
    for (int i = 0; i < kPetSlots && !pet; ++i) pet = SlotCreature(i);  // so that 0x4BB610 is reached
    return pet;
}
static void __fastcall Hook_DrawHead(void* gc, void* /*edx*/, float x, float y, void* rotation, float scale, void* model, int zero) {
    auto draw = (DrawHead_t)Addr(0x476660);
    int row = 0;
    if (g_mainHead) { draw(gc, x, y, rotation, scale, model, zero); ++row; }
    for (int i = 0; i < kPetSlots; ++i) {
        void* pet = SlotCreature(i);
        if (!pet) continue;
        int index = Field<short>(pet, 0x8C);          // head, or the body when it has none
        if (index < 0) index = Field<short>(pet, 0x94);
        void* other = index < 0 ? nullptr : ((ModelAt_t)Addr(0x4120C0))((char*)gc + 0x300, index);
        if (other) {
            float sx, sy;
            bool inventory = PetSlotCentre(i, &sx, &sy);
            if (row == 0 || !inventory) draw(gc, x, y + 150.0f * row, rotation, scale, other, zero);
            if (inventory) draw(gc, sx, sy + 6.0f, rotation, scale * 0.6f, other, zero);
        }
        ++row;
    }
}

// The pet AI (creature in edi, owner in eax) takes its targets from the owner's list and does
// nothing while the owner is mounted. A small piece of code calls AiOwner, which may answer
// with a stand-in for the owner (see allies.cpp), and skips the mounted check for our creatures.
static int __cdecl AiSkipsMount(void* creature) { return Extra(Field<int64_t>(creature, 0x08)) || HasOrder(Field<int64_t>(creature, 0x08)); }

static bool PatchAi() {
    auto code = (unsigned char*)Addr(0x42CD68);
    static const unsigned char expected[] = { 0x80, 0x78, 0x68, 0x6A, 0x89, 0x5C, 0x24, 0x20 };
    if (memcmp(code, expected, sizeof(expected)) != 0) return false;
    auto t = (unsigned char*)VirtualAlloc(nullptr, 256, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) return false;
    int n = 0;
    auto put = [&](std::initializer_list<int> bytes) { for (int b : bytes) t[n++] = (unsigned char)b; };
    auto rel32 = [&](const void* to) { DWORD v = (DWORD)((ULONG_PTR)to - (ULONG_PTR)(t + n + 4)); memcpy(t + n, &v, 4); n += 4; };
    put({ 0x51, 0x52 });                                        // push ecx, edx
    put({ 0x50, 0x57, 0xE8 }); rel32((void*)AiOwner);           // push owner; push creature; call
    put({ 0x83, 0xC4, 0x08, 0x50 });                            // add esp,8; push eax (owner to use)
    put({ 0x57, 0xE8 }); rel32((void*)AiSkipsMount);            // push creature; call
    put({ 0x83, 0xC4, 0x04, 0x85, 0xC0 });                      // add esp,4; test eax,eax
    put({ 0x58, 0x5A, 0x59 });                                  // pop eax, edx, ecx (flags stay)
    put({ 0x75, 0x04 });                                        // jnz over the check: "not mounted"
    put({ 0x80, 0x78, 0x68, 0x6A });                            // cmp byte [eax+68], 6A
    put({ 0x89, 0x5C, 0x24, 0x20, 0xE9 }); rel32(code + 8);     // mov [esp+20], ebx; back
    DWORD old;
    if (!VirtualProtect(code, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    int rel = (int)((ULONG_PTR)t - ((ULONG_PTR)code + 5));
    code[0] = 0xE9;
    memcpy(code + 1, &rel, 4);
    code[5] = code[6] = code[7] = 0x90;
    VirtualProtect(code, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 8);
    return true;
}

// ---------------------------------------------------------------- slots
// Held item: player+0x11E8 (count) and +0x11EC (item): what the mouse carries in the inventory.
static bool Unlocked(void* player, int slot) { return Field<int>(player, 0x190) >= kSlotLevel[slot]; }

static void Sound() {  // equipping something
    typedef void(__thiscall * UiSound_t)(void* gc, int id);
    ((UiSound_t)Addr(0x484320))(GameControllerPtr(), 0x58);
}

void RefreshInventory() {  // what the game calls after taking an item out of the inventory
    void* widget = Field<void*>(GameControllerPtr(), 0x800954);
    if (!widget) return;
    ((World_t)Addr(0x4C6350))(widget);
    ((World_t)Addr(0x4C64C0))(widget);
}

static void Put(Slot& s, const unsigned char* item) {
    Dismiss((char*)GameControllerPtr() + 0x2E4, s);
    memcpy(s.item, item, 0x118);
    s.used = true;
    s.retry = GetTickCount() - 3000;
}

PetStatus PetSlot(int slot) {
    PetStatus r = {};
    void* gc = GameControllerPtr();
    void* player = LocalPlayer();
    r.unlockLevel = kSlotLevel[slot];
    if (!g_ok || !gc || !player) return r;
    r.unlocked = Unlocked(player, slot);
    Slot& s = g_slots[slot];
    if (!s.used) return r;
    r.state = 1;
    r.species = s.item[1];
    r.level = *(short*)(s.item + 0x10);
    r.xp = *(int*)(s.item + 4);
    int n = *(int*)(s.item + 0x114);
    for (int i = 0; i < n && i < 16; ++i) r.name[i] = (char)s.item[0x17 + i * 8];
    void* pet = Find((char*)gc + 0x2E4, s.id);
    if (!pet) return r;
    typedef int(__thiscall * NextXp_t)(void* creature);
    r.hp = Field<float>(pet, 0x16C);
    r.maxHp = ((MaxHp_t)Addr(0x444DB0))(pet);
    r.level = Field<int>(pet, 0x190);
    r.xp = Field<int>(pet, 0x194);
    r.nextXp = ((NextXp_t)Addr(0x444D60))(pet);
    r.state = r.hp > 0 ? 2 : 3;
    return r;
}

bool MainPetPresent() {
    void* gc = GameControllerPtr();
    void* player = LocalPlayer();
    return player && Find((char*)gc + 0x2E4, Field<int64_t>(player, 0x11C8)) != nullptr;
}

bool HoldingPet() {
    void* player = LocalPlayer();
    return g_ok && player && Field<int>(player, 0x11E8) > 0 && Field<unsigned char>(player, 0x11EC) == 0x13;
}

// Left click: puts the held pet in the slot, takes the one there, or exchanges them.
void PetSlotClick(int slot) {
    void* player = LocalPlayer();
    if (!g_ok || !player) return;
    Slot& s = g_slots[slot];
    int& held = Field<int>(player, 0x11E8);
    unsigned char* item = &Field<unsigned char>(player, 0x11EC);
    unsigned char old[0x118];
    bool had = s.used;
    if (held > 0) {
        if (item[0] != 0x13) return;
        if (!Unlocked(player, slot)) { OverlaySetStatus("Este slot ainda está bloqueado"); return; }
        if (had && held > 1) return;
        WorldLock lock;
        if (had) memcpy(old, s.item, sizeof(old));
        Put(s, item);
        if (had) memcpy(item, old, sizeof(old));
        else if (--held <= 0) { held = 0; item[0] = item[1] = 0; }
    } else {
        if (!had) return;
        WorldLock lock;
        memcpy(item, s.item, 0x118);
        held = 1;
        s.used = false;
        Dismiss(lock.world, s);
    }
    Sound();
}

// Right click: back to the inventory. 0x46EBE0(inventory, item, page or -1) adds an item.
void PetSlotReturn(int slot) {
    void* player = LocalPlayer();
    if (!g_ok || !player || !g_slots[slot].used) return;
    typedef void(__thiscall * AddItem_t)(void* inventory, const void* item, int page);
    {
        WorldLock lock;
        ((AddItem_t)Addr(0x46EBE0))(&Field<char>(player, 0x11DC), g_slots[slot].item, -1);
        g_slots[slot].used = false;
        Dismiss(lock.world, g_slots[slot]);
    }
    RefreshInventory();
    Sound();
}

void PetMainReturn() {
    void* player = LocalPlayer();
    unsigned char* item = player ? &Field<unsigned char>(player, 0x1020) : nullptr;
    if (!item || !item[0]) return;
    typedef void(__thiscall * AddItem_t)(void* inventory, const void* item, int page);
    {
        WorldLock lock;
        ((AddItem_t)Addr(0x46EBE0))(&Field<char>(player, 0x11DC), item, -1);
        memset(item, 0, 0x118);  // the game takes its creature away on the next update
    }
    RefreshInventory();
    Sound();
}

// Pet items in the inventory. 0x47B450(gc, out {page, index}): item under the mouse, or -1.
static unsigned char* AnyHoveredStack() {
    typedef int*(__thiscall * HoveredItem_t)(void* gc, int* out);
    void* gc = GameControllerPtr();
    void* player = LocalPlayer();
    if (!g_ok || !player || !Field<void*>(gc, 0x8008BC) || !Field<void*>(gc, 0x800954)) return nullptr;
    int at[2] = { -1, -1 };
    ((HoveredItem_t)Addr(0x47B450))(gc, at);
    char** pages = &Field<char*>(player, 0x11DC);
    int count = (int)((pages[1] - pages[0]) / 12);
    if (!pages[0] || at[0] < 0 || at[0] >= count || at[1] < 0) return nullptr;
    auto page = (char**)(pages[0] + at[0] * 12);
    if (at[1] >= (int)((page[1] - page[0]) / 0x11C)) return nullptr;
    auto stack = (unsigned char*)page[0] + at[1] * 0x11C;
    return *(int*)stack > 0 ? stack : nullptr;
}
static unsigned char* HoveredStack() {
    unsigned char* stack = AnyHoveredStack();
    return stack && stack[4] == 0x13 ? stack : nullptr;
}
void* HoveredInventoryItem() {
    unsigned char* stack = InventoryOpen() ? AnyHoveredStack() : nullptr;
    return stack ? stack + 4 : nullptr;
}
bool HoveringPet() { return HoveredStack() != nullptr; }

// Shift + right click on a pet of the inventory: to the first free slot.
bool EquipHoveredPet() {
    unsigned char* stack = HoveredStack();
    void* player = LocalPlayer();
    if (!stack) return false;
    for (int i = 0; i < kPetSlots; ++i) {
        if (g_slots[i].used || !Unlocked(player, i)) continue;
        {
            WorldLock lock;
            Put(g_slots[i], stack + 4);
            if (--*(int*)stack <= 0) { *(int*)stack = 0; stack[4] = stack[5] = 0; }
        }
        RefreshInventory();
        Sound();
        return true;
    }
    OverlaySetStatus(Field<int>(player, 0x190) < kSlotLevel[0] ? "Slots de pet: o primeiro abre no nível 5" : "Nenhum slot de pet livre");
    return true;
}

void InstallPetHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    InitializeCriticalSection(&g_copyLock);
    // Saving first: without it nothing may be put in a slot.
    bool save = PatchCallSite(0x4876C3, 0x601E90, (void*)Hook_SaveCopied);
    save = save && PatchCallSite(0x4876FA, 0x44D790, (void*)Hook_Write);
    save = save && PatchCallSite(0x480863, 0x44BE40, (void*)Hook_Read);
    save = save && PatchCallSite(0x482364, 0x487520, (void*)Hook_NewCharacter);
    bool owner = PatchCallSite(0x60DE55, 0x42F000, (void*)Hook_OwnerOf);
    owner &= PatchCallSite(0x60EABE, 0x42F000, (void*)Hook_OwnerOf);
    g_ok = save && owner;
    bool mount = PatchCallSite(0x61F97B, 0x42F000, (void*)Hook_OwnerOf);
    mount &= PatchCallSite(0x620F02, 0x42F000, (void*)Hook_OwnerOf);
    mount &= PatchAi();
    bool xp = PatchCallSite(0x48FB25, 0x5A0BF0, (void*)Hook_Kill);
    xp &= PatchCallSite(0x5968E8, 0x5A0BF0, (void*)Hook_Kill);
    bool head = PatchCallSite(0x4BB509, 0x42F000, (void*)Hook_HeadPet);
    head &= PatchCallSite(0x4BB610, 0x476660, (void*)Hook_DrawHead);
    DeleteFileW((CweDir() + L"second-pet.dat").c_str());  // choice of the first prototype
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Pets: salvar=%s dono=%s montaria=%s experiencia=%s retrato=%s", st(save), st(owner), st(mount), st(xp), st(head));
}

} // namespace cwe
