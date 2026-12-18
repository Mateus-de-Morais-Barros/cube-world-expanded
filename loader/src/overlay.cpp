// Cube World Expanded - in-game overlay (Dear ImGui)
//
// F9 (configurable) opens the settings menu. While it is open the game receives no
// input. Also draws the FPS counter and short notifications (screenshots, backups).
#include "common.h"
#include <d3d9.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "imgui.h"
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

static void SetupStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 8; s.FrameRounding = 5; s.GrabRounding = 5; s.TabRounding = 5;
    s.WindowPadding = ImVec2(14, 12); s.ItemSpacing = ImVec2(10, 8);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]       = ImVec4(0.08f, 0.10f, 0.14f, 0.94f);
    c[ImGuiCol_TitleBgActive]  = ImVec4(0.16f, 0.36f, 0.62f, 1.00f);
    c[ImGuiCol_Tab]            = ImVec4(0.14f, 0.20f, 0.30f, 1.00f);
    c[ImGuiCol_TabSelected]    = ImVec4(0.22f, 0.45f, 0.75f, 1.00f);
    c[ImGuiCol_TabHovered]     = ImVec4(0.30f, 0.55f, 0.85f, 1.00f);
    c[ImGuiCol_Button]         = ImVec4(0.20f, 0.40f, 0.68f, 1.00f);
    c[ImGuiCol_ButtonHovered]  = ImVec4(0.28f, 0.52f, 0.85f, 1.00f);
    c[ImGuiCol_FrameBg]        = ImVec4(0.14f, 0.18f, 0.25f, 1.00f);
    c[ImGuiCol_CheckMark]      = ImVec4(0.45f, 0.80f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab]     = ImVec4(0.45f, 0.70f, 1.00f, 1.00f);
    c[ImGuiCol_PlotLines]      = ImVec4(0.45f, 0.80f, 1.00f, 1.00f);
    s.ScaleAllSizes(Cfg().uiScale);
}

static void LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x2013, 0x2026, 0 };  // Latin-1 + dashes/ellipsis
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    std::string fonts = Narrow(win) + "\\Fonts\\";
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
        SetupStyle();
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

static void SetMenu(bool open) {
    if (open == g_menu) return;
    g_menu = open;
    ImGuiIO& io = ImGui::GetIO();
    io.MouseDrawCursor = open;
    if (open) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    InputMenuToggled(open);
    if (!open && g_dirty) { ConfigSave(); g_dirty = false; }
}

static bool PanelVisible() { return Cfg().optionsPanel && GameOptionsVisible(); }
static bool RandomButtonVisible() { return Cfg().randomizeButton && CharacterCreationVisible(); }

bool OverlayWantsMouse() {
    return g_ready && !g_menu && (PanelVisible() || RandomButtonVisible()) && ImGui::GetIO().WantCaptureMouse;
}

LRESULT OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool* handled) {
    *handled = false;
    if (!g_ready) return 0;
    if (!g_menu) {
        // Our panel beside the game's options / the creation button: share the mouse with
        // the game and only keep clicks that land on our widgets.
        if (!(PanelVisible() || RandomButtonVisible())) return 0;
        bool mouse = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
        if (!mouse) return 0;
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
        bool click = msg != WM_MOUSEMOVE;
        if (click && ImGui::GetIO().WantCaptureMouse) { *handled = true; return 0; }
        return 0;
    }
    ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
    bool input = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_INPUT;
    if (input) { *handled = true; return 0; }
    if (msg == WM_SETCURSOR) { SetCursor(nullptr); *handled = true; return TRUE; }
    return 0;
}

// ---------------------------------------------------------------- widgets
static void Hint(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

static void RestartNote() { ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1), "Precisa reiniciar o jogo para aplicar."); }

