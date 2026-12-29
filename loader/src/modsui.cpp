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

void ModsUpdate(bool focused) {  // once per frame, outside the world update
    ViewUpdate();
    CampfireUpdate();
    BuildUpdate(focused);
    TrainerUpdate();
    StrategyUpdate(focused);
    bool accept = focused && !MenuOpen() && !TypingInGame() && InWorld();
    if (KeyEvent(Cfg().contractsKey)) {
        if (accept) OpenExpansion();
        else if (focused && MenuOpen() && !ImGui::GetIO().WantTextInput) CloseMenu();
    }
    if (KeyEvent(Cfg().missionKey)) {
        if (accept) { if (!QuestKey() && !DungeonKey()) OverlaySetStatus("Aqui não há masmorra nem banca de missões"); }
        else if (focused && MenuOpen() && !ImGui::GetIO().WantTextInput) CloseMenu();
    }
    if (KeyEvent(Cfg().strategyKey) && accept) StrategyToggle();
    if (KeyEvent(Cfg().pathKey) && accept) PathPower();
}

bool ModsVisible() {
    char text[8];
    std::string name;
    int a, b, c;
    double x, y;
    return CampfirePrompt(text, sizeof(text)) || (MiniMapVisible() && (DungeonVisible() || QuestCount() || QuestBoard(&x, &y) || Cfg().path || StrategyOn() || ContractActive(&name, &a, &b, &c) || HuntNight(&a, &b) || WanderingBoss(&name, &a, &x, &y)));
}

static void CentredText(ImDrawList* dl, float y, ImU32 color, const char* text) {
    ImVec2 size = ImGui::CalcTextSize(text);
    dl->AddText(ImVec2((float)(int)((ImGui::GetIO().DisplaySize.x - size.x) * 0.5f), y), color, text);
}

