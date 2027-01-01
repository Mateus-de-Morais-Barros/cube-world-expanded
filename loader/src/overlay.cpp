// Cube World Expanded - in-game overlay (Dear ImGui)
//
// F9 (configurable) opens the settings menu. While it is open the game receives no
// input. Also draws the FPS counter and short notifications (screenshots, backups).
#include "common.h"
#include <cmath>
#include <cstdio>
#include <d3d9.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "imgui.h"
#include "gameui.h"
#include "backends/imgui_impl_dx9.h"
#include "backends/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace cwe {

void InputMenuToggled(bool open);
static void DevResult(const char* text);
void ScreenshotsOpenFolder();
void BackupsOpenFolder();

static bool g_ready = false;        // ImGui context + win32 backend
static bool g_dx9Ready = false;     // dx9 backend bound to the current device
static IDirect3DDevice9* g_dev = nullptr;
static HWND g_hwnd = nullptr;
static bool g_menu = false;
static bool g_keyDown[256] = {};
static char g_status[256] = "";
static double g_statusUntil = 0;
static bool g_dirty = false;        // settings changed since last save
static ImFont* g_fontBold = nullptr; // game-styled panel and buttons
static bool g_panelWasVisible = false;
static int g_forceTab = -1;         // tab selected by a dev command
static bool g_shotAfterOverlay = false;

bool MenuOpen() { return g_menu; }

static double NowSec() {
    static LARGE_INTEGER f = {};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return (double)t.QuadPart / f.QuadPart;
}

void OverlaySetStatus(const char* text) {
    lstrcpynA(g_status, text, sizeof(g_status));
    g_statusUntil = NowSec() + 3.5;
}

static void LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x2013, 0x2026, 0 };  // Latin-1 + dashes/ellipsis
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    std::string fonts = Narrow(win) + "\\Fonts\\";
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (wchar_t* slash = wcsrchr(exe, L'\\')) slash[1] = 0;
    if (GameStyleFont(Narrow(exe).c_str(), &g_fontBold)) { Log("Fonte do menu: a do jogo"); return; }
    float size = 17.0f * Cfg().uiScale;
    const char* candidates[] = { "segoeui.ttf", "tahoma.ttf", "arial.ttf" };
    for (auto f : candidates) {
        std::string p = fonts + f;
        if (GetFileAttributesA(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        if (io.Fonts->AddFontFromFileTTF(p.c_str(), size, nullptr, ranges)) {
            Log("Fonte do menu: %s", f);
            const char* bold[] = { "segoeuib.ttf", "tahomabd.ttf", "arialbd.ttf" };
            for (auto b : bold) {
                std::string bp = fonts + b;
                if (GetFileAttributesA(bp.c_str()) != INVALID_FILE_ATTRIBUTES &&
                    (g_fontBold = io.Fonts->AddFontFromFileTTF(bp.c_str(), size * 1.1f, nullptr, ranges))) break;
            }
            return;
        }
    }
    ImFontConfig cfg; cfg.SizePixels = 13.0f * Cfg().uiScale;
    io.Fonts->AddFontDefault(&cfg);
}

void OverlayOnCreateDevice(IDirect3DDevice9* dev, HWND hwnd) {
    if (!g_ready) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        static std::string iniPath = Narrow(CweDir()) + "imgui.ini";
        io.IniFilename = iniPath.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        GameStyleSetup();
        LoadFonts();
        ImGui_ImplWin32_Init(hwnd);
        g_ready = true;
        g_hwnd = hwnd;
    }
    if (g_dx9Ready) ImGui_ImplDX9_Shutdown();  // the game recreated its device
    ImGui_ImplDX9_Init(dev);
    g_dx9Ready = true;
    g_dev = dev;
    OverlaySetStatus("Cube World Expanded " CWE_VERSION " ativo - F9 abre o menu");
}

void OverlayOnReset(bool before) {
    if (!g_dx9Ready) return;
    if (before) ImGui_ImplDX9_InvalidateDeviceObjects();
    else ImGui_ImplDX9_CreateDeviceObjects();
}

static bool KeyPressed(int vk) {
    bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool pressed = down && !g_keyDown[vk & 0xFF];
    g_keyDown[vk & 0xFF] = down;
    return pressed;
}

static bool g_dialogAside = false;
static void (*g_dialog)() = nullptr;  // drawn instead of the settings

static void SetMenu(bool open) {
    if (!open) g_dialog = nullptr;
    if (open == g_menu) return;
    g_menu = open;
    ImGuiIO& io = ImGui::GetIO();
    
    if (open) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    if (!StrategyOn()) InputMenuToggled(open);  // the strategy mode already has the mouse
    if (!open && g_dirty) { ConfigSave(); g_dirty = false; }
}

static bool PanelVisible() { return Cfg().optionsPanel && GameOptionsVisible(); }
static bool RandomButtonVisible() { return Cfg().randomizeButton && CharacterCreationVisible(); }
static bool CraftSelectorVisible() { return (Cfg().craftQuantity || Cfg().campfires) && CraftScreenVisible(); }
static bool ShopButtonVisible() { return Cfg().sellWorse && ShopOpen(); }
static bool AnyEmbedded() { return PanelVisible() || RandomButtonVisible() || CraftSelectorVisible() || ShopButtonVisible() || InventoryOpen() || BigMapVisible() || TrainerVisible(); }

// Menu opened with the right button on the big map.
static bool g_mapMenu = false;
static ImVec2 g_mapMenuPos;
static double g_mapX = 0, g_mapY = 0;
static int g_mapWaypoint = -1;  // waypoint under the click (-1 = none, 0 = last death)
static bool g_mapVisited = false;
static std::string g_mapCity;   // city under the click: always there, never on the minimap

static void MapMenuOpen(ImVec2 pos) {
    g_mapMenu = ScreenToMap(pos.x, pos.y, &g_mapX, &g_mapY);
    g_mapMenuPos = pos;
    g_mapWaypoint = -1;
    g_mapVisited = BeenThere(g_mapX, g_mapY);
    float best = 22.0f;
    for (auto& w : Waypoints()) {
        float x, y;
        if (!MapToScreen(true, w.x, w.y, &x, &y)) continue;
        float d = hypotf(x - pos.x, y - pos.y);
        if (d < best) { best = d; g_mapWaypoint = w.number; g_mapVisited = w.visited != 0 || BeenThere(w.x, w.y); g_mapX = w.x; g_mapY = w.y; }
    }
    g_mapCity.clear();
    if (g_mapWaypoint >= 0) return;
    best = 60.0f;  // the game's icon and name are large
    for (auto& c : VisitedCities()) {
        float x, y;
        if (!MapToScreen(true, c.x, c.y, &x, &y)) continue;
        float d = hypotf(x - pos.x, y - pos.y);
        if (d < best) { best = d; g_mapCity = c.name; g_mapVisited = true; g_mapX = c.x; g_mapY = c.y; }
    }
    if (best > 22.0f) best = 22.0f;
    for (auto& c : Campfires()) {
        float x, y;
        if (!MapToScreen(true, c.x, c.y, &x, &y)) continue;
        float d = hypotf(x - pos.x, y - pos.y);
        if (d < best) { best = d; g_mapCity = c.name; g_mapVisited = true; g_mapX = c.x; g_mapY = c.y; }
    }
}

static bool g_petClick = false;  // Shift + right click on a pet: the game must not see that click

bool OverlayWantsMouse() {
    if (g_petClick && !(GetAsyncKeyState(VK_RBUTTON) & 0x8000)) g_petClick = false;
    if (g_petClick) return true;
    return g_ready && !g_menu && AnyEmbedded() && ImGui::GetIO().WantCaptureMouse;
}

static bool g_escape = false;

LRESULT OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool* handled) {
    *handled = false;
    if (!g_ready) return 0;
    if (!g_menu) {
        // Our panel beside the game's options / the creation button: share the mouse with
        // the game and only keep clicks that land on our widgets.
        if (msg == WM_RBUTTONDOWN && (wp & MK_SHIFT) && EquipHoveredPet()) {
            g_petClick = true;
            *handled = true;
            return 0;
        }
        if (msg == WM_RBUTTONUP && g_petClick) { *handled = true; return 0; }
        if (StrategyOn()) {
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
            if (msg == WM_SETCURSOR) { SetCursor(nullptr); *handled = true; return TRUE; }
            if (msg == WM_KEYDOWN && wp == VK_ESCAPE) g_escape = true;
            if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) *handled = true;
            return 0;
        }
        if (!AnyEmbedded()) return 0;
        bool mouse = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
        if (!mouse) return 0;
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        if (BigMapVisible() && !ImGui::GetIO().WantCaptureMouse) {
            if (msg == WM_RBUTTONDOWN) MapMenuOpen(ImGui::GetIO().MousePos);
            if (msg == WM_LBUTTONDOWN) g_mapMenu = false;
            if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) { *handled = true; return 0; }
        }
        bool click = msg != WM_MOUSEMOVE;
        if (click && ImGui::GetIO().WantCaptureMouse) { *handled = true; return 0; }
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) g_escape = true;  // closes the panel on the next frame
    ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
    bool input = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_INPUT;
    if (input) { *handled = true; return 0; }
    if (msg == WM_SETCURSOR) { SetCursor(nullptr); *handled = true; return TRUE; }
    return 0;
}

