// Cube World Expanded - camera distance, windows while walking and the clock
//
// Addresses are for Cube.exe build 2013-07-20 (see docs/cube-exe.md). Every patch checks the
// bytes it replaces first and is skipped (and logged) if they are not the expected ones.
//
// 1) Camera (Config::cameraZoom): GameController vtable slot 9 (0x47EF40) handles the mouse
//    wheel. Wanted camera distance = GameController+0x1C0, limited to 14 by the game.
// 2) Windows while walking (Config::windowsWhileMoving): the end of the movement function
//    (0x4A6B50) hides every window when the player is accelerating (0x4A8E21). We keep the ones
//    that make sense anywhere and still close vendor, adaption and identification.
// 3) Clock (Config::timeSpeed, WaitUntilHour): the world tick 0x60C510(world, ms, ...) adds
//    10 ms of game time per ms (100 while the player sleeps) to world+0x80015C (ms since
//    midnight) and handles midnight itself. We add the extra time right before it runs.
#include "gameapi.h"
#include "gameui.h"
#include <cstring>

namespace cwe {

static const ULONG_PTR kImageBase = 0x400000;
static ULONG_PTR g_delta = 0;
static ULONG_PTR Addr(ULONG_PTR va) { return va + g_delta; }

template <typename T> static T& Field(void* obj, unsigned off) { return *(T*)((unsigned char*)obj + off); }

static const ULONG_PTR kVtGameController = 0x6FFDC8;
static const ULONG_PTR kGlobalController = 0x76B1C8;  // GameController*

void* GameControllerPtr() {
    if (!g_delta && (ULONG_PTR)GetModuleHandleW(nullptr) != kImageBase) return nullptr;  // not installed yet
    void* gc = *(void**)Addr(kGlobalController);
    return gc && !IsBadReadPtr(gc, 4) && *(ULONG_PTR*)gc == Addr(kVtGameController) ? gc : nullptr;
}

bool TypingInGame() {
    void* gc = GameControllerPtr();
    if (!gc) return false;
    void* chat = Field<void*>(gc, 0x800A14);
    if (chat && Field<unsigned char>(chat, 0x180)) return true;
    void* gui = Field<void*>(gc, 0x800710);
    return gui && Field<void*>(gui, 0xCC) != nullptr;  // focused text field
}

// Redirects a "call rel32" (or "jmp rel32") if it still points where the original game does.
bool PatchCallSite(ULONG_PTR site, ULONG_PTR expectedTarget, void* hook, unsigned char opcode) {
    ULONG_PTR delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    auto code = (unsigned char*)(site + delta);
    int rel;
    memcpy(&rel, code + 1, 4);
    if (code[0] != opcode || (ULONG_PTR)code + 5 + rel != expectedTarget + delta) return false;
    DWORD old;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    rel = (int)((ULONG_PTR)hook - ((ULONG_PTR)code + 5));
    memcpy(code + 1, &rel, 4);
    VirtualProtect(code, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return true;
}

// Eating/drinking: action 0x50/0x51 at creature+0x68, elapsed ms at +0x6C, item being used at
// +0x1E8; 0x4C6B80(item) is how long it takes.
bool PlayerDrinking(float* progress) {
    void* gc = GameControllerPtr();
    void* player = gc ? Field<void*>(gc, 0x8006D0) : nullptr;
    if (!player) return false;
    unsigned char action = Field<unsigned char>(player, 0x68);
    if (action != 0x50 && action != 0x51) return false;
    typedef int(__thiscall * Duration_t)(void* item);
    int total = ((Duration_t)Addr(0x4C6B80))(&Field<unsigned char>(player, 0x1E8));
    int elapsed = Field<int>(player, 0x6C);
    if (total <= 0 || elapsed < 0 || elapsed >= total) return false;
    *progress = (float)elapsed / (float)total;
    return true;
}

// ---------------------------------------------------------------- scrolling lists
// InventoryWidget: 0x4C5A00 / 0x4C60F0 (thiscall, no arguments) are its down/up arrow buttons.
static bool WindowOpen(void* gc, unsigned off) {
    void* widget = Field<void*>(gc, off);
    void* node = widget ? Field<void*>(widget, 0x3C) : nullptr;
    int* visible = node ? Field<int*>(node, 0x94) : nullptr;
    return visible && visible[Field<int>(node, 0x68)] != 0;
}

bool ShopOpen() {
    void* gc = GameControllerPtr();
    return gc && WindowOpen(gc, 0x8008C4);
}

bool InventoryOpen() {
    void* gc = GameControllerPtr();
    return gc && Field<void*>(gc, 0x8006D0) && WindowOpen(gc, 0x8008BC);
}

static bool ScrollList(void* gc, int notches) {
    void* inventory = Field<void*>(gc, 0x800954);
    void* recipes = Field<void*>(gc, 0x800958);
    void* shop = Field<void*>(gc, 0x80095C);
    // List under the mouse: the hovered node belongs to the widget (node+0x40) or is its own.
    typedef void*(__thiscall * Hovered_t)(void* gui);
    void* gui = Field<void*>(gc, 0x800710);
    void* node = gui ? ((Hovered_t)Addr(0x650AE0))(gui) : nullptr;
    void* list = nullptr;
    for (void* w : { inventory, recipes, shop })
        if (node && w && (Field<void*>(w, 0x3C) == node || Field<void*>(node, 0x40) == w)) list = w;
    if (list == inventory && !WindowOpen(gc, 0x8008BC)) list = nullptr;
    if (!list && WindowOpen(gc, 0x8008C4)) list = shop;
    if (!list && WindowOpen(gc, 0x8008C0)) list = recipes;
    if (!list) return false;
    typedef void(__thiscall * Arrow_t)(void* widget);
    auto arrow = (Arrow_t)Addr(notches < 0 ? 0x4C5A00 : 0x4C60F0);
    for (int i = notches < 0 ? -notches : notches; i > 0; --i) arrow(list);
    return true;
}

// ---------------------------------------------------------------- potion selector while walking
// TAB opens the selector over the Q slot (gc+0x800A40; chosen one: gc+0x800A44, any integer). It
// closed with W or S (0x497977), and while open the character did not move: 0x497EA2 jumps over
// the walking code. Now W and S no longer close it, and with one of them held the frame goes on
// to the walking code; A and D (SelectorKeys) or the wheel choose.
static bool SelectorOpen(void* gc) { return gc && Field<unsigned char>(gc, 0x800A40) != 0; }

static void SelectorStep(void* gc, int step) {
    Field<int>(gc, 0x800A44) += step;
    typedef void(__thiscall * Sound_t)(void* gc, int id, void* at, float volume, float pitch);
    ((Sound_t)Addr(0x484350))(gc, 0x55, (char*)gc + 0x140, 1.0f, 1.0f);
}

void SelectorKeys(unsigned char* keys) {
    const int W = 0x11, S = 0x1F, A = 0x1E, D = 0x20;
    static bool wasA = false, wasD = false;
    void* gc = GameControllerPtr();
    bool a = (keys[A] & 0x80) != 0, d = (keys[D] & 0x80) != 0;
    if (Cfg().windowsWhileMoving && SelectorOpen(gc) && ((keys[W] | keys[S]) & 0x80) && !TypingInGame()) {
        if (a && !wasA) SelectorStep(gc, -1);
        if (d && !wasD) SelectorStep(gc, 1);
        keys[A] = keys[D] = 0;
    }
    wasA = a; wasD = d;
}

static bool HookSelector() {
    auto close = (unsigned char*)Addr(0x497977), end = (unsigned char*)Addr(0x497EA2);
    static const unsigned char expectedClose[] = { 0x88, 0x8F, 0x40, 0x0A, 0x80, 0x00 };  // mov [edi+800A40h], cl
    static const unsigned char expectedEnd[] = { 0xE9, 0x62, 0x05, 0x00, 0x00 };          // jmp 498409h (after the walking code)
    if (memcmp(close, expectedClose, 6) != 0 || memcmp(end, expectedEnd, 5) != 0) return false;
    unsigned char code[] = {
        0x31, 0xC9,                          // xor ecx, ecx (as the walking code expects)
        0x38, 0x4F, 0x0B, 0x75, 0x0A,        // cmp [edi+0Bh], cl (W); jne walk
        0x38, 0x4F, 0x0C, 0x75, 0x05,        // cmp [edi+0Ch], cl (S); jne walk
        0xE9, 0, 0, 0, 0,                    // jmp 498409h
        0xE9, 0, 0, 0, 0 };                  // walk: jmp 497F27h
    auto thunk = (unsigned char*)VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!thunk || !VirtualProtect(close, 0x600, PAGE_EXECUTE_READWRITE, &old)) return false;
    int skip = (int)(Addr(0x498409) - ((ULONG_PTR)thunk + 17)), walk = (int)(Addr(0x497F27) - ((ULONG_PTR)thunk + 22));
    memcpy(code + 13, &skip, 4);
    memcpy(code + 18, &walk, 4);
    memcpy(thunk, code, sizeof(code));
    int rel = (int)(thunk - (end + 5));
    memcpy(end + 1, &rel, 4);
    memset(close, 0x90, 6);
    VirtualProtect(close, 0x600, old, &old);
    FlushInstructionCache(GetCurrentProcess(), close, 0x600);
    return true;
}

// ---------------------------------------------------------------- camera
typedef void(__thiscall * Wheel_t)(void* gc, int notches);
static const ULONG_PTR kFnWheel = 0x47EF40;
static const float kGameMaxDistance = 14.0f;

static void __fastcall Hook_Wheel(void* gc, void* /*edx*/, int notches) {
    if (BuildPlacing()) { BuildTurn(notches < 0 ? 1 : -1); return; }
    if (!Field<unsigned char>(gc, 0x8006E4) && ScrollList(gc, notches)) return;
    if (Cfg().windowsWhileMoving && SelectorOpen(gc)) { SelectorStep(gc, notches < 0 ? 1 : -1); return; }
    int mult = Cfg().cameraZoom;
    if (mult <= 1 || Field<unsigned char>(gc, 0x8006E4)) {  // +0x8006E4: the wheel zooms the world map
        ((Wheel_t)Addr(kFnWheel))(gc, notches);
        return;
    }
    float& distance = Field<float>(gc, 0x1C0);
    // Same step as the game up close; proportional further out, or 700 blocks would take 350 notches.
    float step = distance * 0.15f;
    if (step < 2.0f) step = 2.0f;
    float wanted = distance - step * notches, limit = kGameMaxDistance * mult;
    distance = wanted < 0.0f ? 0.0f : wanted > limit ? limit : wanted;
}

static bool HookWheel() {
    void** slot = (void**)Addr(kVtGameController) + 9;
    if (*slot != (void*)Addr(kFnWheel)) return false;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *slot = (void*)Hook_Wheel;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return true;
}

// ---------------------------------------------------------------- windows while walking
static void HideWidget(void* gc, unsigned off) {
    void* widget = Field<void*>(gc, off);
    void* node = widget ? Field<void*>(widget, 0x3C) : nullptr;
    int* visible = node ? Field<int*>(node, 0x94) : nullptr;
    if (visible) visible[Field<int>(node, 0x68)] = 0;
}

// Returns 1 when the game must not run its own "close everything".
static int __cdecl OnWalking(void* gc) {
    if (!Cfg().windowsWhileMoving) return 0;
    HideWidget(gc, 0x8008C4);  // vendor
    HideWidget(gc, 0x8008F8);  // adaption
    HideWidget(gc, 0x800900);  // identification
    return 1;
}

static bool HookWalking() {
    auto site = (unsigned char*)Addr(0x4A8E21);
    static const unsigned char expected[] = { 0x8B, 0x87, 0xBC, 0x08, 0x80, 0x00 };  // mov eax,[edi+8008BCh]
    if (memcmp(site, expected, sizeof(expected)) != 0) return false;
    unsigned char code[] = {
        0x57,                                // push edi (GameController)
        0xB8, 0, 0, 0, 0,                    // mov eax, OnWalking
        0xFF, 0xD0,                          // call eax
        0x83, 0xC4, 0x04,                    // add esp, 4
        0x85, 0xC0,                          // test eax, eax
        0x75, 0x07,                          // jnz skip
        0x8B, 0x87, 0xBC, 0x08, 0x80, 0x00,  // mov eax,[edi+8008BCh] (replaced instruction)
        0xC3,                                // ret
        0x83, 0xC4, 0x04,                    // skip: add esp, 4 (drop the return address)
        0xB8, 0, 0, 0, 0,                    // mov eax, 4A8ED9h (after the block)
        0xFF, 0xE0 };                        // jmp eax
    void* fn = (void*)OnWalking;
    ULONG_PTR after = Addr(0x4A8ED9);
    memcpy(code + 2, &fn, 4);
    memcpy(code + 26, &after, 4);
    auto thunk = (unsigned char*)VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!thunk) return false;
    memcpy(thunk, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), thunk, sizeof(code));
    DWORD old;
    if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old)) return false;
    int rel = (int)(thunk - (site + 5));
    site[0] = 0xE8;
    memcpy(site + 1, &rel, 4);
    site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    return true;
}

