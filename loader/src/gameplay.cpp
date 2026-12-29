// Cube World Expanded - gameplay changes done by patching the game's own code
//
// Everything here patches a specific place of Cube.exe (build 2013-07-20, MD5 in
// docs/cube-exe.md). Every patch first checks that the bytes it is about to change are the
// ones analysed; if not, the patch is skipped and logged (the game keeps working).
//
// 1) Creature level next to its name (Config::mobLevel)
//    The label above a creature is written at 0x49AE3E with the already translated name; we
//    append " [NV n]" there. Level = creature+0x190.
//
// 2) Pet food tooltip (Config::petFoodInfo)
//    Pet food is an item of type 0x14 whose sub_type (item byte +1) is the id of the creature
//    it tames (the quest NPC "petfood" speech builds item {0x14, creature id}). Its name is
//    mostly the generic "Pet Food", so the tooltip never said which pet it is for. The tooltip
//    builder calls Database::ItemName at 0x430D0A; our stub appends " (Doma: <creature>)" using
//    Database::SpeciesName (0x59AA60, the same lookup the target HUD uses for monster names).
#include "common.h"
#include <algorithm>
#include <map>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }

// MSVC 2012 std::wstring layout (what the game uses, not MinGW's).
struct MsvcWString {
    union { wchar_t buf[8]; wchar_t* ptr; };
    unsigned size;
    unsigned cap;  // >= 8: text lives in ptr
    const wchar_t* data() const { return cap >= 8 ? ptr : buf; }
};

typedef void*(__thiscall * WAssign_t)(MsvcWString* self, const wchar_t* text, unsigned len);

static const ULONG_PTR kFnWStringAssign = 0x40F7A0;

// ---- pet food tooltip ----
typedef MsvcWString*(__thiscall * ItemName_t)(void* db, MsvcWString* out, const void* item);
typedef MsvcWString*(__thiscall * SpeciesName_t)(void* db, MsvcWString* out, int id);
typedef void(__cdecl * GameFree_t)(void* p);

static const ULONG_PTR kCallItemNameSites[] = { 0x430D0A, 0x481333, 0x48B564, 0x497CD3, 0x4A2A63, 0x4C42A2, 0x4C4792 };
static const ULONG_PTR kFnItemName = 0x598A50;
static const ULONG_PTR kFnSpeciesName = 0x59AA60;
static const ULONG_PTR kFnGameFree = 0x68D66E;

static const wchar_t* TamesLabel() {
    const std::wstring& l = Cfg().language;
    if (l.rfind(L"pt", 0) == 0) return L"Doma";
    if (l.rfind(L"es", 0) == 0) return L"Doma a";
    if (l.rfind(L"de", 0) == 0) return L"Zähmt";
    return L"Tames";
}

static MsvcWString* __fastcall CweItemNameHook(void* db, void* /*edx*/, MsvcWString* out, const unsigned char* item) {
    MsvcWString* r = ((ItemName_t)Addr(kFnItemName))(db, out, item);
    if (!Cfg().petFoodInfo || !item || IsBadReadPtr(item, 2) || item[0] != 0x14) return r;

    MsvcWString sp;
    sp.cap = 7; sp.size = 0; sp.buf[0] = 0;
    ((SpeciesName_t)Addr(kFnSpeciesName))(db, &sp, item[1]);
    if (sp.size > 0 && sp.size < 60) {
        wchar_t text[200];
        unsigned n = out->size < 80 ? out->size : 80;
        memcpy(text, out->data(), n * sizeof(wchar_t));
        int added = swprintf(text + n, 100, L" (%ls: %ls)", TamesLabel(), sp.data());
        if (added > 0) ((WAssign_t)Addr(kFnWStringAssign))(out, text, n + (unsigned)added);
    }
    if (sp.cap >= 8) ((GameFree_t)Addr(kFnGameFree))(sp.ptr);
    return r;
}

std::string SpeciesName(int species) {
    auto gc = (char*)GameControllerPtr();
    MsvcWString sp;
    sp.cap = 7; sp.size = 0; sp.buf[0] = 0;
    if (!gc) return "";
    ((SpeciesName_t)Addr(kFnSpeciesName))(gc + 0x2E4, &sp, species);
    std::string name;
    if (sp.size > 0 && sp.size < 60) {
        char text[200];
        int n = WideCharToMultiByte(CP_UTF8, 0, sp.data(), (int)sp.size, text, sizeof(text), nullptr, nullptr);
        name.assign(text, n > 0 ? n : 0);
    }
    if (sp.cap >= 8) ((GameFree_t)Addr(kFnGameFree))(sp.ptr);
    return name;
}