// ---------------------------------------------------------------- widgets
static void TabVideo() {
    Config& c = Cfg();
    if (ui::Toggle("Tela cheia sem borda", &c.borderless)) g_dirty = true;
    ui::Hint("A janela cobre o monitor inteiro sem borda. Alt+Tab instantâneo e o segundo monitor continua livre. "
             "Use a mesma resolução do monitor nas opções do jogo para a imagem ficar nítida.");
    if (ui::IntOrOff("Limite de FPS", &c.fpsLimit, 30, 360, 1, "%d FPS", "sem limite")) g_dirty = true;
    ui::Hint("Limite do Cube World Expanded, além do limite do próprio jogo. Vale na hora.");
    const char* an[] = { "Desligado", "2x", "4x", "8x", "16x" };
    int anIdx = c.anisotropy <= 1 ? 0 : c.anisotropy <= 2 ? 1 : c.anisotropy <= 4 ? 2 : c.anisotropy <= 8 ? 3 : 4;
    if (ui::Choice("Filtro anisotrópico", &anIdx, an, 5)) {
        const int vals[] = { 0, 2, 4, 8, 16 }; c.anisotropy = vals[anIdx]; g_dirty = true;
    }
    ui::Hint("Texturas mais nítidas vistas de lado. Vale na hora.");

    ui::Heading("Luz e sombras");
    const char* sh[] = { "Desligadas", "Baixa", "Média", "Alta", "Ultra" };
    if (ui::Choice("Sombras", &c.shadows, sh, 5)) g_dirty = true;
    ui::Hint("Sombras do sol, que andam com a hora do dia. Vale na hora. Se o FPS cair, baixe um nível.");
    if (ui::Toggle("Luz melhorada", &c.softLight)) g_dirty = true;
    ui::Hint("Sol mais quente e luz azulada do céu nas partes na sombra. Desligada = a luz original do jogo.");

    ui::Heading("Visão");
    if (ui::IntOrOff("Distância de visão", &c.renderDistance, 10, 300, 10, "%d%%", "a do jogo")) g_dirty = true;
    ui::Hint("Quanto terreno fica carregado. Vale na hora: aumentar leva alguns segundos para o mundo aparecer. "
             "O menu do jogo vai só até 100%; acima de 150% pode pesar.");
    if (int blocks = ViewBlocks()) {
        char now[32];
        snprintf(now, sizeof(now), "%d blocos", blocks);
        ui::Value("Terreno à vista", now);
    }
    if (ui::Toggle("Neblina", &c.fog)) g_dirty = true;
    ui::Hint("Sem neblina, dá para ver a borda onde o terreno carregado termina.");
    if (c.fog && ui::Int("Distância da neblina", &c.fogDistance, 25, 300, 25, "%d%%")) g_dirty = true;
    ui::Hint("100% = a do jogo, que cobre a borda do terreno. Menos = mais fechada. Mais = mais longe, e a borda aparece.");

    ui::Heading("Vale ao reiniciar o jogo");
    const char* vs[] = { "O jogo decide", "Desligado", "Ligado" };
    int v = c.vsync + 1;
    if (ui::Choice("VSync", &v, vs, 3)) { c.vsync = v - 1; g_dirty = true; }
    const char* aa[] = { "O jogo decide", "Desligado", "2x", "4x", "8x" };
    int aaIdx = c.msaa < 0 ? 0 : c.msaa < 2 ? 1 : c.msaa < 4 ? 2 : c.msaa < 8 ? 3 : 4;
    if (ui::Choice("Antisserrilhado", &aaIdx, aa, 5)) {
        const int vals[] = { -1, 0, 2, 4, 8 }; c.msaa = vals[aaIdx]; g_dirty = true;
    }
    if (ui::IntOrOff("FPS máximo do jogo", &c.gameMaxFps, 30, 360, 1, "%d FPS", "o do jogo")) g_dirty = true;
    ui::Hint("O jogo trava em 111 FPS por padrão. Suba para monitores de 144 Hz ou mais.");

    ui::Heading("Na tela");
    if (ui::Toggle("Abrir junto das opções", &c.optionsPanel)) g_dirty = true;
    ui::Hint("Mostra este painel ao lado da tela de opções do jogo.");
    if (ui::Toggle("Fundo ilustrado no menu", &c.titleBackground)) g_dirty = true;
    ui::Hint("Imagem atrás da tela inicial. Troque pela sua em cwe\\background.jpg ou .png.");
    if (ui::Toggle("Botão Aleatório", &c.randomizeButton)) g_dirty = true;
    ui::Hint("Sorteia a aparência na criação de personagem.");
    if (ui::Toggle("Mostrar FPS", &c.showFps)) g_dirty = true;
    if (c.showFps) {
        const char* corners[] = { "Acima, à esquerda", "Acima, à direita", "Abaixo, à esquerda", "Abaixo, à direita" };
        if (ui::Choice("Canto do FPS", &c.fpsCorner, corners, 4)) g_dirty = true;
    }
}

static void TabSound() {
    Config& c = Cfg();
    if (ui::Percent("Volume geral", &c.soundMaster, 5)) { g_dirty = true; SoundSample(-1); }
    ui::Hint("Vale para todos os sons. Em 0% o jogo fica mudo.");
    if (GameSoundVolume() < 100) {
        char text[120];
        snprintf(text, sizeof(text), "O \"Volume dos efeitos\" nas opções do jogo está em %d%% e também diminui tudo.", GameSoundVolume());
        ui::Note(text);
    }

    ui::Heading("Por tipo");
    static const struct { const char *name, *hint; } kinds[kSoundKinds] = {
        { "Combate", "Golpes, flechas, escudo, explosões e armadilhas." },
        { "Gemidos de dor", "O som que personagens e monstros fazem quando levam dano." },
        { "Magia", "Bolas de fogo, água, curas, escudos mágicos e carregar o golpe." },
        { "Vozes", "A fala dos personagens e os gritos." },
        { "Passos e movimento", "Andar, rolar e nadar." },
        { "Ambiente", "Pássaros, grilos, corujas, portões e alavancas." },
        { "Itens e menus", "Moedas, itens, poções, craft, cliques, subir de nível e missão completa." } };
    for (int i = 0; i < kSoundKinds; ++i) {
        if (ui::Percent(kinds[i].name, &c.soundKinds[i], 5)) { g_dirty = true; SoundSample(i); }
        ui::Hint(kinds[i].hint);
    }
    if (ui::Button("Tudo em 100%")) {
        c.soundMaster = 100;
        for (int& v : c.soundKinds) v = 100;
        g_dirty = true;
    }
}

static void SectionTime() {
    Config& c = Cfg();
    ui::Heading("Tempo");
    int h, m;
    if (GameTime(&h, &m)) {
        static int target = 7;
        char now[16];
        snprintf(now, sizeof(now), "%02d:%02d", h, m);
        ui::Value("Agora", now);
        ui::Int("Esperar até", &target, 0, 23, 1, "%02d:00");
        ui::Hint("Adianta o relógio do mundo: um dia inteiro passa em cerca de 12 segundos. "
                 "O mundo continua ativo enquanto isso, então espere num lugar seguro.");
        if (Waiting()) {
            if (ui::Button("Parar")) WaitUntilHour(-1.0f);
        } else if (ui::Button("Esperar")) {
            WaitUntilHour((float)target);
        }
        ImGui::SameLine();
        if (ui::Button("Manhã")) WaitUntilHour(7.0f);
        ImGui::SameLine();
        if (ui::Button("Tarde")) WaitUntilHour(12.0f);
        ImGui::SameLine();
        if (ui::Button("Noite")) WaitUntilHour(20.0f);
    } else {
        ui::Note("Esperar até uma hora: disponível dentro do seu mundo.");
    }
    if (ui::Int("Velocidade do dia", &c.timeSpeed, 1, 100, 1, "%dx")) g_dirty = true;
    ui::Hint("1x = normal (um dia dura cerca de 2h24). 10x = igual a quando você dorme.");
}

static std::string PetName(const PetStatus& pet) { return pet.name[0] ? std::string(pet.name) : SpeciesName(pet.species); }

static void SectionPet() {
    ui::Heading("Pets");
    ui::Hint("Abrem nos níveis 5, 10 e 20, ao lado do espaço de mascote do inventário. Arraste um pet até "
             "o slot ou use Shift + botão direito nele. Os pets dos slots seguem, lutam e ganham "
             "experiência. Para tirar, clique no slot (botão direito devolve ao inventário).");
    if (ui::Toggle("Pets defendem você", &Cfg().petsDefend)) g_dirty = true;
    ui::Hint("Todos os pets atacam também os monstros que batem em você. Desligado: só os que você ataca, como no jogo original.");
    for (int i = 0; i < kPetSlots; ++i) {
        PetStatus pet = PetSlot(i);
        char label[24], text[96];
        snprintf(label, sizeof(label), "Slot %d", i + 1);
        if (!pet.unlocked && !pet.state) snprintf(text, sizeof(text), "abre no nível %d", pet.unlockLevel);
        else if (!pet.state) snprintf(text, sizeof(text), "vazio");
        else snprintf(text, sizeof(text), "%s nv %d%s", PetName(pet).c_str(), pet.level, pet.state == 3 ? " (desmaiado)" : "");
        ui::Value(label, text);
    }
}

