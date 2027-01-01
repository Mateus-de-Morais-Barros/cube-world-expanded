// Cube World Expanded - keys and on-screen parts of the newer modules (campfires, ...)
#include "gameapi.h"
#include "gameui.h"

namespace cwe {
using namespace game;

// "G", "F6", "5"... -> virtual key; 0 = none
static int VkOf(const std::string& name) {
    if (name.size() == 1) {
        char c = name[0];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : 0;
    }
    if (name.size() >= 2 && (name[0] == 'F' || name[0] == 'f')) {
        int n = atoi(name.c_str() + 1);
        if (n >= 1 && n <= 12) return VK_F1 + n - 1;
    }
    return 0;
}

// 0 nothing, 1 tapped (on release when `hold`), 2 held for 0.8 s
static int KeyEvent(const std::string& name, bool hold = false) {
    static DWORD since[256];
    static bool used[256];
    int vk = VkOf(name);
    if (!vk) return 0;
    DWORD now = GetTickCount() | 1;
    if (GetAsyncKeyState(vk) & 0x8000) {
        if (!since[vk]) { since[vk] = now; used[vk] = !hold; return hold ? 0 : 1; }
        if (!used[vk] && now - since[vk] > 800) { used[vk] = true; return 2; }
        return 0;
    }
    bool tap = since[vk] && !used[vk];
    since[vk] = 0;
    return tap ? 1 : 0;
}

// ---------------------------------------------------------------- R on things of ours
// The game's own target comes first: somebody to talk to (gc+0x800A70), or an object it knows how
// to use (gc+0x800A84: zone x, zone y, index in the zone).
static int g_interact = 0;  // 1 board of a city, 2 mirror: asked by the key, opened by ModsUpdate

static bool GameTarget() {
    void* gc = Gc();
    void* who = Find(Field<int64_t>(gc, 0x800A70));
    if (who && Field<unsigned char>(who, kHostility) == 3) {
        int job = Field<unsigned char>(who, kClass);
        if ((job >= 1 && job <= 4) || job >= 0x80) return true;
    }
    const int* at = &Field<int>(gc, 0x800A84);
    if (at[0] < 0 || at[2] < 0) return false;
    typedef void*(__thiscall * ZoneAt_t)(void* world, int x, int y);
    void* zone = ((ZoneAt_t)Addr(0x434D10))(World(), at[0], at[1]);
    if (!zone || at[2] >= (int)((Field<char*>(zone, 0x10) - Field<char*>(zone, 0x0C)) / 0x188)) return false;
    int type = *(int*)(Field<char*>(zone, 0x0C) + at[2] * 0x188);
    return type == 0x01 || type == 0x0A || type == 0x13 || type == 0x41 || type == 0x45 || (type >= 0x47 && type <= 0x4D);
}
static int NearThing() {
    if (!InWorld() || InventoryOpen() || ShopOpen() || MenuOpen() || StrategyOn() || BuildPlacing()) return 0;
    int what = QuestAtBoard() ? 1 : MirrorNear() ? 2 : 0;
    if (!what) return 0;
    Lock lock;
    return GameTarget() ? 0 : what;
}
// The game writes "[R] Examine" over any object it has no use for (0x496EF7, edx = object): ours
// say what they do instead.
static bool g_aimed = false;  // our text is already there this frame
static const wchar_t* g_examine = nullptr;
static const wchar_t* __cdecl ExamineText(const int* object) {
    if (*object == kMirrorObject && MirrorNear()) { g_aimed = true; return L"[R] Mudar a apar\u00EAncia"; }
    if (*object == kBoardObject && QuestAtBoard()) { g_aimed = true; return L"[R] Banca de miss\u00F5es"; }
    return g_examine;
}
void InstallPrompts() {  // push text -> call to a piece of code that leaves the right one pushed
    auto code = (unsigned char*)Addr(0x496EF7);
    DWORD old;
    auto t = code[0] == 0x68 ? (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE) : nullptr;
    if (t && VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(&g_examine, code + 1, 4);
        void* fn = (void*)ExamineText;
        int n = 0;
        t[n++] = 0x52; t[n++] = 0xB8; memcpy(t + n, &fn, 4); n += 4;            // push edx; mov eax, ExamineText
        t[n++] = 0xFF; t[n++] = 0xD0; t[n++] = 0x83; t[n++] = 0xC4; t[n++] = 4;  // call eax; add esp, 4
        t[n++] = 0x87; t[n++] = 0x04; t[n++] = 0x24;                            // xchg [esp], eax: the text stays, eax = return address
        t[n++] = 0xFF; t[n++] = 0xE0;                                           // jmp eax
        int rel = (int)((ULONG_PTR)t - ((ULONG_PTR)code + 5));
        code[0] = 0xE8;
        memcpy(code + 1, &rel, 4);
        VirtualProtect(code, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), code, 5);
    }
    Log("Avisos na mira: %s", g_examine ? "ok" : "FALHOU");
}