// ---- craft N at once ----
// The crafting bar fills once, then 0x48F224 calls 0x4709C0 (thiscall, ecx = GameController):
// it consumes the blueprint's ingredients from the player's inventory and hands over the item
// (GameController+0x1000E7C). The progress is already reset when it is called, so repeating the
// call N times delivers N items on a single bar.
//   ingredients: vector at gc+0x1000F98..0x1000F9C (filled when the bar starts), entries of 0x11C bytes, count needed at +0x118
//   inventory:   player = gc+0x8006D0; vector of pages at player+0x11DC (0xC bytes each:
//                begin,end,cap), slots of 0x11C bytes: count at +0, item at +4;
//                0x42F4A0 (thiscall, ecx = slot item, 1 arg) tells whether two items match.
typedef void(__thiscall * CraftDone_t)(void* gc);
typedef bool(__thiscall * ItemMatch_t)(const void* slotItem, const void* other);
static const ULONG_PTR kCallCraftDone = 0x48F224;
static const ULONG_PTR kFnCraftDone = 0x4709C0;
static const ULONG_PTR kFnItemMatch = 0x42F4A0;

static int g_craftQty = 1;
int& CraftQuantity() { return g_craftQty; }

static bool Readable(const void* p, size_t n) { return p && !IsBadReadPtr(p, n); }

// 0 = not enough ingredients; -1 = could not read them (or the recipe needs none).
static int CraftsPossible(void* gcv, const void* ingredients) {
    auto gc = (const unsigned char*)gcv;
    if (!gc || !Readable(ingredients, 8) || !Readable(gc + 0x8006D0, 4)) return -1;
    auto ingBegin = *(const unsigned char* const*)ingredients;
    auto ingEnd = *((const unsigned char* const*)ingredients + 1);
    auto player = *(const unsigned char* const*)(gc + 0x8006D0);
    if (!ingBegin || ingEnd < ingBegin || !Readable(player + 0x11DC, 8)) return -1;
    auto pages = *(const unsigned char* const*)(player + 0x11DC);
    auto pagesEnd = *(const unsigned char* const*)(player + 0x11E0);
    if (!pages || pagesEnd < pages || (pagesEnd - pages) / 12 > 64) return -1;
    auto match = (ItemMatch_t)Addr(kFnItemMatch);
    long best = 9999;
    int kinds = 0;
    for (auto ing = ingBegin; ing < ingEnd; ing += 0x11C) {
        if (++kinds > 16 || !Readable(ing, 0x11C)) return -1;
        int need = *(const int*)(ing + 0x118);
        if (need <= 0) continue;
        long have = 0;
        for (auto page = pages; page < pagesEnd; page += 12) {
            auto b = *(const unsigned char* const*)page, e = *(const unsigned char* const*)(page + 4);
            if (!b || e < b || (e - b) / 0x11C > 512) continue;
            for (auto slot = b; slot < e; slot += 0x11C)
                if (match(slot + 4, ing)) have += *(const int*)slot;
        }
        long n = have / need;
        if (n < best) best = n;
    }
    return best == 9999 ? -1 : (int)best;
}

// The recipe being made: copied to the GameController only when the bar starts to fill.
static int CraftsPossible(void* gc) { return gc ? CraftsPossible(gc, (char*)gc + 0x1000F98) : -1; }

// The recipe on the screen: the crafting widget keeps it at +0x16C (item, station, ingredients at
// +0x288), so the count is right before the first craft and when another recipe is chosen.
int CraftAffordable(void* widget) {
    if (!Readable(widget, 0x298)) return -1;
    return CraftsPossible(*(void**)((char*)widget + 0x294), (char*)widget + 0x288);
}

// ---- how many of one item fit in the bag ----
// 0x43E4A0(creature, item) says if one more can be taken: consumables, materials and pet food
// (types 1, 11 and 0x14) up to 50, adding what is held by the mouse; pet food only 1.
static const ULONG_PTR kStackLimit = 0x43E53C;  // cmp ebx, 32h
static int g_stackLimit = 50;
static bool RaiseStackLimit() {
    auto code = (unsigned char*)Addr(kStackLimit);
    DWORD old;
    if (code[0] != 0x83 || code[1] != 0xFB || code[2] != 0x32 || !VirtualProtect(code, 3, PAGE_EXECUTE_READWRITE, &old)) return false;
    code[2] = (unsigned char)kMaxStack;
    VirtualProtect(code, 3, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 3);
    g_stackLimit = kMaxStack;
    return true;
}