static void SectionDifficulty() {
    Config& c = Cfg();
    ui::Heading("Dificuldade");
    if (ui::Button("Fácil")) { c.mobHealth = 0.75f; c.mobDamage = 0.5f; g_dirty = true; }
    ImGui::SameLine();
    if (ui::Button("Normal")) { c.mobHealth = c.mobDamage = c.lootAmount = 1.0f; g_dirty = true; }
    ImGui::SameLine();
    if (ui::Button("Difícil")) { c.mobHealth = 2.0f; c.mobDamage = 1.5f; g_dirty = true; }
    ImGui::SameLine();
    if (ui::Button("Brutal")) { c.mobHealth = 4.0f; c.mobDamage = 2.5f; g_dirty = true; }
    if (ui::Float("Vida dos monstros", &c.mobHealth, 0.25f, 10.0f, 0.25f, "%.2fx")) g_dirty = true;
    ui::Hint("Vale por completo para monstros novos. Os que já existem ficam com a vida que tinham.");
    if (ui::Float("Dano dos monstros", &c.mobDamage, 0.0f, 10.0f, 0.25f, "%.2fx")) g_dirty = true;
    if (ui::Float("Itens que eles soltam", &c.lootAmount, 0.0f, 10.0f, 0.25f, "%.2fx")) g_dirty = true;
    const char* mount[] = { "Regra do jogo", "Recarrega sozinha", "Ilimitada" };
    if (ui::Choice("Energia da montaria", &c.mountEnergy, mount, 3)) g_dirty = true;
    if (ui::Toggle("Asa delta livre", &c.freeGlider)) g_dirty = true;
    ui::Hint("Voa para onde a câmera aponta: descer ganha velocidade, subir gasta. Segure ESPAÇO para acelerar, até para cima, gastando estamina. S freia.");
    if (c.freeGlider && ui::Float("Aceleração da asa delta", &c.gliderBoost, 1.0f, 4.0f, 0.25f, "%.2fx")) g_dirty = true;
    if (ui::Int("Custo da viagem rápida", &c.travelCost, 0, 50, 1, "%d cobre")) g_dirty = true;
    ui::Hint("Preço a cada 100 blocos de distância.");
    if (ui::Toggle("Marcar a última morte", &c.deathMarker)) g_dirty = true;
    if (ui::Toggle("Vender itens fracos", &c.sellWorse)) g_dirty = true;
    ui::Hint("Botão nas lojas que vende de uma vez os equipamentos da mochila com poder menor que o seu.");
}

static void SectionStats() {
    ui::Heading("Atributos dos itens");
    ui::Value("Dano (DMG)", "dano da arma");
    ui::Value("Vida (HP)", "vida máxima");
    ui::Value("Armadura (ARMOR)", "menos dano físico");
    ui::Value("Resist. mágica (RESI)", "menos dano mágico");
    ui::Value("Chance crítica (CRIT)", "golpes críticos");
    ui::Value("Vel. de ataque (TEMPO)", "golpes mais rápidos");
    ui::Value("Regeneração (REG)", "recuperação");
}

static void TabWorld() {
    Config& c = Cfg();
    SectionDifficulty();
    SectionPet();
    ui::Heading("Câmera");
    if (ui::Toggle("Ver através do cenário", &c.cutaway)) g_dirty = true;
    ui::Hint("Paredes, árvores e tetos entre a câmera e o personagem somem em volta dele. "
             "A câmera também deixa de se aproximar quando encosta em uma parede.");
    if (c.cutaway && ui::Int("Tamanho do recorte", &c.cutawaySize, 5, 50, 1, "%d%%")) g_dirty = true;
    if (ui::Int("Distância da câmera", &c.cameraZoom, 1, 50, 1, "%dx")) g_dirty = true;
    ui::Hint("Até onde a roda do mouse afasta a câmera. 1x = limite original do jogo.");
    ui::Heading("Itens e janelas");
    if (ui::Toggle("Quantidade no craft", &c.craftQuantity)) g_dirty = true;
    if (ui::Toggle("Receitas só da estação", &c.stationFilter)) g_dirty = true;
    ui::Hint("Uma estação de craft mostra só as receitas dela e as que não precisam de estação, como poções.");
    if (ui::Toggle("Comida diz quem doma", &c.petFoodInfo)) g_dirty = true;
    if (ui::Toggle("Nível junto do nome", &c.mobLevel)) g_dirty = true;
    ui::Hint("Mostra o nível do monstro ao lado do nome.");
    if (ui::Toggle("Cubos com a cor da arma", &c.cubeColors)) g_dirty = true;
    ui::Hint("Os cubos da personalização ficam com a cor da madeira ou do metal da própria arma. Na bancada eles pulsam, para você saber quais adicionou.");
    if (ui::Toggle("Comparar com o equipado", &c.itemCompare)) g_dirty = true;
    ui::Hint("Atributos melhores em verde e piores em vermelho.");
    if (ui::Toggle("Janelas abertas ao andar", &c.windowsWhileMoving)) g_dirty = true;
    ui::Hint("Inventário, craft e habilidades não fecham quando você se move. Loja, adaptação e identificação ainda fecham.");
    ui::Value("Andar sozinho", (std::string("tecla ") + c.autoRunKey + (AutoRunActive() ? " (ligado)" : "")).c_str());
    SectionTime();
    ui::Heading("Recursos");
    if (ui::Toggle("Clusters de recursos", &c.resourceClusters)) g_dirty = true;
    ui::Hint("Ao gerar uma zona nova, cada arbusto, planta ou depósito de minério tem uma chance de gerar "
             "outros iguais por perto. Zonas já visitadas e salvas não mudam.");
    if (c.resourceClusters) {
        if (ui::Int("Chance de cluster", &c.clusterChance, 0, 100, 1, "%d%%")) g_dirty = true;
        if (ui::Int("Mínimo de extras", &c.clusterMin, 1, 12, 1, "%d")) {
            if (c.clusterMax < c.clusterMin) c.clusterMax = c.clusterMin;
            g_dirty = true;
        }
        if (ui::Int("Máximo de extras", &c.clusterMax, 1, 12, 1, "%d")) {
            if (c.clusterMin > c.clusterMax) c.clusterMin = c.clusterMax;
            g_dirty = true;
        }
        if (ui::Int("Raio do cluster", &c.clusterRadius, 2, 16, 1, "%d blocos")) g_dirty = true;
        if (ui::Toggle("Arbustos e plantas", &c.clusterBushes)) g_dirty = true;
        if (ui::Toggle("Minérios e gemas", &c.clusterOres)) g_dirty = true;
        const Stats& s = GetStats();
        char text[64];
        snprintf(text, sizeof(text), "+%ld em %ld zonas", s.clusteredResources, s.clusteredZones);
        ui::Value("Nesta sessão", text);
    }
    SectionStats();
}

static void TabExpansion() { if (ModsTab()) g_dirty = true; }

static void TabClasses() {
    Config& c = Cfg();
    if (ui::Toggle("Itens de todas as classes", &c.freeClasses)) g_dirty = true;
    ui::Hint("Qualquer classe equipa qualquer arma e armadura, com a força normal.");
    if (MiniMapVisible()) {
        ui::Heading("Habilidades nas teclas");
        const char* names[32];
        std::string texts[32];
        int ids[32], n = 0;
        for (int i = -1; i < AbilityCount(); ++i) {
            if (i >= 0 && !AbilityLearned(i)) continue;
            texts[n] = i < 0 ? "A da classe" : AbilityName(i);
            names[n] = texts[n].c_str();
            ids[n++] = i;
        }
        for (int key = 0; key < 4; ++key) {
            char label[16];
            snprintf(label, sizeof(label), "Tecla %d", key + 1);
            int at = 0;
            for (int k = 0; k < n; ++k) if (ids[k] == AbilityOnKey(key)) at = k;
            if (ui::Choice(label, &at, names, n)) SetAbilityOnKey(key, ids[at]);
        }
        ui::Note("Habilidades de qualquer classe. Cada ponto na 1ª, 2ª ou 3ª habilidade da sua classe libera e fortalece as do mesmo degrau das outras.");
        ui::Heading("Proficiência");
    }
    if (ui::Toggle("Proficiência", &c.proficiency)) g_dirty = true;
    ui::Hint("Cada tipo de arma e de armadura tem um nível, que sobe com a experiência dos monstros que você derrota "
             "usando aquele tipo. O nível só soma bônus: no nível 1 o item já tem a força normal.");
    if (!c.proficiency) return;
    if (ui::Float("Bônus por nível", &c.proficiencyBonus, 0.1f, 2.0f, 0.1f, "%.1f%%")) g_dirty = true;
    ui::Hint("Armas: mais dano. Escudo e armaduras: menos dano recebido, metade deste valor com o conjunto completo.");
    auto dl = ImGui::GetWindowDrawList();
    for (int pass = 0; pass < 3; ++pass) {  // in use, other weapons, other protection
        ui::Heading(pass == 0 ? "Em uso agora" : pass == 1 ? "Armas" : "Proteção");
        for (int i = 0; i < kProficiencies; ++i) {
            Proficiency p = ProficiencyAt(i);
            if (pass == 0 ? !p.inUse : p.inUse || p.defense != (pass == 2)) continue;
            ImVec2 at = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x, bar = ui::Px(150);
            char text[64];
            dl->AddText(at, ui::kWhite, p.name);
            snprintf(text, sizeof(text), "nv %d", p.level);
            dl->AddText(ImVec2(at.x + width - bar - ui::Px(148), at.y), ui::kCyan, text);
            snprintf(text, sizeof(text), "+%.1f%%", p.bonus);
            dl->AddText(ImVec2(at.x + width - bar - ui::Px(80), at.y), p.bonus > 0 ? ui::kGreen : ui::kGrey, text);
            if (p.next) snprintf(text, sizeof(text), "%d/%d", p.xp, p.next);
            else snprintf(text, sizeof(text), "máximo");
            ui::Bar(dl, ImVec2(at.x + width - bar, at.y - 3), ImVec2(at.x + width, at.y + 23), p.next ? (float)p.xp / (float)p.next : 1.0f,
                    IM_COL32(100, 36, 245, 255), IM_COL32(118, 0, 255, 255), text);
            ImGui::Dummy(ImVec2(width, ui::Px(24)));
        }
    }
}