void InteractKey(unsigned char* keys) {
    const int R = 0x13;
    static bool was = false, ours = false;
    bool now = (keys[R] & 0x80) != 0;
    if (now && !was && !TypingInGame()) { g_interact = NearThing(); ours = g_interact != 0; }
    if (!now) ours = false;
    was = now;
    if (ours) keys[R] = 0;
}

void ModsUpdate(bool focused) {  // once per frame, outside the world update
    ViewUpdate();
    CreationFrame();
    DungeonFrame();
    CampfireUpdate();
    MirrorUpdate();
    BuildUpdate(focused);
    TrainerUpdate();
    BedUpdate();
    StrategyUpdate(focused);
    bool accept = focused && !MenuOpen() && !TypingInGame() && InWorld();
    if (KeyEvent(Cfg().contractsKey)) {
        if (accept) OpenExpansion();
        else if (focused && MenuOpen() && !ImGui::GetIO().WantTextInput) CloseMenu();
    }
    if (KeyEvent(Cfg().missionKey)) {
        if (accept) { if (!DungeonKey()) OpenJournal(); }
        else if (focused && MenuOpen() && !ImGui::GetIO().WantTextInput) CloseMenu();
    }
    if (KeyEvent(Cfg().teamKey)) {
        if (accept) OpenTeam();
        else if (focused && MenuOpen() && !ImGui::GetIO().WantTextInput) CloseMenu();
    }
    if (g_interact) {
        int what = g_interact;
        g_interact = 0;
        if (accept) { if (what == 1) OpenBoard(); else OpenLook(); }
    }
    if (KeyEvent(Cfg().strategyKey) && accept) StrategyToggle();
    if (KeyEvent(Cfg().pathKey) && accept) PathPower();
}

bool ModsVisible() {
    char text[8];
    std::string name;
    int a, b, c;
    double x, y;
    return CampfirePrompt(text, sizeof(text)) || (MiniMapVisible() && (DungeonVisible() || MirrorNear() || QuestCount() || QuestBoard(&x, &y) || Cfg().path || StrategyOn() || ContractActive(&name, &a, &b, &c) || HuntNight(&a, &b) || WanderingBoss(&name, &a, &x, &y)));
}

static void CentredText(ImDrawList* dl, float y, ImU32 color, const char* text) {
    ImVec2 size = ImGui::CalcTextSize(text);
    dl->AddText(ImVec2((float)(int)((ImGui::GetIO().DisplaySize.x - size.x) * 0.5f), y), color, text);
}