// How many more of the recipe's item the player can carry; -1 = no limit.
int CraftRoom(void* widget) {
    if (!Readable(widget, 0x298)) return -1;
    auto item = (const unsigned char*)widget + 0x16C;
    auto gc = (const unsigned char*)GameControllerPtr();
    if (!gc || (item[0] != 1 && item[0] != 11)) return -1;
    auto player = *(const unsigned char* const*)(gc + 0x8006D0);
    if (!Readable(player + 0x11DC, 0x20)) return -1;
    auto match = (ItemMatch_t)Addr(kFnItemMatch);
    int have = match(player + 0x11EC, item) ? *(const int*)(player + 0x11E8) : 0;
    auto pages = *(const unsigned char* const*)(player + 0x11DC), pagesEnd = *(const unsigned char* const*)(player + 0x11E0);
    if (!pages || pagesEnd < pages || (pagesEnd - pages) / 12 > 64) return -1;
    for (auto page = pages; page < pagesEnd; page += 12) {
        auto b = *(const unsigned char* const*)page, e = *(const unsigned char* const*)(page + 4);
        if (!b || e < b || (e - b) / 0x11C > 512) continue;
        for (auto slot = b; slot < e; slot += 0x11C) if (match(slot + 4, item)) have += *(const int*)slot;
    }
    return have < g_stackLimit ? g_stackLimit - have : 0;
}

// 0x4709C0 plays its sounds through 0x484350 (thiscall: id, position, volume, pitch):
//   0x59 item crafted, 0x5A bonus potion, 0x31 inventory full (nothing is consumed then).
// While a batch runs each sound is played once, and "inventory full" ends the batch.
typedef void(__thiscall * PlaySound_t)(void* gc, int id, const void* pos, float volume, float pitch);
static const ULONG_PTR kCallCraftSounds[] = { 0x470C9A, 0x470D11, 0x470A9D };
static const ULONG_PTR kFnPlaySound = 0x484350;
static const int kSndCrafted = 0x59, kSndBonus = 0x5A, kSndInventoryFull = 0x31;
static bool g_playedCrafted = false, g_playedBonus = false, g_inventoryFull = false;

static void __fastcall CweCraftSoundHook(void* gc, void* /*edx*/, int id, const void* pos, float volume, float pitch) {
    if (id == kSndCrafted) { if (g_playedCrafted) return; g_playedCrafted = true; }
    if (id == kSndBonus) { if (g_playedBonus) return; g_playedBonus = true; }
    if (id == kSndInventoryFull) g_inventoryFull = true;
    ((PlaySound_t)Addr(kFnPlaySound))(gc, id, pos, volume, pitch);
}

static void __fastcall CweCraftDoneHook(void* gc, void* /*edx*/) {
    auto orig = (CraftDone_t)Addr(kFnCraftDone);
    int n = 1;
    if (Cfg().craftQuantity) {
        n = g_craftQty;
        int cap = CraftsPossible(gc);
        if (n > cap) n = cap;
        if (n > Cfg().craftMax) n = Cfg().craftMax;
        if (n < 1) n = 1;
    }
    g_playedCrafted = g_playedBonus = g_inventoryFull = false;
    int done = 0;
    while (done < n) {
        if (done > 0 && CraftsPossible(gc) < 1) break;  // the game itself does not check here
        orig(gc);
        if (g_inventoryFull) break;
        ++done;
    }
    if (n > 1) Log("Craft: %d de %d itens%s", done, n, g_inventoryFull ? " (inventario cheio)" : "");
}

// Creature label (hover / target): the name is looked up (0x480E00, species -> displayed text),
// then 0x49AE3E calls the stream insert 0x424BA0 (cdecl: stream, wstring*) with the final text.
// We append the level there, so the lookup still sees the plain species name (a modified key
// makes the label come out empty). The caller keeps P (P -> Creature*) at [esp+0x30]; with the two
// arguments and the return address on the stack that is [esp+0x3C] when our thunk starts.
static const ULONG_PTR kCallLabelInsert = 0x49AE3E;
static const ULONG_PTR kFnStreamInsert = 0x424BA0;
typedef void*(__cdecl * StreamInsert_t)(void* stream, MsvcWString* text);

static void* __cdecl CweLabelHook(void* stream, MsvcWString* text, void** slot) {
    static int logged = 0;
    void* cr = (slot && !IsBadReadPtr(slot, 4)) ? *slot : nullptr;
    int lv = (cr && !IsBadReadPtr((char*)cr + 0x190, 4)) ? *(int*)((char*)cr + 0x190) : -1;
    if (logged < 8) { ++logged; Log("Rotulo da criatura: nivel=%d texto=%u", lv, text && !IsBadReadPtr(text, 24) ? text->size : 0xFFFFFFFF); }
    if (Cfg().mobLevel && lv > 0 && lv <= 9999 && text && !IsBadReadPtr(text, sizeof(MsvcWString)) && text->size > 0 && text->size <= 100) {
        wchar_t buf[200];
        unsigned n = text->size;
        memcpy(buf, text->data(), n * sizeof(wchar_t));
        std::wstring label = LevelLabel();
        while (!label.empty() && label.back() == L' ') label.pop_back();
        int added = swprintf(buf + n, 60, L" [%ls %d]", label.c_str(), lv);
        if (added > 0) ((WAssign_t)Addr(kFnWStringAssign))(text, buf, n + (unsigned)added);
    }
    return ((StreamInsert_t)Addr(kFnStreamInsert))(stream, text);
}

