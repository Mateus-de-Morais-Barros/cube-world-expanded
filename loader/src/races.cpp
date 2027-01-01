// Cube World Expanded - every people of the game as the player's race, also after creation
//
// The character keeps in +0x1D28 what was chosen: race (int, 0..7), gender (byte +4), face (+8),
// hair (+0xC) and hair colour (+0x10, three bytes). 0x43F7C0(species*, look, choices) turns that
// into a species and its models; with any other number for the race it leaves the species alone.
// Ours are numbered 100 + species, so they are saved by the game itself in the character.
// The creation screen has the race in +0x18C and its arrows are 0x42BA60 and 0x42BAB0.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"
#include <algorithm>

namespace cwe {
using namespace game;

struct Race { int id; const char* name; int male, female; };  // species
static const int kOurs = 100;
static const Race kRaces[] = {
    { 0, "Humano", 2, 3 }, { 1, "Elfo", 0, 1 }, { 2, "Anão", 9, 10 }, { 3, "Orc", 11, 12 },
    { 4, "Goblin", 4, 5 }, { 5, "Homem-lagarto", 7, 8 }, { 6, "Morto-vivo", 15, 16 }, { 7, "Homem-sapo", 13, 14 },
    // Peoples as tall as a player, with hands: they hold and wear everything.
    { 106, "Bull terrier", 6, 6 }, { 117, "Esqueleto", 17, 17 }, { 118, "Ancião", 18, 18 }, { 143, "Feiticeiro", 43, 43 },
    { 144, "Bandido", 44, 44 }, { 145, "Bruxa", 45, 45 }, { 183, "Nômade", 83, 84 }, { 196, "Zumbi", 96, 96 },
    { 197, "Vampiro", 97, 97 }, { 195, "Papai Noel", 95, 95 }, { 151, "Gnobold", 51, 51 }, { 152, "Insetoide", 52, 52 },
    { 176, "Espinhoso", 76, 76 }, { 177, "Anúbis", 77, 77 }, { 178, "Hórus", 78, 78 }, { 179, "Bobo da corte", 79, 79 },
    { 180, "Espectrino", 80, 80 }, { 185, "Diabrete", 85, 85 },
};
static const int kRaceCount = sizeof(kRaces) / sizeof(kRaces[0]);
static int IndexOf(int id) {
    for (int i = 0; i < kRaceCount; ++i) if (kRaces[i].id == id) return i;
    return 0;
}
struct Choices { int race; unsigned char gender, pad[3]; int face, hair; unsigned char colour[4]; };

// The game's own random numbers (msvcr110), which it uses for the looks of some species.
void GameSeed(unsigned seed) {
    typedef void(__cdecl * Seed_t)(unsigned);
    static Seed_t f = (Seed_t)(void*)GetProcAddress(GetModuleHandleW(L"msvcr110.dll"), "srand");
    if (f) f(seed);
}

typedef void(__cdecl * Appearance_t)(int* species, void* look, const Choices* choices);
static Appearance_t o_Appearance = nullptr;
static void __cdecl Hook_Appearance(int* species, void* look, const Choices* c) {
    if (!c || c->race < kOurs) { o_Appearance(species, look, c); return; }
    const Race& r = kRaces[IndexOf(c->race)];
    *species = c->gender & 1 ? r.female : r.male;
    GameSeed((unsigned)(c->race * 977 + c->face * 31 + c->hair + 1));  // the same one every time
    o_Appearance(species, look, c);
    GameSeed(GetTickCount());
}

// ---------------------------------------------------------------- creation screen
typedef void(__thiscall * Apply_t)(void* widget, int zero);
static bool g_creation = false;
static void Step(void* widget, int way) {
    int i = (IndexOf(Field<int>(widget, 0x18C)) + way + kRaceCount) % kRaceCount;
    SetCreationRace(widget, i, true);
}
void SetCreationRace(void* widget, int index, bool sound) {
    const Race& r = kRaces[index];
    void* gc = Field<void*>(widget, 0x160);
    Field<int>(widget, 0x18C) = r.id;
    // For the others the screen keeps the species that the player already has.
    if (r.id >= kOurs) Field<int>(Field<void*>(gc, 0x8006D0), kSpecies) = Field<int>(widget, 0x194) & 1 ? r.female : r.male;
    if (sound) ((UiSound_t)Addr(0x484320))(gc, 0x55);
    ((Apply_t)Addr(0x42C080))(widget, 0);
}
static void __fastcall Hook_RacePrevious(void* widget) { Step(widget, -1); }
static void __fastcall Hook_RaceNext(void* widget) { Step(widget, 1); }
// Name on the screen: the game has a text for 0..7 (switch at 0x428F2B) and none for the others.
// They go through the last case, and the call that writes it asks here.
typedef void*(__cdecl * WriteText_t)(void* stream, const wchar_t* text);
static void* __cdecl Hook_RaceText(void* stream, const wchar_t* text) {
    static std::wstring name;
    void* widget = CreationWidget();
    int id = widget ? Field<int>(widget, 0x18C) : 0;
    if (id >= kOurs) { name = Widen(kRaces[IndexOf(id)].name); text = name.c_str(); }
    return ((WriteText_t)Addr(0x40E6F0))(stream, text);
}
static bool HookName() {
    auto code = (unsigned char*)Addr(0x428F2B);
    static const unsigned char expected[] = { 0x83, 0xF8, 0x07, 0x77, 0x4C };  // cmp eax, 7; ja 0x428F7C
    DWORD old;
    if (memcmp(code, expected, 5) != 0 || !PatchCallSite(0x428F74, 0x40E6F0, (void*)Hook_RaceText)) return false;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    code[4] = 0x38;  // ja 0x428F68
    VirtualProtect(code, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return true;
}
int RaceCount() { return g_creation ? kRaceCount : 8; }
bool RacesInCreation() { return g_creation; }
const char* RaceName(int id) { return kRaces[IndexOf(id)].name; }

// The hero stands with his back to the camera there: turns him when the screen opens.
void CreationFrame() {
    static DWORD last = 0, opened = 0;
    DWORD now = GetTickCount();
    if (!CharacterCreationVisible() || !Player()) return;
    if (now - last > 500) opened = now;
    last = now;
    if (now - opened < 1000) Field<float>(Player(), 0x30) = Field<float>(Gc(), 0x1AC) + 20;
}

// ---------------------------------------------------------------- during the game
// Faces and hairs that 0x42C080 offers, by species 0..16.
static const unsigned char kStyles[17][2] = { { 4, 10 }, { 6, 10 }, { 6, 15 }, { 6, 7 }, { 5, 6 }, { 5, 6 }, { 1, 1 }, { 2, 6 }, { 5, 6 },
                                              { 5, 3 }, { 5, 5 }, { 5, 10 }, { 5, 4 }, { 5, 5 }, { 4, 4 }, { 6, 6 }, { 6, 6 } };
static Choices g_before;     // to undo
static bool g_editing = false;

static Choices* Mine() { return Player() ? Field<Choices*>(Player(), 0x1D28) : nullptr; }
static void Rebuild() {  // world locked
    void* p = Player();
    Choices* c = Mine();
    if (!c) return;
    unsigned char blank[0x100];
    float life = Field<float>(p, kLife) / std::max(MaxLife(p), 1.0f);
    const void* fresh = ((void*(__thiscall*)(void*))Addr(0x428750))(blank);
    ((void(__thiscall*)(void*, const void*))Addr(0x459800))(&Field<char>(p, 0x78), fresh);
    ((Appearance_t)Addr(0x43F7C0))(&Field<int>(p, kSpecies), &Field<char>(p, 0x78), c);
    Field<float>(p, kLife) = life * MaxLife(p);
}

static bool Pick(const char* label, int* value, int count) {
    if (count < 2) return false;
    int v = *value % count + 1;
    if (!ui::Int(label, &v, 1, count, 1, "%d")) return false;
    *value = v - 1;
    return true;
}

static void LookDialog() {
    Choices* c = Mine();
    if (!InWorld() || !c) { CloseMenu(); return; }
    Lock lock;
    void* p = Player();
    if (!g_editing) { g_editing = true; g_before = *c; }
    // Face to the camera, standing still.
    if (!Field<unsigned char>(p, kAction)) Field<float>(p, 0x30) = Field<float>(Gc(), 0x1AC) + 15;
    ui::Text(ui::kCyan, "Aparência do personagem");
    static const char* names[kRaceCount];
    for (int i = 0; i < kRaceCount; ++i) names[i] = kRaces[i].name;
    bool changed = false;
    int race = IndexOf(c->race), gender = c->gender & 1;
    if (ui::Choice("Raça", &race, names, kRaceCount)) { c->race = kRaces[race].id; c->face = c->hair = 0; changed = true; }
    static const char* const genders[] = { "Masculino", "Feminino" };
    if (kRaces[race].male != kRaces[race].female && ui::Choice("Gênero", &gender, genders, 2)) { c->gender = (unsigned char)gender; changed = true; }
    int species = gender ? kRaces[race].female : kRaces[race].male;
    if (kRaces[race].id < kOurs) {
        changed |= Pick("Rosto", &c->face, kStyles[species][0]);
        changed |= Pick("Cabelo", &c->hair, kStyles[species][1]);
        static const char* const parts[] = { "Cor do cabelo: vermelho", "Cor do cabelo: verde", "Cor do cabelo: azul" };
        for (int i = 0; i < 3; ++i) {
            int v = c->colour[i];
            if (ui::Int(parts[i], &v, 0, 255, 15, "%d")) { c->colour[i] = (unsigned char)v; changed = true; }
        }
        ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(ui::Px(120), ui::Px(18)));
        ImGui::GetWindowDrawList()->AddRectFilled(a, ImVec2(a.x + ui::Px(120), a.y + ui::Px(18)), IM_COL32(c->colour[0], c->colour[1], c->colour[2], 255));
    } else ui::Note("Esta raça tem um visual só.");
    ui::Note("Muda só a aparência: classe, nível, itens e habilidades continuam iguais. Capacete e armadura cobrem parte do corpo.");
    if (memcmp(&g_before, c, sizeof(Choices)) != 0) {
        if (ui::Button("Voltar ao que era")) { *c = g_before; changed = true; }
        ImGui::SameLine();
    }
    if (changed) { Rebuild(); Sound(); }
}
void OpenLook() { g_editing = false; OpenDialog(LookDialog, true); }

void InstallRaces() {  // after InstallUiHooks, which checks the code of the arrows
    static const unsigned char look[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x30 }, arrow[] = { 0x56, 0x8B, 0xF1, 0x83, 0xEC, 0x08 };
    o_Appearance = (Appearance_t)DetourCode(Addr(0x43F7C0), look, sizeof(look), (void*)Hook_Appearance);
    if (o_Appearance) {
        g_creation = DetourCode(Addr(0x42BA60), arrow, sizeof(arrow), (void*)Hook_RacePrevious) != nullptr;
        g_creation = DetourCode(Addr(0x42BAB0), arrow, sizeof(arrow), (void*)Hook_RaceNext) != nullptr && g_creation;
    }
    bool name = g_creation && HookName();
    Log("Racas: aparencia=%s criacao=%s nome=%s (%d racas)", o_Appearance ? "ok" : "FALHOU", g_creation ? "ok" : "FALHOU", name ? "ok" : "FALHOU", kRaceCount);
}

} // namespace cwe