void ModsDraw() {
    StrategyDraw();
    RaisedDraw();
    BossFightDraw();
    auto dl = ImGui::GetBackgroundDrawList();
    float h = ImGui::GetIO().DisplaySize.y;
    char text[256];
    if (CampfirePrompt(text, sizeof(text))) CentredText(dl, h - 215.0f, ui::kWhite, text);

    // Events, one line each, under the minimap and the box where the game shows a mission of its own.
    if (!MiniMapVisible() || BigMapVisible() || InventoryOpen() || ShopOpen()) return;
    float right = ImGui::GetIO().DisplaySize.x - ui::Px(20), y = 490.0f;
    auto line = [&](ImU32 color, const char* s) {
        ImVec2 size = ImGui::CalcTextSize(s);
        dl->AddText(ImVec2((float)(int)(right - size.x), y), color, s);
        y += ui::Px(26);
    };
    std::string name;
    int done, need, coins, level;
    double bx, by, bz;
    if (Cfg().missionTracker && ContractActive(&name, &done, &need, &coins)) {
        snprintf(text, sizeof(text), "%s (%d/%d)", name.c_str(), done, need);
        line(ui::kCyan, text);
    }
    bool urgent;
    float sx, sy;
    if (InWorld() && !MenuOpen() && QuestBoard(&bx, &by, &bz) && Distance2(bx, by) < 90 && ScreenPoint(bx, by, bz + 7, &sx, &sy)) {  // it looks like any other stand
        const char* sign = "Banca de missões";
        ImVec2 size = ImGui::CalcTextSize(sign);
        sy += sinf((float)(GetTickCount() % 1600) / 1600.0f * 6.2832f) * ui::Px(3);
        ui::Marker(dl, ImVec2(sx, sy - ui::Px(22)), ui::Px(13), IM_COL32(230, 180, 60, 255), "!");
        dl->AddText(ImVec2((float)(int)(sx - size.x * 0.5f), (float)(int)sy), IM_COL32(255, 210, 90, 255), sign);
    }
    bool aimed = g_aimed;
    g_aimed = false;
    if (int what = aimed ? 0 : NearThing()) CentredText(dl, h * 0.763f, ui::kWhite, what == 1 ? "[R] Banca de missões" : "[R] Mudar a aparência");
    if (InWorld() && DungeonLine(text, sizeof(text), &urgent)) line(urgent ? ui::kGreen : ui::kOrange, text);
    if (InWorld() && Cfg().missionTracker) for (int i = 0; QuestLine(i, text, sizeof(text), &urgent); ++i) line(urgent ? ui::kGreen : ui::kWhite, text);
    if (PathStatus(&done, &need, &coins)) {
        const char* who = Cfg().path == 1 ? "Espíritos" : "Erguidos";
        if (coins) snprintf(text, sizeof(text), "%s %d/%d  [%s] em %d s", who, done, need, Cfg().pathKey.c_str(), coins);
        else snprintf(text, sizeof(text), "%s %d/%d  [%s]", who, done, need, Cfg().pathKey.c_str());
        line(ui::kGreen, text);
    }
    if (HuntNight(&done, &need)) {
        snprintf(text, sizeof(text), done < need ? "Noite de caça (%d/%d)" : "Noite de caça: %d abatidos", done, need);
        line(ui::kOrange, text);
    }
    if (InWorld() && WanderingBoss(&name, &level, &bx, &by)) {
        double dx = bx - Coord(Player(), 0), dy = by - Coord(Player(), 1);
        snprintf(text, sizeof(text), "Chefe: %s nv %d a %d m", name.c_str(), level, (int)sqrt(dx * dx + dy * dy));
        line(IM_COL32(220, 120, 255, 255), text);
    }
}

bool ModsTab() {
    Config& c = Cfg();
    bool changed = false;
    char text[400];
    ui::Heading("Onde fica cada coisa");
    snprintf(text, sizeof(text), "%s: missões e contrato ativos. %s: equipe, com pets e contratados. %s: modo estratégia. "
             "Banca das cidades (R): missões e contratos. Mestre de classe (R): classe e caminho. "
             "Espelho (R): raça e aparência; há um em cada estalagem, e dá para construir o seu.", c.missionKey.c_str(), c.teamKey.c_str(), c.strategyKey.c_str());
    ui::Note(text);
    changed |= ui::Toggle("Missões na tela enquanto joga", &c.missionTracker);

    ui::Heading("Eventos");
    changed |= ui::Toggle("Noites de caça", &c.huntNight);
    ui::Hint("Em algumas noites, das 21:00 às 5:00, os monstros ficam maiores e mais fortes, valem o dobro de experiência e dão moedas. "
             "Derrote 8 numa noite para ganhar um item raro.");
    changed |= ui::Int("Chance por noite", &c.huntNightChance, 5, 100, 5, "%d%%");
    changed |= ui::IntOrOff("Chefe errante a cada", &c.bossMinutes, 5, 120, 5, "%d min", "desligado");
    ui::Hint("Um monstro da região vira chefe: o dobro do tamanho, mais vida e golpes avisados no chão. Aparece no mapa em roxo e deixa moedas, "
             "de meio a um nível de experiência (mais, se for de nível acima do seu) e um item raro.");
    changed |= ui::Toggle("Golpes avisados dos chefes", &c.bossAttacks);
    ui::Hint("Os chefes marcam uma área no chão antes de um golpe forte. Saia dela a tempo e o chefe fica tonto por 4 segundos, sofrendo o dobro do dano. Com metade da vida ele chama ajuda e ataca mais.");

    ui::Heading("Exploração");
    changed |= ui::Int("Alcance da lanterna", &c.lanternRange, 1, 4, 1, "%dx");
    ui::Heading("Construções");
    changed |= ui::Toggle("Construir", &c.campfires);
    ui::Hint("Abra a criação de itens (C): o painel à direita tem fogueira, cama, espelho e estações. Escolha o lugar e clique. Fogueiras e camas aparecem no mapa grande e dá para viajar até elas.");
    return changed;
}

} // namespace cwe