// Small machine code thunk (no inline assembly: its syntax differs between compilers).
static void* MakeLabelThunk() {
    unsigned char code[] = {
        0xFF, 0x74, 0x24, 0x3C,        // push [esp+3Ch]  slot
        0xFF, 0x74, 0x24, 0x0C,        // push [esp+0Ch]  text
        0xFF, 0x74, 0x24, 0x0C,        // push [esp+0Ch]  stream
        0xB8, 0, 0, 0, 0,              // mov eax, CweLabelHook
        0xFF, 0xD0,                    // call eax
        0x83, 0xC4, 0x0C,              // add esp, 12
        0xC3 };                        // ret
    void* target = (void*)CweLabelHook;
    memcpy(code + 13, &target, 4);
    void* mem = VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (mem) { memcpy(mem, code, sizeof(code)); FlushInstructionCache(GetCurrentProcess(), mem, sizeof(code)); }
    return mem;
}

// ---- recipes of the station in use ----
// The recipe list is rebuilt by 0x4A14C0 (thiscall, GameController), which asks 0x59CFF0(db, item,
// out recipe) for each known recipe. recipe+0x118 = station it needs. Using a station calls it
// from 0x4975B6; opening the crafting window with the keyboard jumps to it from 0x488BF9.
typedef void(__thiscall * BuildRecipes_t)(void* gc);
typedef bool(__thiscall * GetRecipe_t)(void* db, const void* item, void* recipe);
typedef int*(__thiscall * FindObject_t)(void* world, const void* id);
static const ULONG_PTR kFnBuildRecipes = 0x4A14C0, kFnGetRecipe = 0x59CFF0;
static int g_station = 0;  // 0 = show everything
static unsigned short g_kinds[64];  // type and subtype of the items made at this station
static int g_kindCount = 0;

static int StationOfObject(int type) {
    switch (type) {
        case 0x41: return 9;  // campfire
        case 0x47: return 3;  // furnace
        case 0x48: return 4;  // anvil
        case 0x49: return 5;  // spinning wheel
        case 0x4A: return 6;  // loom
        case 0x4B: return 7;  // saw
        case 0x4C: return 8;  // workbench
    }
    return 0;
}

static bool __fastcall CweGetRecipeHook(void* db, void* /*edx*/, const void* item, void* recipe) {
    bool ok = ((GetRecipe_t)Addr(kFnGetRecipe))(db, item, recipe);
    if (!ok || !g_station) return ok;
    int needed = *(int*)((char*)recipe + 0x118);  // 0 = can be made anywhere (potions), so also here
    if (needed == g_station && g_kindCount < 64) g_kinds[g_kindCount++] = *(const unsigned short*)item;
    return !needed || needed == g_station;
}

// Opens a tab that has something, preferably made at this station (tabs: vector of 12 bytes
// begin/end/cap with 0x11C byte entries, item at +4).
static void OpenStationTab(char* gc) {
    char* widget = *(char**)(gc + 0x800958);
    char** tabs = widget ? *(char***)(widget + 0x160) : nullptr;
    if (!tabs) return;
    int count = (int)((tabs[1] - tabs[0]) / 12), current = *(int*)(widget + 0x1B4);
    auto filled = [&](int i) { auto t = (char**)(tabs[0] + i * 12); return t[0] != t[1]; };
    if (count <= 0 || count > 32 || (current >= 0 && current < count && filled(current))) return;
    auto fromHere = [&](int i) {
        auto t = (char**)(tabs[0] + i * 12);
        for (char* e = t[0]; e < t[1]; e += 0x11C)
            for (int k = 0; k < g_kindCount; ++k) if (*(unsigned short*)(e + 4) == g_kinds[k]) return true;
        return false;
    };
    int open = -1;
    for (int i = 0; i < count && open < 0; ++i) if (fromHere(i)) open = i;
    for (int i = 0; i < count && open < 0; ++i) if (filled(i)) open = i;
    typedef void(__thiscall * SetTab_t)(void* widget, int tab);
    if (open >= 0) ((SetTab_t)Addr(0x46EB80))(widget, open);
}

