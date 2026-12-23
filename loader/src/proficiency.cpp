// Cube World Expanded - every class can use every item, and proficiency by kind of item
//
// Classes (creature+0x140): 1 warrior, 2 ranger, 3 mage, 4 rogue.
//   * 0x4C6F20(item, class) says whether a class may use an item: weapons by subtype (+1), armour
//     by material (+0x0D). It is asked when equipping (0x43E487) and by the item window
//     (0x4A31D5, which lists the classes in red when the answer is no).
//   * The attack comes from the weapon, not from the class, except that a mage always casts. Four
//     functions start with "class == 3?"; there, a mage holding another class's weapon is not
//     taken for a mage.
//   * Nobody loses anything with items of other classes: proficiency only adds.
//
// Proficiency: killing monsters gives the experience of the kill to the equipped weapon's kind and
// to the kinds of armour worn. Each level needs what a character of that level needs (0x444D60).
// Weapons raise the damage dealt, armour and shield reduce the damage received. It is saved at
// the end of the character's data, before the pet slots (see pets.cpp).
#include "common.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }
template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

struct Kind { const char* name; int subtype; };  // subtype of the weapon; -class for armour
static const Kind kKinds[kProficiencies] = {
    { "Espada", 0 }, { "Machado", 1 }, { "Maça", 2 }, { "Espadão", 15 }, { "Machadão", 16 }, { "Marreta", 17 },
    { "Arco", 6 }, { "Besta", 7 }, { "Bumerangue", 8 },
    { "Cajado", 10 }, { "Varinha", 11 }, { "Bracelete", 12 },
    { "Adaga", 3 }, { "Punhos", 4 }, { "Espada longa", 5 },
    { "Escudo", 13 },
    { "Armadura de guerreiro", -1 }, { "Armadura de ranger", -2 }, { "Armadura de mago", -3 }, { "Armadura de ladino", -4 },
};
static const int kShield = 15, kMaxLevel = 50;
struct Progress { int level, xp; };
static Progress g_progress[kProficiencies];

static int WeaponKind(int subtype) {
    for (int i = 0; i < kProficiencies; ++i) if (kKinds[i].subtype == subtype) return i;
    return -1;
}

// Kind of an item (type at +0, subtype at +1, material at +0x0D); -1 = none (rings, food...).
static int KindOf(const unsigned char* item) {
    if (item[0] == 3) return WeaponKind(item[1]);
    if (item[0] < 4 || item[0] > 7) return -1;
    switch (item[0x0D]) {
        case 1: case 5: case 18: case 22: return WeaponKind(-1);
        case 19: case 26: return WeaponKind(-2);
        case 23: case 25: return WeaponKind(-3);
        case 27: return WeaponKind(-4);
    }
    return -1;
}

// What the player is using: up to two weapons, a shield and four pieces of armour.
struct Worn { int weapon[2]; int weapons; bool shield; int armour[4]; int pieces; };
static Worn Using(void* player) {
    Worn w;
    memset(&w, 0, sizeof(w));
    for (int slot = 0; slot < 9; ++slot) {
        auto item = &Field<unsigned char>(player, 0x418 + slot * 0x118);
        int kind = KindOf(item);
        if (kind < 0) continue;
        if (item[0] != 3) { if (w.pieces < 4) w.armour[w.pieces++] = kind; }
        else if (kind == kShield) w.shield = true;
        else if (w.weapons < 2 && !(w.weapons == 1 && w.weapon[0] == kind)) w.weapon[w.weapons++] = kind;
    }
    if (!w.weapons) w.weapon[w.weapons++] = WeaponKind(4);  // bare hands
    return w;
}

static float Bonus(int kind) { return (float)(g_progress[kind].level - 1) * Cfg().proficiencyBonus / 100.0f; }

float ProficiencyDamage(void* player) {
    if (!Cfg().proficiency) return 1.0f;
    Worn w = Using(player);
    float sum = 0;
    for (int i = 0; i < w.weapons; ++i) sum += Bonus(w.weapon[i]);
    return 1.0f + sum / (float)w.weapons;
}