static void TabVideo() {
    Config& c = Cfg();
    if (ImGui::Checkbox("Tela cheia sem borda", &c.borderless)) g_dirty = true;
    Hint("A janela cobre o monitor inteiro sem borda. Alt+Tab instantâneo e o segundo monitor continua livre. "
         "Use a mesma resolução do monitor no menu de opções do jogo para a imagem ficar nítida.");

    const char* vs[] = { "O jogo decide", "Desligado", "Ligado" };
    int v = c.vsync + 1;
    if (ImGui::Combo("VSync", &v, vs, 3)) { c.vsync = v - 1; g_dirty = true; }

    const char* aa[] = { "O jogo decide", "Desligado", "2x", "4x", "8x" };
    int aaIdx = c.msaa < 0 ? 0 : c.msaa < 2 ? 1 : c.msaa < 4 ? 2 : c.msaa < 8 ? 3 : 4;
    if (ImGui::Combo("Antisserrilhado (MSAA)", &aaIdx, aa, 5)) {
        const int vals[] = { -1, 0, 2, 4, 8 }; c.msaa = vals[aaIdx]; g_dirty = true;
    }
    RestartNote();
    ImGui::Separator();

    if (ImGui::SliderInt("Distância de visão", &c.renderDistance, 0, 300, c.renderDistance == 0 ? "a do jogo" : "%d%%")) g_dirty = true;
    Hint("O menu do jogo vai só até 100%. Aqui dá para passar disso (experimental: acima de 150% pode pesar). "
         "0 = usa a opção do jogo. Vale ao reiniciar o jogo.");
    if (ImGui::SliderInt("FPS máximo do jogo", &c.gameMaxFps, 0, 360, c.gameMaxFps == 0 ? "o do jogo" : "%d FPS")) g_dirty = true;
    Hint("O jogo trava em 111 FPS por padrão. Suba para monitores de 144 Hz ou mais. 0 = usa a opção do jogo. Vale ao reiniciar o jogo.");
    RestartNote();
    ImGui::Separator();

    if (ImGui::SliderInt("Limite de FPS", &c.fpsLimit, 0, 360, c.fpsLimit == 0 ? "sem limite extra" : "%d FPS")) g_dirty = true;
    Hint("Limite aplicado pelo Cube World Expanded, além do limite do próprio jogo. 0 = desligado. Vale na hora.");

    const char* an[] = { "Desligado", "2x", "4x", "8x", "16x" };
    int anIdx = c.anisotropy <= 1 ? 0 : c.anisotropy <= 2 ? 1 : c.anisotropy <= 4 ? 2 : c.anisotropy <= 8 ? 3 : 4;
    if (ImGui::Combo("Filtro anisotrópico", &anIdx, an, 5)) {
        const int vals[] = { 0, 2, 4, 8, 16 }; c.anisotropy = vals[anIdx]; g_dirty = true;
    }
    Hint("Texturas mais nítidas vistas de lado. Vale na hora.");

    if (ImGui::Checkbox("Abrir este painel junto com as opções do jogo", &c.optionsPanel)) g_dirty = true;
    if (ImGui::Checkbox("Botão Aleatório na criação de personagem", &c.randomizeButton)) g_dirty = true;
    if (ImGui::Checkbox("Mostrar FPS", &c.showFps)) g_dirty = true;
    if (c.showFps) {
        ImGui::SameLine();
        const char* corners[] = { "Superior esquerdo", "Superior direito", "Inferior esquerdo", "Inferior direito" };
        ImGui::SetNextItemWidth(180 * c.uiScale);
        if (ImGui::Combo("##corner", &c.fpsCorner, corners, 4)) g_dirty = true;
    }
}