static void TabSaves() {
    Config& c = Cfg();
    if (ui::Toggle("Backup ao abrir o jogo", &c.backupOnStart)) g_dirty = true;
    if (ui::IntOrOff("Backup a cada", &c.backupIntervalMin, 1, 60, 1, "%d min", "desligado")) g_dirty = true;
    if (ui::Int("Manter backups", &c.backupKeep, 3, 200, 1, "%d")) g_dirty = true;
    ui::Value("Último backup", GetStats().lastBackup[0] ? GetStats().lastBackup : "nenhum ainda");
    if (ui::Button("Fazer backup agora")) BackupNow("manual");
    ImGui::SameLine();
    if (ui::Button("Abrir pasta")) BackupsOpenFolder();
    ui::Note("Os backups ficam em cwe\\backups. Para restaurar, feche o jogo e copie characters.db e worlds.db de volta para a pasta Save.");
}

static void TabController() {
    Config& c = Cfg();
    if (ui::Toggle("Usar controle (Xbox)", &c.controller)) g_dirty = true;
    if (ui::Float("Zona morta", &c.stickDeadzone, 0.05f, 0.6f, 0.01f, "%.2f")) g_dirty = true;
    if (ui::Float("Velocidade da câmera", &c.lookSensitivity, 2.0f, 60.0f, 1.0f, "%.0f")) g_dirty = true;
    if (ui::Toggle("Inverter eixo Y", &c.invertLookY)) g_dirty = true;
    ui::Heading("Botões");
    auto row = [](const char* a, const std::string& b) { ui::Value(a, b.c_str()); };
    row("Analógico esquerdo", "W A S D");
    row("Analógico direito", "câmera");
    row("RT / LT", c.trigRight + " / " + c.trigLeft);
    row("A / B", c.btnA + " / " + c.btnB);
    row("X / Y", c.btnX + " / " + c.btnY);
    row("LB / RB", c.btnLB + " / " + c.btnRB);
    row("Direcional", c.dpadUp + " " + c.dpadDown + " " + c.dpadLeft + " " + c.dpadRight);
    row("Back / Start", c.btnBack + " / " + c.btnStart);
    row("L3 / R3", c.btnLS + " / " + c.btnRS);
    ui::Note("Para trocar os botões, edite a seção [Controller] do cwe.ini (nomes de tecla como SPACE, R, 1, MOUSE1).");
}

static void TabLanguage() {
    Config& c = Cfg();
    int idx = c.language == L"en" ? 1 : 0;
    const char* langs[] = { "Português (Brasil)", "English (original)" };
    if (ui::Choice("Idioma", &idx, langs, 2)) { c.language = idx == 1 ? L"en" : L"pt-BR"; g_dirty = true; }
    ui::Text(ui::kOrange, "Vale ao reiniciar o jogo");
    char n[32];
    snprintf(n, sizeof(n), "%d", GetStats().translatedStrings);
    ui::Value("Textos traduzidos", n);
    snprintf(n, sizeof(n), "%d", GetStats().redirectedFiles);
    ui::Value("Arquivos trocados", n);
}

static void SectionPerf() {
    const Stats& s = GetStats();
    const PerfReport r = GetPerfReport();
    char text[160];
    ui::Heading("Desempenho");
    if (r.fps > 0) {
        snprintf(text, sizeof(text), "%.0f (média %.0f)", s.fps, r.fps);
        ui::Value("FPS", text);
        snprintf(text, sizeof(text), "%.0f FPS", r.lowFps);
        ui::Value("Pior 1% do tempo", text);
        snprintf(text, sizeof(text), "%d no último minuto", r.hitches);
        ui::Value("Travadas", text);
    } else {
        snprintf(text, sizeof(text), "%.0f", s.fps);
        ui::Value("FPS", text);
    }
    snprintf(text, sizeof(text), "%.1f de %.0f GB", r.memoryMb / 1024.0, r.memoryMaxMb / 1024.0);
    ui::Value("Memória do jogo", text);
    if (r.memoryMaxMb < 3000) ui::Note("Este Cube.exe está limitado a 2 GB. Rode o cwe-install.exe de novo para liberar 4 GB.");
    if (r.fps > 0 && r.workMs > 0) {
        ui::Heading("O que ocupa cada quadro");
        const char* const names[] = { "Mundo (monstros, pets)", "Espera pelo terreno", "Placa de vídeo" };
        float rest = r.workMs;
        for (int i = 0; i < 3; ++i) {
            float ms = r.part[i] > 0 ? r.part[i] : 0;
            rest -= ms;
            snprintf(text, sizeof(text), "%.1f ms (%.0f%%)", ms, ms * 100 / r.workMs);
            ui::Value(names[i], text);
        }
        if (rest < 0) rest = 0;
        snprintf(text, sizeof(text), "%.1f ms (%.0f%%)", rest, rest * 100 / r.workMs);
        ui::Value("Preparar o desenho", text);
        ui::Note("Cada travada fica anotada no Log com a causa.");
    }
}

static void TabInfo() {
    const Stats& s = GetStats();
    char text[160];
    SectionPerf();
    TabLanguage();
    ui::Heading("Sobre");
    ui::Value("Cube World Expanded", CWE_VERSION);
    snprintf(text, sizeof(text), "%dx%d", s.bbWidth, s.bbHeight);
    ui::Value("Resolução", text);
    ui::Value("Modo", s.windowed ? "janela" : "tela cheia exclusiva");
    snprintf(text, sizeof(text), "F%d", Cfg().screenshotKey - VK_F1 + 1);
    ui::Value("Captura de tela", text);
    ui::Heading("Tempo de cada quadro");
    ImVec2 a = ImGui::GetCursorScreenPos(), size(ImGui::GetContentRegionAvail().x, ui::Px(70));
    ImGui::Dummy(size);
    auto dl = ImGui::GetWindowDrawList();
    ui::Frame(dl, a, ImVec2(a.x + size.x, a.y + size.y), 0, ui::kWhite, IM_COL32(0, 0, 0, 120));
    const float in = ui::Px(5), w = (size.x - in * 2) / 120, high = size.y - in * 2;
    for (int i = 0; i < 120; ++i) {
        float ms = s.history[(s.historyPos + i) % 120], part = ms / 50.0f;
        if (part > 1) part = 1;
        dl->AddRectFilled(ImVec2(a.x + in + w * i, a.y + in + high * (1 - part)), ImVec2(a.x + in + w * (i + 1), a.y + in + high),
                          ms > 34 ? ui::kRed : ms > 17 ? ui::kOrange : ui::kGreen);
    }
    ui::Note((std::string("Placa de vídeo: ") + s.adapter).c_str());
    ui::Note((std::string("Entrada: ") + InputModeDescription()).c_str());
    if (s.lastScreenshot[0]) ui::Note(s.lastScreenshot);
    if (ui::Button("Capturas")) ScreenshotsOpenFolder();
    ImGui::SameLine();
    if (ui::Button("cwe.ini")) ShellExecuteW(nullptr, L"open", IniPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (ui::Button("Log")) ShellExecuteW(nullptr, L"open", (CweDir() + L"cwe.log").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// The tabs over the current panel and the page, leaving `footer` pixels under it.
static void Settings(float footer) {
    static const char* const names[] = { "Vídeo", "Som", "Jogo", "Expansão", "Classes", "Saves", "Controle", "Info" };
    static const char* const pages[] = { "page0", "page1", "page2", "page3", "page4", "page5", "page6", "page7" };
    static void (*const draw[])() = { TabVideo, TabSound, TabWorld, TabExpansion, TabClasses, TabSaves, TabController, TabInfo };
    static int tab = 0;
    if (g_forceTab >= 0 && g_forceTab < 8) tab = g_forceTab;
    g_forceTab = -1;
    ui::Tabs(names, 8, &tab);
    ui::BeginScroll(pages[tab], ImGui::GetContentRegionAvail().y - footer);
    draw[tab]();
    ui::EndScroll();
}

void CloseMenu() { SetMenu(false); }

void OpenDialog(void (*draw)(), bool aside) {
    g_dialog = draw;
    g_dialogAside = aside;
    SetMenu(true);
}
static void DrawDialog() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSizeConstraints(ImVec2(ui::Px(620), 0), ImVec2(ui::Px(620), io.DisplaySize.y - ui::Px(60)));
    // The one at the side hangs from its top: it changes height while the arrows are being clicked.
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * (g_dialogAside ? 0.98f : 0.5f), io.DisplaySize.y * (g_dialogAside ? 0.3f : 0.5f)), ImGuiCond_Always, g_dialogAside ? ImVec2(1, 0) : ImVec2(0.5f, 0.5f));
    bool open = true;
    if (ui::Begin("###cwedialog", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove, IM_COL32(0, 0, 0, 225))) {
        ImGui::PushTextWrapPos(ui::Px(600));
        g_dialog();
        if (ui::Button("Fechar")) open = false;
        ImGui::PopTextWrapPos();
    }
    ui::End();
    ui::Cursor(ImGui::GetForegroundDrawList(), io.MousePos);
    if (!open) SetMenu(false);
}

void OpenExpansion() {
    g_forceTab = 3;
    SetMenu(true);
}