void ModsDraw() {
    StrategyDraw();
    RaisedDraw();
    auto dl = ImGui::GetBackgroundDrawList();
    float h = ImGui::GetIO().DisplaySize.y;
    char text[256];
    if (CampfirePrompt(text, sizeof(text))) CentredText(dl, h - 215.0f, ui::kWhite, text);

    // Events, one line each, under the minimap and the box where the game shows a mission of its own.
    if (!MiniMapVisible() || BigMapVisible()) return;
    float right = ImGui::GetIO().DisplaySize.x - ui::Px(20), y = 490.0f;
    auto line = [&](ImU32 color, const char* s) {
        ImVec2 size = ImGui::CalcTextSize(s);
        dl->AddText(ImVec2((float)(int)(right - size.x), y), color, s);
        y += ui::Px(26);
    };
    std::string name;
    int done, need, coins, level;
    double bx, by;
    if (ContractActive(&name, &done, &need, &coins)) {
        snprintf(text, sizeof(text), "%s (%d/%d)", name.c_str(), done, need);
        line(ui::kCyan, text);
    }
    bool urgent;
    if (QuestAtBoard()) { snprintf(text, sizeof(text), "[%s] Banca de missões", Cfg().missionKey.c_str()); CentredText(dl, h - 240.0f, ui::kWhite, text); }
    else if (InWorld() && DungeonLine(text, sizeof(text), &urgent)) line(urgent ? ui::kGreen : ui::kOrange, text);
    if (InWorld()) for (int i = 0; QuestLine(i, text, sizeof(text), &urgent); ++i) line(urgent ? ui::kGreen : ui::kWhite, text);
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
    std::string offer;
    int done, need, coins;
    if (InWorld()) {
        ui::Heading("Missões das cidades");
        QuestList();
        ui::Heading("Masmorras");
        int wins, best = DungeonRecord(&wins);
        ui::Text(ui::kWhite, "Vencidas: %d, maior dificuldade: %s", wins, DungeonDifficulty(best));
        snprintf(text, sizeof(text), "Ruínas, catacumbas, palácios, árvores e rochas gigantes: entre e aperte %s para um desafio no seu nível, com 1 de 3 prêmios.", c.missionKey.c_str());
        ui::Note(text);
    }
    ui::Heading("Contratos");
    if (ContractActive(&offer, &done, &need, &coins)) {
        ui::Text(ui::kWhite, "%s: %d de %d", offer.c_str(), done, need);
        ui::Text(ui::kGrey, "Recompensa: %d moedas e um item", coins);
        if (ui::Button("Desistir")) ContractDrop();
    } else if (InWorld()) {
        if (!ContractOffer(0, &offer, &coins)) ContractsRefresh();
        for (int i = 0; i < 3; ++i) {
            if (!ContractOffer(i, &offer, &coins)) continue;
            ImGui::PushID(i);
            if (ui::Button("Aceitar")) ContractAccept(i);
            ImGui::PopID();
            ImGui::SameLine();
            ui::Text(ui::kWhite, "%s (%d moedas)", offer.c_str(), coins);
        }
        if (ui::Button("Outras ofertas")) ContractsRefresh();
    } else ui::Note("Entre em um mundo para ver as ofertas.");
    snprintf(text, sizeof(text), "A tecla %s abre esta página. Todo contrato dá também um item, e o que os seus pets derrotam também conta.", c.contractsKey.c_str());
    ui::Note(text);

    ui::Heading("Eventos");
    changed |= ui::Toggle("Noites de caça", &c.huntNight);
    ui::Hint("Em algumas noites, das 21:00 às 5:00, os monstros ficam maiores e mais fortes, valem o dobro de experiência e dão moedas. "
             "Derrote 8 numa noite para ganhar um item raro.");
    changed |= ui::Int("Chance por noite", &c.huntNightChance, 5, 100, 5, "%d%%");
    changed |= ui::IntOrOff("Chefe errante a cada", &c.bossMinutes, 5, 120, 5, "%d min", "desligado");
    ui::Hint("Um monstro da região vira chefe: o dobro do tamanho, 6 vezes mais vida. Aparece no mapa em roxo e deixa moedas, "
             "pelo menos meio nível de experiência e um item raro.");

    ui::Heading("Caminho");
    const char* paths[] = { "Nenhum", "Invocador", "Necromante" };
    if (c.path < 0 || c.path > 2) c.path = 0;
    changed |= ui::Choice("Seguir o caminho do", &c.path, paths, 3);
    snprintf(text, sizeof(text), "Invocador: seus pets e aliados causam 50%% mais dano e sofrem 35%% menos; a tecla %s chama espíritos dos seus pets por 60 s. "
             "Necromante: os monstros que você ou o grupo derrota se erguem e lutam por você por 90 s; a tecla %s devolve todos e cura você.", c.pathKey.c_str(), c.pathKey.c_str());
    ui::Hint(text);
    if (InWorld()) ui::Text(ui::kGrey, "No seu nível: até %d espíritos (+1 a cada 10 níveis) ou %d erguidos (+1 a cada 8)", MostSpirits(), MostRaised());

    ui::Heading("Grupo contratado");
    if (InWorld()) {
        for (int i = 0; i < kMercenaries; ++i) {
            int job, seconds;
            float life, most;
            if (!MercenaryAt(i, &job, &life, &most, &seconds)) continue;
            ImGui::PushID(100 + i);
            if (ui::Button("Dispensar")) DismissMercenary(i);
            ImGui::PopID();
            ImGui::SameLine();
            if (seconds) ui::Text(ui::kRed, "%s: volta em %d s", MercenaryJob(job), seconds);
            else ui::Text(ui::kWhite, *MercenaryName(i) ? "%s (%s): vida %.0f de %.0f" : "%s%s: vida %.0f de %.0f", *MercenaryName(i) ? MercenaryName(i) : MercenaryJob(job), *MercenaryName(i) ? MercenaryJob(job) : "", life, most);
        }
        ui::Text(ui::kGrey, "Contratar por %d moedas:", MercenaryPrice());
        for (int job = 0; job < 4; ++job) {
            if (job) ImGui::SameLine();
            if (ui::Button(MercenaryJob(job))) HireMercenary(job);
        }
        snprintf(text, sizeof(text), "Viajantes que você encontra sozinhos pelo mundo custam metade: fale com eles (R). Até 4 aliados, no seu nível. Quem cai volta em 60 segundos. A tecla %s abre o modo estratégia: câmera de cima e solta (WASD ou borda da tela), "
                 "seleção com o botão esquerdo e ordens com o direito. Vale também para os pets, espíritos e erguidos.", c.strategyKey.c_str());
        ui::Note(text);
    }

    ui::Heading("Exploração");
    changed |= ui::Int("Alcance da lanterna", &c.lanternRange, 1, 4, 1, "%dx");
    ui::Heading("Construções");
    changed |= ui::Toggle("Construir", &c.campfires);
    ui::Hint("Abra a criação de itens (C): o painel à direita tem fogueira, cama e estações. Escolha o lugar e clique. Fogueiras e camas aparecem no mapa grande e dá para viajar até elas.");
    return changed;
}

} // namespace cwe
