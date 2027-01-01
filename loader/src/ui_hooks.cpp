// Cube World Expanded - hooks on the game's own screens
//
// The game UI is built from plasma::Widget subclasses with RTTI. Slot 1 of their
// vtable is the per-frame draw function (it draws the labels of each screen), so
// replacing it tells us which screens are on screen this frame:
//   cube::OptionsWidget         vtable 0x70330C  -> our settings panel opens beside it
//   cube::CharacterStyleWidget  vtable 0x6FD0E4  -> "Aleatório" button on the creation screen
//
// CharacterStyleWidget fields (see docs/cube-exe.md):
//   +0x18C race 0..7   +0x190 class 0..3   +0x194 gender 0..1
//   +0x198 face        +0x19C haircut      +0x1A0..0x1A2 hair colour RGB (+0x1A3 picker)
//   0x42C080 (thiscall, 1 arg = 0) applies the values and rebuilds the preview; it wraps
//   face/haircut one step (−1 → last valid index), which is how the counts are found.
//   0x42BAB0 is the "race →" button handler (plays the click sound and applies).
#include "common.h"

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static const ULONG_PTR kVtOptions = 0x70330C;
static const ULONG_PTR kVtCharStyle = 0x6FD0E4;
static const ULONG_PTR kVtBlueprint = 0x6FD364;  // cube::BlueprintPreviewWidget (crafting)
static const ULONG_PTR kFnCharApply = 0x42C080;
static const ULONG_PTR kFnRaceNext = 0x42BAB0;

typedef void(__thiscall * Draw_t)(void*);
typedef void(__thiscall * Apply_t)(void*, int);
typedef void(__thiscall * Handler_t)(void*);

static ULONG_PTR g_delta = 0;  // ASLR: actual base - 0x400000
// Hooks are __fastcall with an unused edx: same registers as __thiscall, and unlike
// __thiscall it is accepted on free functions by both Visual Studio and MinGW.
static Draw_t o_OptionsDraw = nullptr, o_CharStyleDraw = nullptr, o_BlueprintDraw = nullptr;
static unsigned g_frame = 0, g_optionsFrame = 0, g_charFrame = 0, g_bpFrame = 0;
static void* g_bpWidget = nullptr;
static void* g_charWidget = nullptr;
static bool g_ok = false;

static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }

static void __fastcall Hook_OptionsDraw(void* self, void* /*edx*/) {
    g_optionsFrame = g_frame;
    o_OptionsDraw(self);
    OverlayEmbeddedDraw();  // our panel, before the game draws its mouse cursor
}

static void __fastcall Hook_CharStyleDraw(void* self, void* /*edx*/) {
    g_charFrame = g_frame;
    g_charWidget = self;
    o_CharStyleDraw(self);
    OverlayEmbeddedDraw();
}

static void __fastcall Hook_BlueprintDraw(void* self, void* /*edx*/) {
    g_bpFrame = g_frame;
    g_bpWidget = self;
    o_BlueprintDraw(self);
    OverlayEmbeddedDraw();
}

// Widget the game shows over the big map: our markers and menu go under the mouse cursor.
static const ULONG_PTR kVtMapOverlay = 0x702FE4;
static Draw_t o_MapOverlayDraw = nullptr;
static void __fastcall Hook_MapOverlayDraw(void* self, void* /*edx*/) {
    o_MapOverlayDraw(self);
    if (BigMapVisible()) OverlayEmbeddedDraw();
}

// Item lists; the shop's one draws our "sell worse items" window.
static const ULONG_PTR kVtInventory = 0x702BB4;
static Draw_t o_InventoryDraw = nullptr;
static void __fastcall Hook_InventoryDraw(void* self, void* /*edx*/) {
    o_InventoryDraw(self);
    auto gc = (char*)GameControllerPtr();
    if (!gc) return;
    if (self == *(void**)(gc + 0x80095C) && ShopOpen()) OverlayEmbeddedDraw();
    if (self == *(void**)(gc + 0x800954) && InventoryOpen()) OverlayEmbeddedDraw();  // pet slots
}

// The ability panel: beside it, the window of the class masters.
static const ULONG_PTR kVtSkills = 0x703A34;
static Draw_t o_SkillsDraw = nullptr;
static void __fastcall Hook_SkillsDraw(void* self, void* /*edx*/) {
    o_SkillsDraw(self);
    if (TrainerVisible()) OverlayEmbeddedDraw();
}