static void DrawMenu() {
    if (g_dialog) { DrawDialog(); return; }
    ImGuiIO& io = ImGui::GetIO();
    float h = io.DisplaySize.y - ui::Px(140);
    if (h > ui::Px(640)) h = ui::Px(640);
    ImGui::SetNextWindowSize(ImVec2(ui::Px(640), h));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f + ui::Px(20)), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (ui::Begin("###cwemenu3", 0, IM_COL32(0, 0, 0, 225))) {  // it can open over other windows
        ui::Text(ui::kCyan, "Cube World Expanded %s", CWE_VERSION);
        if (ui::CloseButton()) open = false;
        ImGui::Dummy(ImVec2(0, ui::Px(2)));
        Settings(ui::Px(60));
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ui::Px(62));
        if (ui::Button("Salvar e fechar")) open = false;
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ui::Px(50));
        ui::Text(ui::kGrey, "F%d ou ESC fecha", Cfg().menuKey - VK_F1 + 1);
    }
    ui::End();
    ui::Cursor(ImGui::GetForegroundDrawList(), io.MousePos);
    if (!open) SetMenu(false);
}

static const ImGuiWindowFlags kNotice = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

static void DrawFps() {  // plain text, like the game's clock and temperature
    const Config& c = Cfg();
    char text[48];
    snprintf(text, sizeof(text), "%.0f FPS  %.1f ms", GetStats().fps, GetStats().frameMs);
    ImVec2 all = ImGui::GetIO().DisplaySize, size = ImGui::CalcTextSize(text);
    const float pad = 10.0f;
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(c.fpsCorner & 1 ? all.x - pad - size.x : pad, c.fpsCorner & 2 ? all.y - pad - size.y : pad),
                                            ui::kWhite, text);
}

static void DrawStatus() {
    if (!g_status[0] || NowSec() > g_statusUntil) return;
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, 40.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    if (ui::Begin("##status", kNotice)) ImGui::TextUnformatted(g_status);
    ui::End();
}

// ---------------------------------------------------------------- inside the game's screens
static void DrawSidePanel() {
    ImGuiIO& io = ImGui::GetIO();
    // The game's options box is 448 px wide, in the middle of the screen; ours goes to its right.
    float x = io.DisplaySize.x * 0.5f + 240, w = io.DisplaySize.x - x - 16, h = io.DisplaySize.y * 0.6f;
    if (w > ui::Px(560)) w = ui::Px(560);
    if (w < 420) { w = 420; x = io.DisplaySize.x - w - 16; }
    ImGui::SetNextWindowPos(ImVec2(x, (io.DisplaySize.y - h) * 0.5f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(w, h));
    if (ui::Begin("###cweside3")) {
        ui::Text(ui::kCyan, "Cube World Expanded");
        ImGui::Dummy(ImVec2(0, ui::Px(2)));
        Settings(0);
    }
    ui::End();
}

static void DrawRandomButton() {
    ImGuiIO& io = ImGui::GetIO();
    const Config& c = Cfg();
    // On the left edge, over the game's character panel and as wide as it (300 px at any resolution).
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ImVec2 size(300, 66);
    ImGui::SetNextWindowPos(ImVec2(W * c.randomButtonX, H * c.randomButtonY - size.y * 0.5f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = ImGui::Begin("##cwerandom", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    if (open) {
        if (ui::Button("Aleatório", size, true)) RandomizeCharacter();
        if (ImGui::IsItemHovered() && ui::BeginTip()) {
            ImGui::TextUnformatted("Sorteia raça, classe, gênero, rosto e cabelo");
            ui::EndTip();
        }
    }
    ImGui::End();
}

static void DrawCraftSelector() {
    ImGuiIO& io = ImGui::GetIO();
    int& qty = CraftQuantity();
    int maxQty = Cfg().craftMax < 1 ? 1 : Cfg().craftMax;
    int afford = CraftAffordable(CraftWidget());
    int room = CraftRoom(CraftWidget());
    int limit = afford < 1 ? 1 : afford < maxQty ? afford : maxQty;
    if (room >= 0 && limit > room) limit = room < 1 ? 1 : room;
    if (qty > limit) qty = limit;
    if (qty < 1) qty = 1;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.78f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ui::Px(400), ui::Px(130)));
    if (ui::Begin("###cwecraft", ImGuiWindowFlags_NoSavedSettings)) {
        ui::Int("Quantidade", &qty, 1, limit, 1, "%d");
        if (room == 0) ui::Text(ui::kRed, "Mochila cheia: o limite é %d por item", kMaxStack);
        else if (afford == 0) ui::Text(ui::kRed, "Faltam ingredientes");
        else if (afford > 0 && room > 0 && room < afford) ui::Text(ui::kGrey, "Só cabem mais %d na mochila", room);
        else if (afford > 0) ui::Text(ui::kGrey, "Dá para fazer %d", afford);
        else ui::Text(ui::kGrey, "Um item por vez");
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ui::Px(56));
        if (ui::Button("-10")) qty -= 10;
        ImGui::SameLine();
        if (ui::Button("+10")) qty += 10;
        ImGui::SameLine();
        if (ui::Button("Máximo")) qty = limit;
        if (qty > limit) qty = limit;
        if (qty < 1) qty = 1;
    }
    ui::End();
}

// Copper, silver (100) and gold (10000), like the game shows them.
static void CoinsText(char* out, int coins) {
    if (coins <= 0) snprintf(out, 48, "grátis");
    else if (coins >= 10000) snprintf(out, 48, "%do %dp %dc", coins / 10000, coins / 100 % 100, coins % 100);
    else if (coins >= 100) snprintf(out, 48, "%dp %dc", coins / 100, coins % 100);
    else snprintf(out, 48, "%dc", coins);
}

static const ImU32 kRarity[] = { ui::kWhite, IM_COL32(60, 255, 60, 255), IM_COL32(100, 140, 255, 255), IM_COL32(190, 95, 255, 255), IM_COL32(255, 230, 40, 255) };

// One line of the list: [x] name .......... what it gains, power.
static bool SaleRow(const SaleItem& s) {
    const float h = ui::Px(24), box = ui::Px(14), width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool hit = ImGui::InvisibleButton("row", ImVec2(width, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (ImGui::IsItemHovered()) {
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), IM_COL32(255, 255, 255, 40));
        if (ui::BeginTip()) {
            ui::Text(kRarity[s.rarity], "%s", s.name.c_str());
            if (s.gain == -1000) ImGui::TextUnformatted("Nada equipado para comparar");
            else if (s.gain > 0) ui::Text(ui::kGreen, "%d%% melhor que o equipado", s.gain);
            else if (s.gain < 0) ui::Text(ui::kRed, "%d%% pior que o equipado", -s.gain);
            else ImGui::TextUnformatted("Igual ao equipado");
            if (s.custom) ImGui::TextUnformatted("Personalizado com cubos");
            ui::Text(ui::kGrey, s.sell ? "Clique para guardar" : "Clique para vender");
            ui::EndTip();
        }
    }
    float y = (float)(int)(p.y + (h - box) * 0.5f), ty = (float)(int)(p.y + (h - ImGui::GetFontSize()) * 0.5f), x = p.x + ui::Px(4);
    dl->AddRect(ImVec2(x, y), ImVec2(x + box, y + box), ui::kWhite, 0, 0, ui::Px(2));
    if (s.sell) dl->AddRectFilled(ImVec2(x + ui::Px(4), y + ui::Px(4)), ImVec2(x + box - ui::Px(4), y + box - ui::Px(4)), ui::kOrange);
    char right[48];
    snprintf(right, sizeof(right), "%d", s.power);
    float end = p.x + width - ui::Px(6), powerWidth = ImGui::CalcTextSize("000").x;
    dl->AddText(ImVec2(end - ImGui::CalcTextSize(right).x, ty), ui::kGrey, right);
    end -= powerWidth + ui::Px(12);
    if (s.gain > 0) snprintf(right, sizeof(right), "+%d%%", s.gain);
    else if (s.custom) snprintf(right, sizeof(right), "cubos");
    else if (s.empty) snprintf(right, sizeof(right), "espaço vazio");
    else right[0] = 0;
    end -= ImGui::CalcTextSize(right).x;
    dl->AddText(ImVec2(end, ty), ui::kGreen, right);
    dl->PushClipRect(ImVec2(p.x, p.y), ImVec2(end - ui::Px(8), p.y + h), true);
    ImU32 color = s.sell ? kRarity[s.rarity] : (kRarity[s.rarity] & 0x00FFFFFF) | 0x82000000;
    dl->AddText(ImVec2(x + box + ui::Px(10), ty), color, s.name.c_str());
    dl->PopClipRect();
    return hit;
}

static void DrawShop() {
    static bool confirm = false;
    static unsigned lastFrame = 0;
    unsigned frame = (unsigned)ImGui::GetFrameCount();
    if (frame - lastFrame > 2) confirm = false;  // the shop was closed
    lastFrame = frame;
    ImGuiIO& io = ImGui::GetIO();
    Config& c = Cfg();
    // Left of the bag, whose window starts at 0.396 of the width.
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.392f, io.DisplaySize.y * 0.236f), ImGuiCond_FirstUseEver, ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(ui::Px(468), 0), ImGuiCond_Always);
    if (ui::Begin("###cweshop", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ui::Text(ui::kCyan, "Vender itens fracos");
        std::vector<SaleItem> list = SaleList();
        int coins = 0, units = 0, sold = SoldItems();
        for (auto& s : list) if (s.sell) { units += s.units; coins += s.price; }
        ui::Text(ui::kGrey, "Itens com poder menor que o seu (%d)", PlayerPower());

        static const char* const kNames[] = { "Branco", "Verde", "Azul", "Roxo", "Amarelo" };
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < 5; ++i) {  // rarities that go
            const float box = ui::Px(14), h = ui::Px(24);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("rarity", ImVec2(box + ui::Px(6) + ImGui::CalcTextSize(kNames[i]).x, h))) {
                c.sellRarities ^= 1 << i;
                confirm = false;
                ConfigSave();
            }
            ImGui::PopID();
            bool on = (c.sellRarities >> i & 1) != 0;
            float y = (float)(int)(p.y + (h - box) * 0.5f);
            dl->AddRect(ImVec2(p.x, y), ImVec2(p.x + box, y + box), ImGui::IsItemHovered() ? ui::kCyan : ui::kWhite, 0, 0, ui::Px(2));
            if (on) dl->AddRectFilled(ImVec2(p.x + ui::Px(4), y + ui::Px(4)), ImVec2(p.x + box - ui::Px(4), y + box - ui::Px(4)), ui::kOrange);
            dl->AddText(ImVec2(p.x + box + ui::Px(6), (float)(int)(p.y + (h - ImGui::GetFontSize()) * 0.5f)), kRarity[i], kNames[i]);
            if (i < 4) ImGui::SameLine(0, ui::Px(11));
        }
        if (ui::Toggle("Guardar os melhores", &c.sellKeepBetter)) { confirm = false; ConfigSave(); }
        ui::Hint("Não vende o que for melhor que o equipado no mesmo lugar, somando dano, vida, armadura e resistência. "
                 "Também guarda as armas que você personalizou com cubos.");

        if (list.empty()) {
            confirm = false;
            ui::Note("Nenhum equipamento abaixo do seu poder.");
        } else {
            int rows = (int)list.size() < 10 ? (int)list.size() : 10;
            ui::BeginScroll("sale", ui::Px(24) * rows + ui::Px(8));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            for (int i = 0; i < (int)list.size(); ++i) {
                ImGui::PushID(i);
                if (SaleRow(list[i])) { SaleMark(list[i]); confirm = false; }
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
            ui::EndScroll();
            char price[48], text[96];
            CoinsText(price, coins);
            if (!units) {
                confirm = false;
                ui::Note("Nada marcado para vender.");
            } else if (!confirm) {
                snprintf(text, sizeof(text), "Vender %d %s por %s###sell", units, units == 1 ? "item" : "itens", price);
                if (ui::Button(text)) confirm = true;
            } else {
                if (ui::Button("Confirmar")) { SellMarked(); confirm = false; }
                ImGui::SameLine();
                if (ui::Button("Cancelar")) confirm = false;
            }
        }
        if (sold && ui::Button("Desfazer a última venda") && !UndoSell())
            OverlaySetStatus("Não dá para desfazer: faltam moedas ou espaço");
    }
    ui::End();
}