// Four pieces of one kind (or a shield) are worth half of what a weapon of that level is.
float ProficiencyDefense(void* player) {
    if (!Cfg().proficiency) return 1.0f;
    Worn w = Using(player);
    float less = w.shield ? Bonus(kShield) * 0.5f : 0;
    for (int i = 0; i < w.pieces; ++i) less += Bonus(w.armour[i]) * 0.125f;
    return less > 0.75f ? 0.25f : 1.0f - less;
}

static int Next(int level) {
    return (int)((1.0f - 1.0f / (1.0f + (float)(level - 1) * 0.05f)) * 1000.0f + 50.0f);
}

static void Give(int kind, int xp) {
    Progress& p = g_progress[kind];
    if (xp <= 0 || p.level >= kMaxLevel) return;
    p.xp += xp;
    bool up = false;
    while (p.level < kMaxLevel && p.xp >= Next(p.level)) { p.xp -= Next(p.level); ++p.level; up = true; }
    if (p.level >= kMaxLevel) p.xp = 0;
    if (!up) return;
    char text[96];
    snprintf(text, sizeof(text), "Proficiência: %s nível %d", kKinds[kind].name, p.level);
    OverlaySetStatus(text);
    Log("Proficiencia: tipo %d nivel %d", kind, p.level);
}

void ProficiencyKill(void* player, int xp) {
    if (!Cfg().proficiency) return;
    Worn w = Using(player);
    for (int i = 0; i < w.weapons; ++i) Give(w.weapon[i], (xp + w.weapons - 1) / w.weapons);
    if (w.shield) Give(kShield, xp);
    for (int k = 0; k < kProficiencies; ++k) {
        int pieces = 0;
        for (int i = 0; i < w.pieces; ++i) pieces += w.armour[i] == k;
        if (pieces) Give(k, (xp * pieces + 3) / 4);
    }
}

Proficiency ProficiencyAt(int kind) {
    Proficiency p;
    memset(&p, 0, sizeof(p));
    p.name = kKinds[kind].name;
    p.defense = kind >= kShield;
    p.level = g_progress[kind].level;
    p.xp = g_progress[kind].xp;
    p.next = p.level < kMaxLevel ? Next(p.level) : 0;
    p.bonus = Bonus(kind) * (p.defense ? 50.0f : 100.0f);
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (player) {
        Worn w = Using(player);
        for (int i = 0; i < w.weapons; ++i) p.inUse |= w.weapon[i] == kind;
        for (int i = 0; i < w.pieces; ++i) p.inUse |= w.armour[i] == kind;
        p.inUse |= w.shield && kind == kShield;
    }
    return p;
}

int ProficiencyOfItem(const void* item) { return item ? KindOf((const unsigned char*)item) : -1; }

// ---------------------------------------------------------------- saving (called by pets.cpp)
void ProficiencyReset() { for (auto& p : g_progress) { p.level = 1; p.xp = 0; } }

static const char kMagic[8] = { 'C', 'W', 'E', 'P', 'R', 'O', 'F', '1' };
void ProficiencySave(SavedProficiency* out) {
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < kProficiencies; ++i) { out->level[i] = g_progress[i].level; out->xp[i] = g_progress[i].xp; }
    out->size = sizeof(*out);
    memcpy(out->magic, kMagic, sizeof(kMagic));
}
void ProficiencyLoad(const SavedProficiency* in) {
    ProficiencyReset();
    if (memcmp(in->magic, kMagic, sizeof(kMagic)) != 0 || in->size != sizeof(*in)) return;
    for (int i = 0; i < kProficiencies; ++i) {
        if (in->level[i] < 1 || in->level[i] > kMaxLevel || in->xp[i] < 0) continue;
        g_progress[i].level = in->level[i];
        g_progress[i].xp = in->xp[i];
    }
    int learned = 0;
    for (auto& p : g_progress) learned += p.level > 1 || p.xp > 0;
    Log("Proficiencia: %d tipos com progresso neste personagem", learned);
}

