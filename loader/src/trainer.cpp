// Cube World Expanded - class masters
//
// The middle of every city has a master of the warriors, one of the rangers and one of the mages:
// ordinary people (hostility 3) whose class (+0x140) is 1, 2 or 3 instead of a trade (0x80...).
// Talking to one does nothing in the alpha. Now it opens the game's ability panel (0x488C70) with
// a window of ours beside it, to take the master's class or change the specialization. No city
// has a master of the rogues: the ranger teaches both.
// The conversation starts at 0x4889E0; from 0x488A61 on, esi = who is being talked to.
#include "gameapi.h"
#include "gameui.h"
#include "imgui.h"

namespace cwe {
using namespace game;

static int64_t g_master = 0;
static int g_class = 0;  // class shown, 1..4

struct Branch { const char *name, *text, *first, *third; };
struct Class { const char *name, *plural, *second; Branch branch[2]; };
static const Class kClasses[] = {
    { "Guerreiro", "Guerreiros", "Ciclone", {
        { "Berserker", "Sua velocidade de ataque aumenta a cada golpe.", "Esmagar", "Frenesi de guerra" },
        { "Guardião", "25% mais vida, e o bloqueio com escudo dura o dobro.", "Esmagar", "Baluarte" } } },
    { "Arqueiro", "Arqueiros", "Recuo", {
        { "Batedor", "Ágil: seus ataques podem deixar o próximo especial com carga instantânea.", "Chute", "Agilidade" },
        { "Atirador de elite", "Tiros certeiros: a velocidade de ataque aumenta a cada acerto.", "Chute", "Mirar" } } },
    { "Mago", "Magos", "Escudo de mana", {
        { "Fogo", "Dano: queima os inimigos de longe.", "Explosão de fogo", "Teletransporte" },
        { "Água", "Cura: protege e recupera a vida do grupo.", "Corrente de cura", "Teletransporte" } } },
    { "Ladino", "Ladinos", "Espreitar", {
        { "Assassino", "Se esgueira e ataca sem ser visto.", "Interceptar", "Camuflagem" },
        { "Ninja", "Rápido, especialista em esquiva e contra-ataque.", "Interceptar", "Shuriken" } } },
};

static bool PanelOpen() { return Gc() && Field<unsigned char>(Gc(), 0x8008F1); }
static void TogglePanel() {
    typedef void(__thiscall * Toggle_t)(void* gc);
    ((Toggle_t)Addr(0x488C70))(Gc());
}

static void __cdecl OnTalk(void* creature) {
    if (!creature || Field<unsigned char>(creature, kHostility) != 3) return;
    if (TravelerTalk(creature)) return;
    int job = Field<unsigned char>(creature, kClass);
    if (job < 1 || job > 4) return;
    g_class = job == 2 && Field<unsigned char>(Player(), kClass) == 4 ? 4 : job;
    if (!PanelOpen()) TogglePanel();
    g_master = Field<int64_t>(creature, kId);  // last: without the panel, TrainerUpdate clears it
}

bool TrainerVisible() { return g_master && PanelOpen() && Player(); }

void TrainerUpdate() {
    if (!g_master) return;
    if (!Player() || !PanelOpen()) { g_master = 0; return; }
    Lock lock;
    void* master = Find(g_master);
    if (master && Distance(master, Player()) < 14) return;
    g_master = 0;
    TogglePanel();
}

static void Become(int job, int branch) {
    void* p = Player();
    bool other = Field<unsigned char>(p, kClass) != job;
    Lock lock;
    Field<unsigned char>(p, kClass) = (unsigned char)job;
    Field<unsigned char>(p, 0x141) = (unsigned char)branch;
    if (Field<float>(p, kLife) > MaxLife(p)) Field<float>(p, kLife) = MaxLife(p);
    TogglePanel();  // twice: the game's panel copies class and branch when it opens
    TogglePanel();
    char text[128];
    snprintf(text, sizeof(text), other ? "Agora você é %s (%s)" : "Especialização de %s: %s", kClasses[job - 1].name, kClasses[job - 1].branch[branch].name);
    OverlaySetStatus(text);
    Log("Mestre: classe %d especializacao %d", job, branch);
}

void TrainerDraw() {
    if (!TrainerVisible()) return;
    void* p = Player();
    ImGuiIO& io = ImGui::GetIO();
    // The game keeps its panel at 23% to 39% of the width; ours goes right after it.
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.396f, io.DisplaySize.y * 0.236f), ImGuiCond_Always);
    if (ui::Begin("###cwetrainer", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
        int mine = Field<unsigned char>(p, kClass), branch = Field<unsigned char>(p, 0x141);
        const Class& c = kClasses[g_class - 1];
        ImGui::PushTextWrapPos(ui::Px(560));
        ui::Text(ui::kCyan, "Mestre dos %s", c.plural);
        if (g_class == 2 || g_class == 4) {  // one master for both
            if (ui::Button("Arqueiro", ImVec2(0, 0), g_class == 2)) g_class = 2;
            ImGui::SameLine();
            if (ui::Button("Ladino", ImVec2(0, 0), g_class == 4)) g_class = 4;
        }
        if (mine >= 1 && mine <= 4) ui::Text(ui::kGrey, "Você é %s (%s)", kClasses[mine - 1].name, kClasses[mine - 1].branch[branch & 1].name);
        for (int b = 0; b < 2; ++b) {
            const Branch& x = c.branch[b];
            ImGui::PushID(b);
            ui::Heading(x.name);
            ImGui::TextWrapped("%s", x.text);
            ui::Text(ui::kGrey, "%s, %s, %s", x.first, c.second, x.third);
            if (mine == g_class && (branch & 1) == b) ui::Text(ui::kGreen, "É a sua");
            else {
                char label[96];
                if (mine == g_class) snprintf(label, sizeof(label), "Mudar para %s", x.name);
                else snprintf(label, sizeof(label), "Virar %s (%s)", c.name, x.name);
                if (ui::Button(label)) Become(g_class, b);
            }
            ImGui::PopID();
        }
        // The path does not depend on the class: every master teaches it.
        static const char* const paths[] = { "Nenhum", "Invocador", "Necromante" };
        ui::Heading("Caminho");
        for (int i = 0; i < 3; ++i) {
            if (i) ImGui::SameLine();
            if (ui::Button(paths[i], ImVec2(0, 0), Cfg().path == i) && Cfg().path != i) { Cfg().path = i; ConfigSave(); }
        }
        const char* key = Cfg().pathKey.c_str();
        if (Cfg().path == 1) ImGui::TextWrapped("Pets e aliados causam 50%% mais dano e sofrem 35%% menos. A tecla %s chama até %d espíritos dos seus pets por 60 s.", key, MostSpirits());
        else if (Cfg().path == 2) ImGui::TextWrapped("O que você ou a equipe derrota se ergue e luta por você por 90 s, até %d ao mesmo tempo. A tecla %s devolve todos e cura você.", MostRaised(), key);
        else ImGui::TextWrapped("Invocador chama espíritos dos seus pets. Necromante ergue os monstros derrotados.");
        ui::Note("De graça. Nível, itens e pontos de habilidade continuam os mesmos.");
        ImGui::PopTextWrapPos();
    }
    ui::End();
}