// ---------------------------------------------------------------- map
static ImU32 WaypointColor(int number) {
    if (number == 0) return IM_COL32(255, 60, 60, 255);  // last death
    static const ImU32 colors[] = { IM_COL32(255, 210, 40, 255), IM_COL32(70, 220, 255, 255), IM_COL32(255, 110, 200, 255),
                                    IM_COL32(130, 255, 90, 255), IM_COL32(255, 140, 50, 255), IM_COL32(180, 140, 255, 255) };
    return colors[(number - 1) % 6];
}

static void MarkerText(char* out, int number) {
    if (number) snprintf(out, 16, "%d", number);
    else snprintf(out, 16, "X");
}

static void DrawTarget(ImDrawList* dl, ImVec2 p, float r) {  // where the character is walking to
    ui::Frame(dl, ImVec2(p.x - r, p.y - r), ImVec2(p.x + r, p.y + r), 3, ui::kWhite, 0);
    dl->AddRectFilled(ImVec2(p.x - 3, p.y - 3), ImVec2(p.x + 3, p.y + 3), ui::kRed);
}

static void DistanceText(char* out, double x, double y) {
    double px, py;
    out[0] = 0;
    if (PlayerPosition(&px, &py)) snprintf(out, 32, "%.0f m", hypot(x - px, y - py) * 0.5);  // 2 blocks = 1 m
}