static void TabSaves() {
    Config& c = Cfg();
    if (ImGui::Checkbox("Backup ao abrir o jogo", &c.backupOnStart)) g_dirty = true;
    if (ImGui::SliderInt("Backup a cada", &c.backupIntervalMin, 0, 60, c.backupIntervalMin == 0 ? "desligado" : "%d min")) g_dirty = true;
    if (ImGui::SliderInt("Manter backups", &c.backupKeep, 3, 200)) g_dirty = true;
    ImGui::Separator();
    if (ImGui::Button("Fazer backup agora")) BackupNow("manual");
    ImGui::SameLine();
    if (ImGui::Button("Abrir pasta de backups")) BackupsOpenFolder();
    ImGui::Text("Último backup: %s", GetStats().lastBackup[0] ? GetStats().lastBackup : "nenhum ainda");
    ImGui::TextWrapped("Os backups ficam em cwe\\backups. Para restaurar, feche o jogo e copie characters.db e worlds.db de volta para a pasta Save.");
}

static void TabController() {
    Config& c = Cfg();
    if (ImGui::Checkbox("Usar controle (Xbox / XInput)", &c.controller)) g_dirty = true;
    if (ImGui::SliderFloat("Zona morta", &c.stickDeadzone, 0.05f, 0.6f, "%.2f")) g_dirty = true;
    if (ImGui::SliderFloat("Sensibilidade da câmera", &c.lookSensitivity, 2.0f, 60.0f, "%.0f")) g_dirty = true;
    if (ImGui::Checkbox("Inverter eixo Y", &c.invertLookY)) g_dirty = true;
    ImGui::Separator();
    if (ImGui::BeginTable("map", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        auto row = [](const char* a, const std::string& b) {
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(a);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(b.c_str());
        };
        row("Analógico esquerdo", "W A S D");
        row("Analógico direito", "Câmera (mouse)");
        row("RT / LT", c.trigRight + " / " + c.trigLeft);
        row("A / B / X / Y", c.btnA + " / " + c.btnB + " / " + c.btnX + " / " + c.btnY);
        row("LB / RB", c.btnLB + " / " + c.btnRB);
        row("Direcional", c.dpadUp + " " + c.dpadDown + " " + c.dpadLeft + " " + c.dpadRight);
        row("Back / Start", c.btnBack + " / " + c.btnStart);
        row("L3 / R3", c.btnLS + " / " + c.btnRS);
        ImGui::EndTable();
    }
    ImGui::TextWrapped("Para trocar os botões, edite a seção [Controller] do cwe.ini (nomes de tecla como SPACE, R, 1, MOUSE1).");
}

static void TabLanguage() {
    Config& c = Cfg();
    int idx = c.language == L"en" ? 1 : 0;
    const char* langs[] = { "Português (Brasil)", "English (original)" };
    if (ImGui::Combo("Idioma", &idx, langs, 2)) { c.language = idx == 1 ? L"en" : L"pt-BR"; g_dirty = true; }
    RestartNote();
    ImGui::Text("Textos da interface traduzidos: %d", GetStats().translatedStrings);
    ImGui::Text("Arquivos de dados substituídos: %d", GetStats().redirectedFiles);
}

static void TabInfo() {
    const Stats& s = GetStats();
    ImGui::Text("Cube World Expanded %s", CWE_VERSION);
    ImGui::Text("Placa de vídeo: %s", s.adapter);
    ImGui::Text("Resolução do jogo: %dx%d (%s)", s.bbWidth, s.bbHeight, s.windowed ? "modo janela" : "tela cheia exclusiva");
    ImGui::Text("FPS: %.0f (%.1f ms)", s.fps, s.frameMs);
    ImGui::PlotLines("##ft", s.history, 120, s.historyPos, "tempo de quadro (ms)", 0.0f, 50.0f, ImVec2(-1, 60 * Cfg().uiScale));
    ImGui::Text("Entrada: %s", InputModeDescription());
    ImGui::Separator();
    char key[16]; wsprintfA(key, "F%d", Cfg().screenshotKey - VK_F1 + 1);
    ImGui::Text("Captura de tela: %s", key);
    ImGui::SameLine();
    if (ImGui::SmallButton("Abrir pasta")) ScreenshotsOpenFolder();
    if (s.lastScreenshot[0]) ImGui::TextDisabled("%s", s.lastScreenshot);
    if (ImGui::Button("Abrir cwe.ini")) ShellExecuteW(nullptr, L"open", IniPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (ImGui::Button("Abrir log")) ShellExecuteW(nullptr, L"open", (CweDir() + L"cwe.log").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void DrawMenu() {
    float sc = Cfg().uiScale;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(560 * sc, 470 * sc), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    bool open = true;
    char title[64]; wsprintfA(title, "Cube World Expanded %s###cwe", CWE_VERSION);
    if (ImGui::Begin(title, &open, ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::BeginTabBar("tabs")) {
            auto flag = [](int i) { return g_forceTab == i ? ImGuiTabItemFlags_SetSelected : 0; };
            if (ImGui::BeginTabItem("Vídeo", nullptr, flag(0))) { TabVideo(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Saves", nullptr, flag(1))) { TabSaves(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Controle", nullptr, flag(2))) { TabController(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Idioma", nullptr, flag(3))) { TabLanguage(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Info", nullptr, flag(4))) { TabInfo(); ImGui::EndTabItem(); }
            g_forceTab = -1;
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (ImGui::Button("Salvar e fechar")) open = false;
        ImGui::SameLine();
        ImGui::TextDisabled("F%d abre e fecha este menu", Cfg().menuKey - VK_F1 + 1);
    }
    ImGui::End();
    if (!open) SetMenu(false);
}

static void DrawFps() {
    const Config& c = Cfg();
    ImGuiIO& io = ImGui::GetIO();
    const float pad = 10.0f;
    ImVec2 pos(c.fpsCorner & 1 ? io.DisplaySize.x - pad : pad, c.fpsCorner & 2 ? io.DisplaySize.y - pad : pad);
    ImVec2 pivot(c.fpsCorner & 1 ? 1.0f : 0.0f, c.fpsCorner & 2 ? 1.0f : 0.0f);
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always, pivot);
    ImGui::SetNextWindowBgAlpha(0.45f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##fps", nullptr, f)) ImGui::Text("%.0f FPS  %.1f ms", GetStats().fps, GetStats().frameMs);
    ImGui::End();
}

static void DrawStatus() {
    if (!g_status[0] || NowSec() > g_statusUntil) return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, 40.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.75f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##status", nullptr, f)) ImGui::TextUnformatted(g_status);
    ImGui::End();
}

// ---------------------------------------------------------------- inside the game's screens
// Colours of the game's own panels: dark blue, white 2 px frame, square corners.
static void PushGameStyle() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.05f, 0.22f, 0.86f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.02f, 0.05f, 0.22f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.02f, 0.05f, 0.22f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.55f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.30f, 0.75f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.45f, 0.95f, 1.0f));
}
static void PopGameStyle() { ImGui::PopStyleColor(7); ImGui::PopStyleVar(4); }

static void DrawSidePanel() {
    ImGuiIO& io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y, sc = Cfg().uiScale;
    // The game's options box sits in the middle (about 38%..62% of the width); open to its right.
    ImGui::SetNextWindowPos(ImVec2(W * 0.635f, H * 0.29f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520 * sc, 470 * sc), ImGuiCond_FirstUseEver);
    PushGameStyle();
    if (g_fontBold) ImGui::PushFont(g_fontBold);
    bool open = ImGui::Begin("CUBE WORLD EXPANDED###cweside", nullptr, ImGuiWindowFlags_NoCollapse);
    if (g_fontBold) ImGui::PopFont();
    if (open && ImGui::BeginTabBar("sidetabs")) {
        if (ImGui::BeginTabItem("Vídeo")) { TabVideo(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Saves")) { TabSaves(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Controle")) { TabController(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Idioma")) { TabLanguage(); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Info")) { TabInfo(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    if (open) ImGui::TextDisabled("Salvo ao fechar as opções. Arraste pelo título para mover.");
    ImGui::End();
    PopGameStyle();
}

static void DrawRandomButton() {
    ImGuiIO& io = ImGui::GetIO();
    const Config& c = Cfg();
    // Same width as the game's character panel (bottom-left, about 15.5% of the screen width),
    // on the left edge, vertically centred on the screen.
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ImVec2 size(W * 0.155f, H * 0.05f);
    ImGui::SetNextWindowPos(ImVec2(W * c.randomButtonX, H * c.randomButtonY - size.y * 0.5f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
    PushGameStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 3.0f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 1));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.02f, 0.05f, 0.22f, 0.86f));  // same blue as the game's panels
    if (ImGui::Begin("##cwerandom", nullptr, f)) {
        if (g_fontBold) ImGui::PushFont(g_fontBold);
        if (ImGui::Button("ALEATÓRIO", size)) RandomizeCharacter();
        if (g_fontBold) ImGui::PopFont();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Sorteia raça, classe, gênero, rosto, cabelo e cor do cabelo");
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    PopGameStyle();
}

// ---------------------------------------------------------------- dev commands
// With [Debug] DevCommands=1, cwe\command.txt is read (and deleted) twice a second.
// One command per line: screenshot | screenshot overlay | menu on|off | tab <0-4>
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
static void BuildAndRender(IDirect3DDevice9* dev, bool insideGameUi, bool panel, bool randomButton) {
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    // Draw in the game's resolution even when the window is stretched to the monitor.
    if (GetStats().bbWidth > 0) io.DisplaySize = ImVec2((float)GetStats().bbWidth, (float)GetStats().bbHeight);
    ImGui::NewFrame();
    if (Cfg().showFps) DrawFps();
    DrawStatus();
    if (panel) DrawSidePanel();
    if (randomButton) DrawRandomButton();
    if (Cfg().devCommands) {
        // Test mode: one automatic capture ~1 s after each of these screens first shows up.
        static int panelFrames = 0, buttonFrames = 0;
        panelFrames = panel ? panelFrames + 1 : 0;
        buttonFrames = randomButton ? buttonFrames + 1 : 0;
        if (panelFrames == 60) { g_shotAfterOverlay = true; DevResult("auto: tela de opcoes"); }
        if (buttonFrames == 60) { g_shotAfterOverlay = true; DevResult("auto: criacao de personagem"); }
    }
    if (g_menu) DrawMenu();
    ImGui::EndFrame();
    ImGui::Render();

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
    bool panel = PanelVisible(), randomButton = RandomButtonVisible();
    if (!panel && !randomButton) return;
    BuildAndRender(g_dev, true, panel, randomButton);
    g_embeddedDone = true;
}

void OverlayOnPresent(IDirect3DDevice9* dev) {
    UiNewFrame();
    if (!g_ready || !g_dx9Ready || dev != g_dev) { g_embeddedDone = false; return; }

    HWND fg = GetForegroundWindow();
    bool focused = fg == g_hwnd || (g_hwnd && GetAncestor(fg, GA_ROOT) == g_hwnd);
    if (focused) {
        if (KeyPressed(Cfg().menuKey)) SetMenu(!g_menu);
        if (KeyPressed(Cfg().screenshotKey)) TakeScreenshot(dev);  // before drawing the overlay
    }
    if (Cfg().devCommands) DevCommands(dev);

    bool showStatus = g_status[0] && NowSec() <= g_statusUntil;
    bool panel = !g_menu && PanelVisible();
    bool randomButton = !g_menu && RandomButtonVisible();
    if (g_panelWasVisible && !panel && g_dirty) { ConfigSave(); g_dirty = false; }  // game options closed
    g_panelWasVisible = panel;

    if (g_embeddedDone) {
        g_embeddedDone = false;  // already drawn inside the game's UI this frame
    } else if (g_menu || Cfg().showFps || showStatus || panel || randomButton) {
        BuildAndRender(dev, false, panel, randomButton);
    }
    if (g_shotAfterOverlay) { g_shotAfterOverlay = false; TakeScreenshot(dev); }
}

} // namespace cwe