// ---------------------------------------------------------------- clock
typedef void(__thiscall * WorldTick_t)(void* world, int ms, void* a, int b);
static const ULONG_PTR kFnWorldTick = 0x60C510;
static const ULONG_PTR kCallWorldTick[] = { 0x48CF2E, 0x48CF49 };
static const int kDayMs = 86400000, kHourMs = 3600000;
static const int kGameRate = 10;    // game ms per real ms
static const int kWaitRate = 7200;  // while waiting: a whole day in 12 s

static void* g_world = nullptr;
static DWORD g_lastTick = 0;
static int g_waitLeft = 0;          // game ms still to skip

static void* g_tickEvents = nullptr;
void* BossTickEvents() { return g_tickEvents; }
static void __fastcall Hook_WorldTick(void* world, void* /*edx*/, int ms, void* a, int b) {
    PerfWorldBegin();
    g_world = world;
    g_lastTick = GetTickCount();
    // world+0xA4 == 0: no world loaded, the game pins the clock at 9:00.
    if (ms > 0 && ms < 1000 && Field<int>(world, 0xA4)) {
        int extra = 0;
        if (g_waitLeft > 0) {
            extra = ms * kWaitRate;
            if (extra > g_waitLeft) extra = g_waitLeft;
            g_waitLeft -= extra;
            if (g_waitLeft <= 0) { g_waitLeft = 0; OverlaySetStatus("Pronto: chegou a hora escolhida"); }
        } else if (Cfg().timeSpeed > 1) {
            int speed = Cfg().timeSpeed > 100 ? 100 : Cfg().timeSpeed;
            extra = ms * kGameRate * (speed - 1);
        }
        Field<int>(world, 0x80015C) += extra;
    }
    g_tickEvents = a;
    PetsBeforeTick(world);
    EventsBeforeTick(world);
    AlliesBeforeTick(world);
    GliderBeforeTick(world, ms);
    ((WorldTick_t)Addr(kFnWorldTick))(world, ms, a, b);
    g_tickEvents = nullptr;
    PerfWorldEnd();
}