// Button to the closest city already visited; not shown inside it.
static void DrawNearestCity() {
    double px, py, best = 0;
    if (!PlayerPosition(&px, &py)) return;
    City city;
    for (auto& c : VisitedCities()) {
        double d = hypot(c.x - px, c.y - py);
        if (city.name.empty() || d < best) { best = d; city = c; }
    }
    if (city.name.empty() || best < city.radius) return;
    int cost = TravelCost(city.x, city.y);
    char price[48], label[160];
    CoinsText(price, cost);
    snprintf(label, sizeof(label), "Voltar para %s (%s)###city", city.name.c_str(), price);
    bool can = PlayerCoins() >= cost;
    ImVec2 all = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(all.x * 0.5f, all.y - 92.0f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = ImGui::Begin("##cwecity", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    if (open) {
        ImGui::BeginDisabled(!can);
        if (ui::Button(label, ImVec2(0, ui::Px(48)), true) && TravelTo(city.x, city.y)) OverlaySetStatus(city.name.c_str());
        ImGui::EndDisabled();
    }
    ImGui::End();
}

static void DrawBigMap() {
    auto dl = ImGui::GetBackgroundDrawList();
    float x, y;
    char number[16], dist[32];
    for (auto& c : Campfires())
        if (MapToScreen(true, c.x, c.y, &x, &y)) ui::Marker(dl, ImVec2(x, y), 9.0f, IM_COL32(255, 150, 40, 255), "f");
    std::string boss;
    int bossLevel;
    double bx, by;
    if (WanderingBoss(&boss, &bossLevel, &bx, &by) && MapToScreen(true, bx, by, &x, &y)) ui::Marker(dl, ImVec2(x, y), 11.0f, IM_COL32(190, 60, 230, 255), "!");
    if (DungeonBoss(&bx, &by) && MapToScreen(true, bx, by, &x, &y)) ui::Marker(dl, ImVec2(x, y), 11.0f, IM_COL32(230, 60, 60, 255), "!");
    for (int i = 0; i < QuestCount(); ++i)
        if (QuestPlace(i, &bx, &by, true) && MapToScreen(true, bx, by, &x, &y)) ui::Marker(dl, ImVec2(x, y - 24), 12.0f, IM_COL32(60, 200, 90, 255), "?");
    for (auto& w : Waypoints()) {
        if (!MapToScreen(true, w.x, w.y, &x, &y)) continue;
        MarkerText(number, w.number);
        ui::Marker(dl, ImVec2(x, y), 13.0f, WaypointColor(w.number), number);
        DistanceText(dist, w.x, w.y);
        ImVec2 size = ImGui::CalcTextSize(dist);
        dl->AddText(ImVec2(x - size.x * 0.5f, y + 16), IM_COL32(255, 255, 255, 255), dist);
    }
    double tx, ty;
    bool walking = WalkTarget(&tx, &ty);
    if (walking && MapToScreen(true, tx, ty, &x, &y)) DrawTarget(dl, ImVec2(x, y), 11.0f);

    if (g_mapMenu) {
        ImGui::SetNextWindowPos(g_mapMenuPos, ImGuiCond_Always);
        if (ui::Begin("##cwemapmenu", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
            ImVec2 size(ui::Px(260), 0);
            if (g_mapWaypoint > 0) ui::Text(ui::kCyan, "Ponto %d", g_mapWaypoint);
            if (g_mapWaypoint == 0) ui::Text(ui::kCyan, "Última morte");
            if (!g_mapCity.empty()) ui::Text(ui::kCyan, "%s", g_mapCity.c_str());
            if (ui::Button("Caminhar até aqui", size)) { WalkTo(g_mapX, g_mapY); g_mapMenu = false; }
            {
                int cost = TravelCost(g_mapX, g_mapY);
                char price[48], label[96];
                CoinsText(price, cost);
                snprintf(label, sizeof(label), "Viajar (%s)", price);
                bool can = g_mapVisited && PlayerCoins() >= cost;
                ImGui::BeginDisabled(!can);
                if (ui::Button(label, size)) {
                    if (TravelTo(g_mapX, g_mapY)) OverlaySetStatus(g_mapCity.empty() ? "Viagem rápida" : g_mapCity.c_str());
                    g_mapMenu = false;
                }
                ImGui::EndDisabled();
                if (!g_mapVisited) ui::Text(ui::kRed, "Você ainda não esteve aqui");
                else if (!can) ui::Text(ui::kRed, "Moedas insuficientes");
            }
            if (g_mapWaypoint >= 0) {
                if (ui::Button("Remover ponto", size)) { RemoveWaypoint(g_mapWaypoint); g_mapMenu = false; }
            } else if (g_mapCity.empty() && ui::Button("Marcar ponto", size)) {
                AddWaypoint(g_mapX, g_mapY);
                g_mapMenu = false;
            }
            if (walking && ui::Button("Parar de caminhar", size)) { StopWalking("Caminhada cancelada"); g_mapMenu = false; }
        }
        ui::End();
    } else {
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y - 24.0f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        if (ui::Begin("##cwemaphelp", kNotice))
            ImGui::TextUnformatted("Botão direito: viajar para onde você já esteve (parte clara), caminhar ou marcar um ponto");
        ui::End();
        DrawNearestCity();
    }
}

// Waypoints on the minimap; the ones outside it stay on its edge, pointing the way.
static void DrawMiniMap() {
    double px, py;
    float cx, cy;
    if (!PlayerPosition(&px, &py) || !MapToScreen(false, px, py, &cx, &cy)) return;
    auto dl = ImGui::GetBackgroundDrawList();
    auto put = [&](double wx, double wy, bool* edge) {
        const double reach = 480.0;  // blocks shown around the player, more or less
        double dx = wx - px, dy = wy - py, dist = hypot(dx, dy);
        *edge = dist > reach;
        if (*edge) { dx *= reach / dist; dy *= reach / dist; }
        ImVec2 p(cx, cy);
        MapToScreen(false, px + dx, py + dy, &p.x, &p.y);
        return p;
    };
    char number[16], dist[32];
    bool edge;
    std::string boss;
    int bossLevel;
    double bx, by;
    if (DungeonBoss(&bx, &by)) ui::Marker(dl, put(bx, by, &edge), 9.0f, IM_COL32(230, 60, 60, 255), "!");
    for (int i = 0; i < QuestCount(); ++i) if (QuestPlace(i, &bx, &by, false)) ui::Marker(dl, put(bx, by, &edge), 8.0f, IM_COL32(60, 200, 90, 255), "?");
    if (QuestBoard(&bx, &by)) ui::Marker(dl, put(bx, by, &edge), 8.0f, IM_COL32(230, 180, 60, 255), "!");
    if (WanderingBoss(&boss, &bossLevel, &bx, &by)) ui::Marker(dl, put(bx, by, &edge), 9.0f, IM_COL32(190, 60, 230, 255), "!");
    for (auto& w : Waypoints()) {
        ImVec2 p = put(w.x, w.y, &edge);
        MarkerText(number, w.number);
        if (edge) {
            ImVec2 d(p.x - cx, p.y - cy);
            float len = hypotf(d.x, d.y);
            if (len > 1.0f) {  // arrow head
                d.x /= len; d.y /= len;
                ImVec2 tip(p.x + d.x * 21, p.y + d.y * 21), a(p.x + d.x * 9 - d.y * 9, p.y + d.y * 9 + d.x * 9),
                    b(p.x + d.x * 9 + d.y * 9, p.y + d.y * 9 - d.x * 9);
                dl->AddTriangle(tip, a, b, IM_COL32(0, 0, 0, 255), 6.0f);
                dl->AddTriangleFilled(tip, a, b, WaypointColor(w.number));
            }
        }
        ui::Marker(dl, p, 10.0f, WaypointColor(w.number), number);
        DistanceText(dist, w.x, w.y);
        ImVec2 size = ImGui::CalcTextSize(dist);
        dl->AddText(ImVec2(p.x - size.x * 0.5f, p.y + 12), IM_COL32(255, 255, 255, 255), dist);
    }
    double tx, ty;
    if (WalkTarget(&tx, &ty)) DrawTarget(dl, put(tx, ty, &edge), 9.0f);
}

static void DrawDrinking(float progress) {
    ImGuiIO& io = ImGui::GetIO();
    auto dl = ImGui::GetBackgroundDrawList();
    float w = 220.0f, h = 26.0f, x = (io.DisplaySize.x - w) * 0.5f, y = io.DisplaySize.y - 180.0f;
    ui::Bar(dl, ImVec2(x, y), ImVec2(x + w, y + h), progress, IM_COL32(236, 48, 84, 255), IM_COL32(255, 38, 30, 255), nullptr);
}

// Corner panel of the pets in our slots, 150 px under each other (the heads are drawn by the
// game's own code, see pets.cpp). Positions and sizes are the ones of the game's panel.
static void PetBar(ImDrawList* dl, float x, float y, const char* label, const char* text, float part, ImU32 light, ImU32 dark) {
    ui::Bar(dl, ImVec2(x, y), ImVec2(x + 122, y + 26), part, light, dark, text);
    dl->AddText(ImGui::GetFont(), 13.0f, ImVec2(x, y - 9), ui::kWhite, label);
}

static void DrawPetPanel(const PetStatus& pet, int row) {
    auto dl = ImGui::GetBackgroundDrawList();
    float x = 99, y = 171.0f + 150.0f * (float)row;
    std::string title = "Nv " + std::to_string(pet.level) + " " + PetName(pet);
    dl->AddText(ImGui::GetFont(), 15.6f, ImVec2(x + 1, y - 3), IM_COL32(0, 235, 255, 255), title.c_str());
    char text[48];
    if (pet.state == 3) snprintf(text, sizeof(text), "desmaiado");
    else snprintf(text, sizeof(text), "%d/%d", (int)pet.hp, (int)pet.maxHp);
    PetBar(dl, x, y + 23, "HP", text, pet.maxHp > 0 ? pet.hp / pet.maxHp : 0, IM_COL32(236, 48, 84, 255), IM_COL32(255, 38, 30, 255));
    snprintf(text, sizeof(text), "%d/%d", pet.xp, pet.nextXp);
    PetBar(dl, x, y + 63, "XP", text, pet.nextXp > 0 ? (float)pet.xp / pet.nextXp : 0, IM_COL32(100, 36, 245, 255), IM_COL32(118, 0, 255, 255));
}

// The three slots continue the game's equipment column: same boxes, to the right of the pet slot
// (centre of the screen + 175, + 315).
static const float kSlotBox = 50, kSlotStep = 57;
bool PetSlotCentre(int slot, float* x, float* y) {
    if (!InventoryOpen()) return false;
    const Stats& s = GetStats();
    *x = (float)(s.bbWidth / 2) + 175.0f + kSlotStep * (float)(slot + 1);
    *y = (float)(s.bbHeight / 2) + 315.0f;
    return true;
}

static void DrawPetSlots() {
    float x, y;
    if (!PetSlotCentre(0, &x, &y)) return;
    const float half = kSlotBox * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(x - half - 4, y - half - 4));
    ImGui::SetNextWindowSize(ImVec2(kSlotStep * (kPetSlots - 1) + kSlotBox + 8, kSlotBox + 8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
    bool open = ImGui::Begin("##cwepetslots", nullptr, f);
    ImGui::PopStyleVar();
    if (open) {
        auto dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < kPetSlots; ++i) {
            PetStatus pet = PetSlot(i);
            PetSlotCentre(i, &x, &y);
            ImVec2 a(x - half, y - half), b(x + half, y + half);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            ImGui::InvisibleButton("slot", ImVec2(kSlotBox, kSlotBox), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
            bool over = ImGui::IsItemHovered();
            if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) PetSlotClick(i);
            if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) PetSlotReturn(i);
            ImGui::PopID();
            bool locked = !pet.unlocked && !pet.state;
            ui::Frame(dl, ImVec2(a.x + 3, a.y + 3), ImVec2(b.x - 3, b.y - 3), 3, locked ? IM_COL32(120, 120, 120, 255) : ui::kWhite,
                      locked ? ui::kBack : over ? IM_COL32(140, 140, 140, 150) : IM_COL32(0, 0, 0, 100));
            char text[16] = "";
            if (locked) snprintf(text, sizeof(text), "Nv %d", pet.unlockLevel);
            else if (!pet.state) snprintf(text, sizeof(text), "+");
            else if (pet.state == 1) snprintf(text, sizeof(text), "...");
            ImVec2 size = ImGui::CalcTextSize(text);
            dl->AddText(ImVec2(x - size.x * 0.5f, y - size.y * 0.5f), locked ? IM_COL32(170, 170, 170, 255) : IM_COL32(255, 255, 255, 255), text);
            if (!over) continue;
            if (!ui::BeginTip()) continue;
            if (locked) ImGui::Text("Slot de pet: abre no nível %d", pet.unlockLevel);
            else if (!pet.state) ImGui::TextUnformatted("Slot de pet: solte um pet aqui");
            else {
                ui::Text(ui::kCyan, "%s nv %d", PetName(pet).c_str(), pet.level);
                ui::Text(ui::kGrey, "O nível acompanha o seu.");
                ui::Text(ui::kGrey, "Clique: pegar. Botão direito: devolver ao inventário.");
            }
            ui::EndTip();
        }
        PetSlotCentre(0, &x, &y);
        dl->PushClipRectFullScreen();
        dl->AddText(ImVec2(x - half, y - half - 22), IM_COL32(255, 255, 255, 255), "Mais pets");
        dl->PopClipRect();
    }
    ImGui::End();
}

static bool ExtrasVisible() {
    if (InventoryOpen()) return true;
    for (int i = 0; i < kPetSlots; ++i) if (PetSlot(i).state >= 2) return true;
    float p;
    double x, y;
    if (ShopButtonVisible() || BigMapVisible() || TrainerVisible() || BenchVisible() || PlayerDrinking(&p) || ModsVisible()) return true;
    std::string boss;
    int level;
    if (MiniMapVisible() && (WanderingBoss(&boss, &level, &x, &y) || DungeonVisible() || QuestCount() || QuestBoard(&x, &y))) return true;
    return MiniMapVisible() && (WalkTarget(&x, &y) || !Waypoints().empty());
}

static void DrawPetPanels() {
    if (!MiniMapVisible()) return;  // big map or loading screen
    int row = MainPetPresent() ? 1 : 0;
    for (int i = 0; i < kPetSlots; ++i) {
        PetStatus pet = PetSlot(i);
        if (pet.state >= 2 && (row == 0 || !InventoryOpen())) DrawPetPanel(pet, row);  // the character window goes there
        if (pet.state >= 2) ++row;
    }
}

static void DrawExtras() {
    float progress;
    ModsDraw();
    if (BigMapVisible()) DrawBigMap();
    else { g_mapMenu = false; if (MiniMapVisible()) DrawMiniMap(); }
    if (ShopButtonVisible()) DrawShop();
    TrainerDraw();
    BenchDraw();
    if (PlayerDrinking(&progress)) DrawDrinking(progress);
    if (InventoryOpen()) { DrawPetSlots(); BagDraw(); }
    DrawPetPanels();
    int kind = Cfg().proficiency ? ProficiencyOfItem(HoveredInventoryItem()) : -1;
    if (kind >= 0) {
        Proficiency p = ProficiencyAt(kind);
        char text[128];
        snprintf(text, sizeof(text), "Proficiência em %s: nível %d (+%.1f%% de %s)", p.name, p.level, p.bonus, p.defense ? "proteção" : "dano");
        auto dl = ImGui::GetBackgroundDrawList();
        ImVec2 size = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2((ImGui::GetIO().DisplaySize.x - size.x) * 0.5f, 60.0f), IM_COL32(0, 235, 255, 255), text);
    }
    if (HoveringPet()) {
        const char* hint = "Shift + botão direito: colocar em um slot de pet";
        auto dl = ImGui::GetBackgroundDrawList();
        ImVec2 size = ImGui::CalcTextSize(hint);
        dl->AddText(ImVec2((ImGui::GetIO().DisplaySize.x - size.x) * 0.5f, 60.0f), ui::kCyan, hint);
    }
}

// ---------------------------------------------------------------- dev commands
// With [Debug] DevCommands=1, cwe\command.txt is read (and deleted) twice a second.
// One command per line: screenshot | screenshot overlay | menu on|off | tab <0-5>
// | fps on|off | quit. Results are appended to cwe\command-result.txt.
static void DevResult(const char* text) {
    std::wstring path = CweDir() + L"command-result.txt";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st; GetLocalTime(&st);
    char line[512];
    int n = wsprintfA(line, "[%02d:%02d:%02d] %s\r\n", st.wHour, st.wMinute, st.wSecond, text);
    DWORD w; WriteFile(f, line, n, &w, nullptr);
    CloseHandle(f);
}

static void DevCommands(IDirect3DDevice9* dev) {
    static DWORD next = 0;
    DWORD now = GetTickCount();
    if (now < next) return;
    next = now + 500;
    std::wstring path = CweDir() + L"command.txt";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[2048]; DWORD got = 0;
    ReadFile(f, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(f);
    DeleteFileW(path.c_str());
    buf[got] = 0;
    char* ctx = nullptr;
    for (char* line = strtok_s(buf, "\r\n", &ctx); line; line = strtok_s(nullptr, "\r\n", &ctx)) {
        char msg[400];
        if (!strcmp(line, "screenshot")) { TakeScreenshot(dev); wsprintfA(msg, "screenshot %s", GetStats().lastScreenshot); }
        else if (!strcmp(line, "screenshot overlay")) { g_shotAfterOverlay = true; lstrcpyA(msg, "screenshot overlay (proximo quadro)"); }
        else if (!strcmp(line, "menu on")) { SetMenu(true); lstrcpyA(msg, "menu aberto"); }
        else if (!strcmp(line, "menu off")) { SetMenu(false); lstrcpyA(msg, "menu fechado"); }
        else if (!strncmp(line, "tab ", 4)) { g_forceTab = atoi(line + 4); wsprintfA(msg, "aba %d", g_forceTab); }
        else if (!strcmp(line, "fps on")) { Cfg().showFps = true; lstrcpyA(msg, "fps on"); }
        else if (!strcmp(line, "fps off")) { Cfg().showFps = false; lstrcpyA(msg, "fps off"); }
        else if (!strcmp(line, "quit")) { PostMessageW(g_hwnd, WM_CLOSE, 0, 0); lstrcpyA(msg, "WM_CLOSE enviado"); }
        else if (!strcmp(line, "status")) {
            const Stats& st = GetStats();
            sprintf(msg, "fps=%.1f bb=%dx%d janela=%d traduzidos=%d redirecionados=%d entrada=%s",
                    st.fps, st.bbWidth, st.bbHeight, st.windowed, st.translatedStrings, st.redirectedFiles, InputModeDescription());
        }
        else wsprintfA(msg, "comando desconhecido: %.100s", line);
        DevResult(msg);
        Log("Comando de teste: %s", msg);
    }
}

static bool g_embeddedDone = false;  // overlay already drawn inside the game's UI this frame

// Builds the ImGui frame and draws it. Inside the game's own UI pass (insideGameUi) the game
// is already in BeginScene on its render target, and its mouse cursor is drawn afterwards,
// so the cursor stays on top of our panel.
// The mouse messages only reach our windows while one of them is open. A right click outside them
// closes the game's window on the way down, so ImGui never hears the button going up, takes it as
// still held and ignores every click from then on. The real state of the buttons ends that.
static void ReleaseLostButtons() {
    static const int keys[] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };
    ImGuiIO& io = ImGui::GetIO();
    bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    static int gone[5] = {};
    for (int i = 0; i < 5; ++i) {
        int key = keys[swapped && i < 2 ? 1 - i : i];
        bool lost = io.MouseDown[i] && !(GetAsyncKeyState(key) & 0x8000);
        gone[i] = lost ? gone[i] + 1 : 0;
        if (gone[i] == 3) { io.AddMouseButtonEvent(i, false); gone[i] = 0; }  // not a message still on its way
    }
}

static void BuildAndRender(IDirect3DDevice9* dev, bool insideGameUi, bool panel, bool randomButton, bool craft) {
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ReleaseLostButtons();
    ImGuiIO& io = ImGui::GetIO();
    // Draw in the game's resolution even when the window is stretched to the monitor.
    if (GetStats().bbWidth > 0) io.DisplaySize = ImVec2((float)GetStats().bbWidth, (float)GetStats().bbHeight);
    ImGui::NewFrame();
    if (Cfg().showFps) DrawFps();
    DrawStatus();
    if (g_menu) DrawPetPanels();
    else DrawExtras();
    if (panel) DrawSidePanel();
    if (randomButton) DrawRandomButton();
    if (craft && Cfg().craftQuantity) DrawCraftSelector();
    if (craft) BuildDraw();
    if (Cfg().devCommands) {
        // Test mode: one automatic capture ~1 s after each of these screens first shows up.
        static int panelFrames = 0, buttonFrames = 0;
        panelFrames = panel ? panelFrames + 1 : 0;
        buttonFrames = randomButton ? buttonFrames + 1 : 0;
        if (panelFrames == 60) { g_shotAfterOverlay = true; DevResult("auto: tela de opcoes"); }
        if (buttonFrames == 60) { g_shotAfterOverlay = true; DevResult("auto: criacao de personagem"); }
    }
    if (g_menu) DrawMenu();
    GameStyleFrames();
    ImGui::EndFrame();
    ImGui::Render();
    GameStyleOutline(ImGui::GetDrawData());

    if (insideGameUi) {
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        return;
    }
    IDirect3DSurface9* backBuffer = nullptr;
    IDirect3DSurface9* oldTarget = nullptr;
    dev->GetRenderTarget(0, &oldTarget);
    if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer))) dev->SetRenderTarget(0, backBuffer);
    if (SUCCEEDED(dev->BeginScene())) {
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        dev->EndScene();
    }
    if (oldTarget) { dev->SetRenderTarget(0, oldTarget); oldTarget->Release(); }
    if (backBuffer) backBuffer->Release();
}