static bool PatchSlot(ULONG_PTR vtable, int slot, void* fn, void** orig) {
    void** p = (void**)Addr(vtable) + slot;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    DWORD old;
    if (!VirtualProtect(p, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *orig = *p;
    *p = fn;
    VirtualProtect(p, sizeof(void*), old, &old);
    return true;
}

// Checks that the code we rely on is the code we analysed (same build of Cube.exe).
static bool CodeMatches() {
    // First bytes of the race "→" handler: push esi; mov esi,ecx; sub esp,8; mov ecx,[esi+160h]
    static const unsigned char raceNext[] = { 0x56, 0x8B, 0xF1, 0x83, 0xEC, 0x08, 0x8B, 0x8E, 0x60, 0x01, 0x00, 0x00 };
    return memcmp((void*)Addr(kFnRaceNext), raceNext, sizeof(raceNext)) == 0;
}

void InstallUiHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    if (!CodeMatches()) { Log("Telas do jogo: exe diferente do esperado, ganchos desligados"); return; }
    bool a = PatchSlot(kVtOptions, 1, (void*)Hook_OptionsDraw, (void**)&o_OptionsDraw);
    bool b = PatchSlot(kVtCharStyle, 1, (void*)Hook_CharStyleDraw, (void**)&o_CharStyleDraw);
    bool c = PatchSlot(kVtBlueprint, 1, (void*)Hook_BlueprintDraw, (void**)&o_BlueprintDraw);
    PatchSlot(kVtMapOverlay, 1, (void*)Hook_MapOverlayDraw, (void**)&o_MapOverlayDraw);
    PatchSlot(kVtInventory, 1, (void*)Hook_InventoryDraw, (void**)&o_InventoryDraw);
    PatchSlot(kVtSkills, 1, (void*)Hook_SkillsDraw, (void**)&o_SkillsDraw);
    g_ok = a && b;
    Log("Telas do jogo: opcoes=%s criacao=%s craft=%s", a ? "ok" : "FALHOU", b ? "ok" : "FALHOU", c ? "ok" : "FALHOU");
}

void UiNewFrame() { ++g_frame; }
bool GameOptionsVisible() { return g_ok && g_frame - g_optionsFrame <= 2; }
bool CraftScreenVisible() { return g_ok && g_bpWidget && g_frame - g_bpFrame <= 2; }
void* CraftWidget() { return g_bpWidget; }
void* CreationWidget() { return CharacterCreationVisible() ? g_charWidget : nullptr; }
bool CharacterCreationVisible() { return g_ok && g_charWidget && g_frame - g_charFrame <= 2; }

// Natural and fantasy hair colours (R, G, B).
static const unsigned char kHairColors[][3] = {
    {20, 18, 16}, {45, 32, 24}, {74, 50, 32}, {110, 75, 45}, {150, 110, 70}, {200, 160, 95},
    {230, 205, 140}, {245, 235, 200}, {160, 70, 30}, {200, 95, 40}, {120, 120, 125}, {220, 220, 225},
    {60, 90, 200}, {140, 60, 200}, {40, 150, 80}, {220, 70, 140},
};

static unsigned Rand(unsigned n) {
    static unsigned s = 0;
    if (!s) { LARGE_INTEGER t; QueryPerformanceCounter(&t); s = (unsigned)t.QuadPart | 1; }
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return n ? s % n : 0;
}

void RandomizeCharacter() {
    if (!CharacterCreationVisible()) return;
    auto w = (unsigned char*)g_charWidget;
    if (*(ULONG_PTR*)w != Addr(kVtCharStyle)) { Log("Aleatorio: widget inesperado"); return; }
    auto field = [w](int off) -> int& { return *(int*)(w + off); };
    auto apply = (Apply_t)Addr(kFnCharApply);

    field(0x190) = (int)Rand(4);
    field(0x194) = (int)Rand(2);
    const int race = (int)Rand(RaceCount());
    if (RacesInCreation()) SetCreationRace(w, race, false); else field(0x18C) = race;
    // Ask the game how many faces/haircuts this race+gender has.
    field(0x198) = -1;
    field(0x19C) = -1;
    apply(w, 0);
    int faces = field(0x198) + 1, hairs = field(0x19C) + 1;
    field(0x198) = faces > 0 ? (int)Rand(faces) : 0;
    field(0x19C) = hairs > 0 ? (int)Rand(hairs) : 0;
    const unsigned char* c = kHairColors[Rand(sizeof(kHairColors) / 3)];
    for (int i = 0; i < 3; ++i) { w[0x1A0 + i] = c[i]; w[0x1A3 + i] = c[i]; }
    // Finish through the game's own "race →" button: click sound + preview rebuild.
    if (RacesInCreation()) SetCreationRace(w, race, true);
    else { field(0x18C) = race == 0 ? 7 : race - 1; ((Handler_t)Addr(kFnRaceNext))(w); }
    Log("Aleatorio: raca=%d classe=%d genero=%d rosto=%d/%d cabelo=%d/%d", field(0x18C), field(0x190), field(0x194),
        field(0x198), faces, field(0x19C), hairs);
}

} // namespace cwe