static bool InOwnWorld() { return g_world && GetTickCount() - g_lastTick < 1000 && Field<int>(g_world, 0xA4); }

bool GameTime(int* hour, int* minute) {
    if (!InOwnWorld()) { g_waitLeft = 0; return false; }
    int t = Field<int>(g_world, 0x80015C);
    *hour = t / kHourMs % 24;
    *minute = t / 60000 % 60;
    return true;
}

void WaitUntilHour(float hour) {
    g_waitLeft = 0;
    if (hour < 0 || !InOwnWorld()) return;
    int left = (int)(hour * kHourMs) - Field<int>(g_world, 0x80015C) % kDayMs;
    while (left <= 0) left += kDayMs;
    g_waitLeft = left;
}

bool Waiting() { return g_waitLeft > 0; }

// ---------------------------------------------------------------- lying on a bed
// Action 0x54 (creature+0x68). The window opens once each time the player lies down.
static bool g_resting = false;  // until the chosen hour
static bool Sleeping() { return game::InWorld() && Field<unsigned char>(game::Player(), 0x68) == 0x54; }

static void BedDialog() {
    int h, m;
    if (!Sleeping() || !GameTime(&h, &m)) { CloseMenu(); return; }
    static int target = 7;
    float until = -1;
    ui::Text(ui::kCyan, "Descansar");
    ui::Text(ui::kGrey, "Agora são %02d:%02d. Dormir também recupera a vida.", h, m);
    if (Waiting()) {
        ui::Text(ui::kGreen, "O tempo está passando...");
        if (ui::Button("Parar")) { g_resting = false; WaitUntilHour(-1.0f); }
        return;
    }
    ui::Heading("Dormir até");
    if (ui::Button("Manhã (7:00)")) until = 7;
    if (ui::Button("Tarde (12:00)")) until = 12;
    if (ui::Button("Noite (20:00)")) until = 20;
    ui::Int("Outra hora", &target, 0, 23, 1, "%02d:00");
    if (ui::Button("Dormir até essa hora")) until = (float)target;
    if (until >= 0) { WaitUntilHour(until); g_resting = true; }
}

void BedUpdate() {
    static bool was = false;
    bool now = Sleeping();
    if (g_resting && !Waiting()) {
        g_resting = false;
        if (now) { CloseMenu(); OverlaySetStatus("Chegou a hora escolhida. Ande para levantar da cama"); }
    }
    if (now && !was && !MenuOpen()) OpenDialog(BedDialog, true);
    was = now;
}

void InstallMovementHooks() {
    g_delta = (ULONG_PTR)GetModuleHandleW(nullptr) - kImageBase;
    InstallGlider();
    InstallView();
    InstallShadows();
    InstallSound();
    InstallBag();
    InstallPrompts();
    InstallBossFight();
    InstallFastGen();
    InstallPerf();
    bool camera = HookWheel(), windows = HookWalking(), clock = true;
    bool selector = !Cfg().windowsWhileMoving || HookSelector();
    for (ULONG_PTR site : kCallWorldTick) clock &= PatchCallSite(site, kFnWorldTick, (void*)Hook_WorldTick);
    auto st = [](bool ok) { return ok ? "ok" : "FALHOU"; };
    Log("Movimento: camera=%s janelas ao andar=%s seletor=%s relogio=%s", st(camera), st(windows), st(selector), st(clock));
}

} // namespace cwe