// Called by ui_hooks.cpp right after the game draws its options / character screen.
void OverlayEmbeddedDraw() {
    if (!g_ready || !g_dx9Ready || g_menu || g_embeddedDone) return;
    bool panel = PanelVisible(), randomButton = RandomButtonVisible(), craft = CraftSelectorVisible();
    if (!panel && !randomButton && !craft && !ShopButtonVisible() && !InventoryOpen() && !BigMapVisible() && !TrainerVisible()) return;
    BuildAndRender(g_dev, true, panel, randomButton, craft);
    g_embeddedDone = true;
}

void OverlayOnPresent(IDirect3DDevice9* dev) {
    UiNewFrame();
    MapUpdate();
    WalkUpdate();
    MountUpdate();
    if (!g_ready || !g_dx9Ready || dev != g_dev) { g_embeddedDone = false; return; }

    HWND fg = GetForegroundWindow();
    bool focused = fg == g_hwnd || (g_hwnd && GetAncestor(fg, GA_ROOT) == g_hwnd);
    if (focused) {
        if (KeyPressed(Cfg().menuKey)) SetMenu(!g_menu);
        if (g_escape) { if (g_menu) SetMenu(false); else if (BuildPlacing()) BuildCancel(); else if (StrategyOn()) StrategyToggle(); }
        if (KeyPressed(Cfg().screenshotKey)) TakeScreenshot(dev);  // before drawing the overlay
    }
    g_escape = false;
    ModsUpdate(focused);
    if (Cfg().devCommands) DevCommands(dev);

    bool showStatus = g_status[0] && NowSec() <= g_statusUntil;
    bool panel = !g_menu && PanelVisible();
    bool randomButton = !g_menu && RandomButtonVisible();
    bool craft = !g_menu && CraftSelectorVisible();
    if (g_panelWasVisible && !panel && g_dirty) { ConfigSave(); g_dirty = false; }  // game options closed
    g_panelWasVisible = panel;

    if (g_embeddedDone) {
        g_embeddedDone = false;  // already drawn inside the game's UI this frame
    } else if (g_menu || Cfg().showFps || showStatus || panel || randomButton || craft || ExtrasVisible()) {
        BuildAndRender(dev, false, panel, randomButton, craft);
    }
    if (g_shotAfterOverlay) { g_shotAfterOverlay = false; TakeScreenshot(dev); }
}

} // namespace cwe