void InstallTrainer() {
    auto code = (unsigned char*)Addr(0x488A61);
    static const unsigned char expected[] = { 0x8A, 0x86, 0x40, 0x01, 0x00, 0x00 };  // mov al, [esi+140h]
    bool ok = memcmp(code, expected, 6) == 0;
    auto t = ok ? (unsigned char*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE) : nullptr;
    DWORD old;
    if (t && VirtualProtect(code, 6, PAGE_EXECUTE_READWRITE, &old)) {
        void* fn = (void*)OnTalk;
        int n = 0;
        t[n++] = 0x60; t[n++] = 0x56;                                    // pushad; push esi
        t[n++] = 0xB8; memcpy(t + n, &fn, 4); n += 4;                    // mov eax, OnTalk
        t[n++] = 0xFF; t[n++] = 0xD0; t[n++] = 0x83; t[n++] = 0xC4; t[n++] = 4; t[n++] = 0x61;  // call eax; add esp, 4; popad
        memcpy(t + n, expected, 6); n += 6;
        t[n++] = 0xC3;
        int rel = (int)((ULONG_PTR)t - ((ULONG_PTR)code + 5));
        code[0] = 0xE8;
        memcpy(code + 1, &rel, 4);
        code[5] = 0x90;
        VirtualProtect(code, 6, old, &old);
        FlushInstructionCache(GetCurrentProcess(), code, 6);
    } else ok = false;
    Log("Mestres de classe: conversa=%s", ok ? "ok" : "FALHOU");
}

} // namespace cwe