static void __fastcall CweStationRecipesHook(void* gcv, void* /*edx*/) {
    auto gc = (char*)gcv;
    int* object = ((FindObject_t)Addr(0x5A0910))(gc + 0x2E4, gc + 0x800A84);
    g_station = Cfg().stationFilter && object ? StationOfObject(*object) : 0;
    g_kindCount = 0;
    ((BuildRecipes_t)Addr(kFnBuildRecipes))(gc);
    if (g_station) OpenStationTab(gc);
}

// The crafting window is open: shows what is made at that station, as if it had been used.
void StationRecipes(void* gcv, int type) {
    auto gc = (char*)gcv;
    g_station = Cfg().stationFilter ? StationOfObject(type) : 0;
    g_kindCount = 0;
    ((BuildRecipes_t)Addr(kFnBuildRecipes))(gc);
    if (g_station) OpenStationTab(gc);
}

void CloseCrafting(void* gc) {
    typedef void(__thiscall * Show_t)(void* widget, int show);
    ((Show_t)Addr(0x411A90))(*(void**)((char*)gc + 0x8008C0), 0);
}

static void __fastcall CweAllRecipesHook(void* gc, void* /*edx*/) {
    g_station = 0;
    ((BuildRecipes_t)Addr(kFnBuildRecipes))(gc);
}