// ---------------------------------------------------------------- items of every class
typedef bool(__thiscall * ClassCanUse_t)(const void* item, int playerClass);
static bool __fastcall CweClassCanUse(const void* item, void* /*edx*/, int playerClass) {
    return Cfg().freeClasses || ((ClassCanUse_t)Addr(0x4C6F20))(item, playerClass);
}

// Replaces "cmp byte ptr [reg+140h], 3" (7 bytes) by a call that leaves the same flag, except for
// a mage whose weapon belongs to another class (main hand: +0xAA8 type, +0xAA9 subtype; bows: +0x990).
static bool PatchMageCheck(ULONG_PTR va, unsigned char reg) {  // reg: 1 = ecx, 6 = esi
    auto at = (unsigned char*)Addr(va);
    const unsigned char expected[7] = { 0x80, (unsigned char)(0xB8 + reg), 0x40, 0x01, 0x00, 0x00, 0x03 };
    if (memcmp(at, expected, 7) != 0) return false;
    const unsigned char rm = expected[1];
    const unsigned char code[] = {
        0x80, rm, 0x40, 0x01, 0x00, 0x00, 0x03,  // cmp byte [reg+140h], 3
        0x75, 0x41,                              // jne done        (not a mage)
        0x80, rm, 0xA8, 0x0A, 0x00, 0x00, 0x03,  // cmp byte [reg+0AA8h], 3
        0x75, 0x14,                              // jne left        (no weapon in the main hand)
        0x80, rm, 0xA9, 0x0A, 0x00, 0x00, 0x09,  // cmp byte [reg+0AA9h], 9
        0x72, 0x2C,                              // jb other
        0x80, rm, 0xA9, 0x0A, 0x00, 0x00, 0x0F,  // cmp byte [reg+0AA9h], 15
        0x73, 0x23,                              // jae other
        0xEB, 0x1E,                              // jmp mage
        0x80, rm, 0x90, 0x09, 0x00, 0x00, 0x03,  // left: cmp byte [reg+990h], 3   (bows are held there)
        0x75, 0x15,                              // jne mage
        0x80, rm, 0x91, 0x09, 0x00, 0x00, 0x06,  // cmp byte [reg+991h], 6
        0x74, 0x0F,                              // je other
        0x80, rm, 0x91, 0x09, 0x00, 0x00, 0x07,  // cmp byte [reg+991h], 7
        0x74, 0x06,                              // je other
        0x66, 0x90, 0x90,                        // nop
        0x39, 0xC0, 0xC3,                        // mage: cmp eax, eax; ret
        0x83, 0xFC, 0x00,                        // other: cmp esp, 0
        0xC3,                                    // done: ret
    };
    auto thunk = (unsigned char*)VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!thunk) return false;
    memcpy(thunk, code, sizeof(code));
    DWORD old;
    if (!VirtualProtect(at, 7, PAGE_EXECUTE_READWRITE, &old)) return false;
    int rel = (int)((ULONG_PTR)thunk - ((ULONG_PTR)at + 5));
    unsigned char call[7] = { 0xE8, 0, 0, 0, 0, 0x66, 0x90 };
    memcpy(call + 1, &rel, 4);
    memcpy(at, call, 7);
    VirtualProtect(at, 7, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 7);
    return true;
}

void InstallProficiencyHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    ProficiencyReset();
    bool use = PatchCallSite(0x43E487, 0x4C6F20, (void*)CweClassCanUse);
    use &= PatchCallSite(0x4A31D5, 0x4C6F20, (void*)CweClassCanUse);
    bool mage = PatchMageCheck(0x444520, 1);
    mage &= PatchMageCheck(0x444610, 1);
    mage &= PatchMageCheck(0x445023, 6);
    mage &= PatchMageCheck(0x4452B9, 1);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Classes: itens de todas=%s mago com outras armas=%s", st(use), st(mage));
}

} // namespace cwe