// ---- stats compared with the equipped item ----
// PreviewWidget::draw (0x4D50A0) draws the hovered item (+0x160) and, under it, the equipped ones
// (std::list<Item*> at +0x174, size +0x178) with 0x4A28C0. For each stat that function calls a
// getter (thiscall item -> float) and then the text renderer 0x639B30 twice (outline, fill).
// Each panel is coloured against the other, so a stat only one of them has shows up too.
typedef float(__thiscall * Stat_t)(const void* item);
typedef DWORD(__thiscall * DrawItem_t)(void* gc, const void* item, int, int, DWORD, int, int, int, int);
typedef DWORD(__thiscall * DrawText_t)(void*, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, const float*, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef void(__thiscall * WidgetDraw_t)(void*);
static const ULONG_PTR kFnDrawItem = 0x4A28C0, kFnDrawText = 0x639B30, kVtPreview = 0x703594;
static const ULONG_PTR kStatFn[] = { 0x4C7F60, 0x4C70B0, 0x4C6A90, 0x4C7AF0, 0x4C7C00, 0x4C6BA0, 0x4C78C0 };
static const ULONG_PTR kStatSite[] = { 0x4A3E63, 0x4A4175, 0x4A4487, 0x4A4794, 0x4A4AA6, 0x4A4DD9, 0x4A50F9 };

static WidgetDraw_t o_PreviewDraw = nullptr;
static char* g_preview = nullptr;
static const void* g_against[4];
static int g_againstCount = 0;
static int g_tint = 0, g_tintLeft = 0;  // 1 better, -1 worse, 2 between the two equipped ones

static void __fastcall CwePreviewDraw(void* self, void* /*edx*/) {
    g_preview = (char*)self;
    o_PreviewDraw(self);
    g_preview = nullptr;
    g_againstCount = 0;
}

template <int N> static float __fastcall CweStat(const void* item, void* /*edx*/) {
    auto get = (Stat_t)Addr(kStatFn[N]);
    float value = get(item);
    g_tintLeft = 0;
    int better = 0, worse = 0;
    for (int i = 0; i < g_againstCount; ++i) {
        float other = get(g_against[i]);
        if (value > other + 0.0005f) ++better;
        if (value < other - 0.0005f) ++worse;
    }
    if (better || worse) {
        g_tint = !worse ? 1 : !better ? -1 : 2;
        g_tintLeft = 2;
    }
    return value;
}

static DWORD __fastcall CweStatText(void* self, void* /*edx*/, DWORD a1, DWORD a2, DWORD a3, DWORD a4, DWORD a5, DWORD a6,
                                    DWORD a7, DWORD a8, const float* fill, DWORD a10, DWORD a11, DWORD a12, DWORD a13, DWORD a14) {
    static const float kBetter[4] = { 0.30f, 1.0f, 0.30f, 1.0f }, kWorse[4] = { 1.0f, 0.32f, 0.28f, 1.0f },
                       kMixed[4] = { 1.0f, 0.90f, 0.30f, 1.0f };
    if (g_tintLeft > 0) {
        --g_tintLeft;
        fill = g_tint == 1 ? kBetter : g_tint == -1 ? kWorse : kMixed;
    }
    return ((DrawText_t)Addr(kFnDrawText))(self, a1, a2, a3, a4, a5, a6, a7, a8, fill, a10, a11, a12, a13, a14);
}

static DWORD __fastcall CweHoveredItem(void* gc, void* /*edx*/, const void* item, int x, int y, DWORD scale, int w, int a, int b, int c) {
    g_againstCount = 0;
    g_tintLeft = 0;
    if (Cfg().itemCompare && g_preview && *(int*)(g_preview + 0x178) > 0) {
        char* head = *(char**)(g_preview + 0x174);
        for (char* n = head ? *(char**)head : head; n && n != head && g_againstCount < 4; n = *(char**)n)
            if (*(void**)(n + 8)) g_against[g_againstCount++] = *(void**)(n + 8);
    }
    DWORD r = ((DrawItem_t)Addr(kFnDrawItem))(gc, item, x, y, scale, w, a, b, c);
    g_againstCount = 0;
    g_tintLeft = 0;
    return r;
}

static DWORD __fastcall CweEquippedItem(void* gc, void* /*edx*/, const void* item, int x, int y, DWORD scale, int w, int a, int b, int c) {
    const void* hovered = Cfg().itemCompare && g_preview ? *(void**)(g_preview + 0x160) : nullptr;
    g_tintLeft = 0;
    if (hovered) { g_against[0] = hovered; g_againstCount = 1; }
    DWORD r = ((DrawItem_t)Addr(kFnDrawItem))(gc, item, x, y, scale, w, a, b, c);
    g_againstCount = 0;
    g_tintLeft = 0;
    return r;
}

// ---- selling the equipment below the player's power ----
// Inventory: creature+0x11DC = vector of pages, each a vector of 0x11C bytes (int count + item).
// Equipped: 9 items of 0x118 bytes from creature+0x418. Item: byte type, byte subtype; types 3..9
// are weapon, chest, gloves, boots, shoulders, amulet, ring. 0x4C76E0(item) = sale price.
//
// The power of an item only looks at its level: rarity (+0x0C, 0..4), material and the seed change
// what it really gives. So the player chooses the rarities that go, an item that would do more than
// the equipped one stays, and each item can be marked by hand.
struct SoldStack { char* page; int index; int price; unsigned char bytes[0x11C]; };
static std::vector<SoldStack> g_sold;

static char* Player() {
    auto gc = (char*)GameControllerPtr();
    return gc ? *(char**)(gc + 0x8006D0) : nullptr;
}

// The power on the character's sheet (0x445F10) and on an item (0x4C76A0): the numbers the game
// itself compares to say that an item is too strong.
int PlayerPower() {
    char* player = Player();
    typedef int(__thiscall * Power_t)(const void* creature);
    return player ? ((Power_t)Addr(0x445F10))(player) : 0;
}
static int ItemPower(const void* item) {
    typedef int(__thiscall * Power_t)(const void* item);
    return ((Power_t)Addr(0x4C76A0))(item);
}

static float ItemStat(const void* item, int n) { return ((Stat_t)Addr(kStatFn[n]))(item); }
static const int kShield = 13;
static bool SameSlot(const unsigned char* a, const unsigned char* b) {
    return a[0] == b[0] && (a[0] != 3 || (a[1] == kShield) == (b[1] == kShield));
}
// How much `item` does compared with `other`, both for the same slot (1 = the same).
static float Worth(const unsigned char* item, const unsigned char* other) {
    auto ratio = [](float a, float b) { return b > 0.0001f ? a / b : a > 0.0001f ? 2.0f : 1.0f; };
    if (item[0] >= 8) {  // amulet, ring: critical, speed and regeneration
        auto sum = [](const void* i) { return ItemStat(i, 4) + ItemStat(i, 5) + ItemStat(i, 6) * 0.1f; };
        return ratio(sum(item), sum(other));
    }
    float life = ratio(ItemStat(item, 1), ItemStat(other, 1));
    if (item[0] == 3) return ratio(ItemStat(item, 0), ItemStat(other, 0)) * 0.7f + life * 0.3f;
    return life * 0.5f + ratio(ItemStat(item, 2) + ItemStat(item, 3), ItemStat(other, 2) + ItemStat(other, 3)) * 0.5f;
}
// % that the item gains over the weakest equipped one of its slot; -1000 = nothing there to compare.
static int GainOverEquipped(const char* player, const unsigned char* item) {
    float best = -1;
    for (int i = 0; i < 9; ++i) {
        auto worn = (const unsigned char*)player + 0x418 + i * 0x118;
        if (!SameSlot(item, worn)) continue;
        float w = Worth(item, worn);
        if (w > best) best = w;
    }
    return best < 0 ? -1000 : (int)((best - 1.0f) * 100.0f + (best < 1 ? -0.5f : 0.5f));
}

// Items marked by hand: true = sell, false = keep. The kept ones are remembered in cwe\kept.txt.
static std::map<std::string, bool> g_marked;
static std::wstring KeptPath() { return CweDir() + L"kept.txt"; }
static std::string ItemKey(const unsigned char* item) {
    char key[96];
    snprintf(key, sizeof(key), "%d.%d.%u.%d.%d.%d.%d", item[0], item[1], *(const unsigned*)(item + 4), item[0x0C], item[0x0D],
             *(const short*)(item + 0x10), *(const int*)(item + 0x114));
    return key;
}
static void LoadKept() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    FILE* f = _wfopen(KeptPath().c_str(), L"r");
    if (!f) return;
    char line[96];
    while (fgets(line, sizeof(line), f)) {
        std::string key(line);
        while (!key.empty() && (key.back() == '\n' || key.back() == '\r')) key.pop_back();
        if (!key.empty()) g_marked[key] = false;
    }
    fclose(f);
}
static void SaveKept() {
    FILE* f = _wfopen(KeptPath().c_str(), L"w");
    if (!f) return;
    for (auto& m : g_marked) if (!m.second) fprintf(f, "%s\n", m.first.c_str());
    fclose(f);
}

std::string ItemLabel(const unsigned char* item) {
    auto gc = (char*)GameControllerPtr();
    MsvcWString text;
    text.cap = 7; text.size = 0; text.buf[0] = 0;
    ((ItemName_t)Addr(kFnItemName))(gc + 0x2E4, &text, item);
    char name[256];
    int n = text.size && text.size < 80 ? WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size, name, sizeof(name), nullptr, nullptr) : 0;
    if (text.cap >= 8) ((GameFree_t)Addr(kFnGameFree))(text.ptr);
    return n > 0 ? std::string(name, n) : std::string("Item");
}

// Every piece of equipment in the bag below the player's power, sold or not.
std::vector<SaleItem> SaleList() {
    std::vector<SaleItem> list;
    char* player = Player();
    if (!player) return list;
    LoadKept();
    typedef int(__thiscall * Price_t)(const void* item);
    char** pages = (char**)(player + 0x11DC);
    int count = (int)((pages[1] - pages[0]) / 12), power = PlayerPower();
    if (!pages[0] || count < 0 || count > 32) return list;
    for (int p = 0; p < count; ++p) {
        auto page = (char**)(pages[0] + p * 12);
        int items = (int)((page[1] - page[0]) / 0x11C);
        for (int i = 0; i < items; ++i) {
            char* stack = page[0] + i * 0x11C;
            auto item = (const unsigned char*)stack + 4;
            if (*(int*)stack <= 0 || item[0] < 3 || item[0] > 9) continue;
            SaleItem s;
            s.power = ItemPower(item);
            if (s.power >= power) continue;
            s.page = page[0]; s.index = i;
            s.key = ItemKey(item);
            s.units = *(int*)stack;
            s.price = ((Price_t)Addr(0x4C76E0))(item) * s.units;
            s.rarity = item[0x0C] > 4 ? 4 : item[0x0C];
            s.gain = GainOverEquipped(player, item);
            s.custom = *(const int*)(item + 0x114) > 0;
            s.empty = s.gain == -1000 && !(item[0] == 3 && item[1] == kShield);
            s.byRule = (Cfg().sellRarities >> s.rarity & 1) && !(Cfg().sellKeepBetter && (s.gain > 0 || s.custom || s.empty));
            auto mark = g_marked.find(s.key);
            s.marked = mark != g_marked.end();
            s.sell = s.marked ? mark->second : s.byRule;
            list.push_back(s);
        }
    }
    // The names are slow to build: only for what is new in the list.
    static std::map<std::string, std::string> names;
    if (names.size() > 500) names.clear();
    for (auto& s : list) {
        auto& name = names[s.key];
        if (name.empty()) name = ItemLabel((const unsigned char*)s.page + s.index * 0x11C + 4);
        s.name = name;
    }
    std::stable_sort(list.begin(), list.end(), [](const SaleItem& a, const SaleItem& b) {
        return a.rarity != b.rarity ? a.rarity > b.rarity : a.power > b.power;
    });
    return list;
}

void SaleMark(const SaleItem& s) {  // changes between selling and keeping it
    if (s.marked && s.byRule != s.sell) g_marked.erase(s.key);
    else g_marked[s.key] = !s.sell;
    SaveKept();
}

void SellMarked() {
    char* player = Player();
    if (!player || !ShopOpen()) return;
    g_sold.clear();
    int units = 0, coins = 0;
    for (auto& item : SaleList()) {
        if (!item.sell) continue;
        char* stack = item.page + item.index * 0x11C;
        SoldStack s;
        s.page = item.page; s.index = item.index; s.price = item.price;
        memcpy(s.bytes, stack, sizeof(s.bytes));
        g_sold.push_back(s);
        units += item.units;
        coins += item.price;
        *(int*)stack = 0;              // what the game does when a stack ends (0x47CE31)
        *(short*)(stack + 4) = 0;
    }
    *(int*)(player + 0x1304) += coins;
    if (units) {
        auto gc = (char*)GameControllerPtr();
        ((PlaySound_t)Addr(kFnPlaySound))(gc, 0x3A, player + 0x10, 0.75f, 1.0f);
    }
    Log("Loja: %d itens fracos vendidos por %d moedas", units, coins);
}

int SoldItems() {
    int units = 0;
    if (!ShopOpen()) g_sold.clear();
    for (auto& s : g_sold) units += *(int*)s.bytes;
    return units;
}

// Puts the items back where they were, if the slots are still free and the coins still there.
bool UndoSell() {
    char* player = Player();
    if (!player || !ShopOpen() || g_sold.empty()) return false;
    char** pages = (char**)(player + 0x11DC);
    int count = (int)((pages[1] - pages[0]) / 12), coins = 0;
    for (auto& s : g_sold) {
        bool ok = false;
        for (int p = 0; p < count; ++p) {
            auto page = (char**)(pages[0] + p * 12);
            if (page[0] == s.page && s.index < (page[1] - page[0]) / 0x11C) ok = *(int*)(s.page + s.index * 0x11C) == 0;
        }
        if (!ok) return false;
        coins += s.price;
    }
    if (*(int*)(player + 0x1304) < coins) return false;
    for (auto& s : g_sold) memcpy(s.page + s.index * 0x11C, s.bytes, sizeof(s.bytes));
    *(int*)(player + 0x1304) -= coins;
    g_sold.clear();
    return true;
}

static bool InstallCompare() {
    // Text calls inside 0x4A28C0 from the first stat (DMG) to the last (REG).
    bool ok = true;
    void* const stats[] = { (void*)CweStat<0>, (void*)CweStat<1>, (void*)CweStat<2>, (void*)CweStat<3>,
                            (void*)CweStat<4>, (void*)CweStat<5>, (void*)CweStat<6> };
    for (int i = 0; i < 7; ++i) ok &= PatchCallSite(kStatSite[i], kStatFn[i], stats[i]);
    static const ULONG_PTR kText[] = { 0x4A3F81, 0x4A40A7, 0x4A4293, 0x4A43B9, 0x4A45A5, 0x4A46CB, 0x4A48B2, 0x4A49D8, 0x4A4BE5, 0x4A4D0B, 0x4A4F18, 0x4A503E, 0x4A525D, 0x4A5389 };
    for (ULONG_PTR site : kText) ok &= PatchCallSite(site, kFnDrawText, (void*)CweStatText);
    ok &= PatchCallSite(0x4D5D8C, kFnDrawItem, (void*)CweHoveredItem);
    ok &= PatchCallSite(0x4D6BB0, kFnDrawItem, (void*)CweEquippedItem);
    auto slot = (void**)Addr(kVtPreview) + 1;
    DWORD old;
    if (*slot != (void*)Addr(0x4D50A0) || !VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    o_PreviewDraw = (WidgetDraw_t)*slot;
    *slot = (void*)CwePreviewDraw;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return ok;
}

void InstallGameplayHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    void* thunk = MakeLabelThunk();
    bool level = thunk && PatchCallSite(kCallLabelInsert, kFnStreamInsert, thunk);
    bool food = true, sound = true;
    for (ULONG_PTR site : kCallItemNameSites) food &= PatchCallSite(site, kFnItemName, (void*)CweItemNameHook);
    bool craft = PatchCallSite(kCallCraftDone, kFnCraftDone, (void*)CweCraftDoneHook);
    for (ULONG_PTR site : kCallCraftSounds) sound &= PatchCallSite(site, kFnPlaySound, (void*)CweCraftSoundHook);
    bool recipes = PatchCallSite(0x4A1604, kFnGetRecipe, (void*)CweGetRecipeHook);
    recipes &= PatchCallSite(0x4975B6, kFnBuildRecipes, (void*)CweStationRecipesHook);
    recipes &= PatchCallSite(0x488BF9, kFnBuildRecipes, (void*)CweAllRecipesHook, 0xE9);
    bool compare = InstallCompare();
    bool stack = RaiseStackLimit();
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Gameplay: nivel do monstro=%s comida de pet=%s craft em quantidade=%s som do craft=%s", st(level), st(food), st(craft), st(sound));
    Log("Gameplay: receitas por estacao=%s comparar itens=%s pilha de %d=%s", st(recipes), st(compare), kMaxStack, st(stack));
}

} // namespace cwe
